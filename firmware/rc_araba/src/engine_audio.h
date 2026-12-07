#pragma once
#include <Arduino.h>
#include <math.h>
#include "soc/ledc_struct.h"
#include "engine_sim.h"
#include "tuning_config.h"
#include "transit_v9_bank.h"

// ESP32 LEDC 78.125 kHz (10-bit) Yuksek Frekans PWM Ses Sentezi (GPIO 23)
// Mini-NFS v9 (7-Bantli Saf Bosta PSOLA Transit 2.5D + v4 Soguk Mars, 148.85 KB PROGMEM)
// IRAM_ATTR kesmesi yalnizca SRAM gRing[] okur -> NVS SAVE sirasinda flash cache cokmesi imkansiz!
namespace EngineAudio {

static constexpr uint8_t  CH_AUDIO_PWM   = 6;     // LEDC Timer 3 (78.125 kHz, 10-bit)
static constexpr uint32_t PWM_CARRIER_HZ = 78125; // 80MHz / 1024 = tam 78125 Hz (0 fractional jitter)
static constexpr uint8_t  PWM_RES_BITS   = 10;
static constexpr uint16_t PWM_MID        = 512;
static constexpr uint32_t SAMPLE_RATE_HZ = 16000;
static constexpr size_t   RING_SIZE      = 512;   // 32 ms halka tampon

struct SynthParams {
    volatile float    rpm;
    volatile float    throttle;
    volatile float    boost;
    volatile float    wheelSpeed;
    volatile int8_t   gear;
    volatile bool     running;
    volatile bool     cranking;
    volatile bool     revCut;
    volatile uint32_t stallUntilMs;
    volatile uint32_t shutdownStartMs;
    volatile uint32_t shutdownUntilMs;
    volatile uint32_t gearShiftMs;
    volatile uint32_t overrunPopMs;
    volatile uint32_t blowOffUntilMs;

    volatile float    redlineRpm;
    volatile float    dieselClatter;
    volatile float    bassWeight;
    volatile float    exhaustRasp;
    volatile float    turboLevel;
    volatile float    gearWhine;
    volatile bool     reverseBeep;
    volatile float    reverseBeepLevel;
    volatile float    hpfCutoffHz;
    volatile float    lpfCutoffHz;
    volatile float    masterGain;
    volatile bool     hornActive;
};

static SynthParams       gParams = {0};
static uint8_t           gAudioPin = 23;
static uint16_t          gRing[RING_SIZE];
static float             gHornWave[256]; // 4-harmonikli Transit pirinc korna dalga tablosu (0 sinf/ornek -> %0.5 CPU!)
static float             gSinTable[256]; // 256-noktali hizli sinus tablosu (turbo/vites/geri-bip/istop -> 0 sinf!)
static volatile size_t   gReadIdx = 0;
static volatile size_t   gWriteIdx = 0;
static hw_timer_t*       gSampleTimer = nullptr;

static inline float fastTanh(float x) {
    return x / (1.0f + fabsf(x));
}

static inline uint32_t xorshift32(uint32_t& state) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

static inline float sampLinBank(uint32_t offset, uint32_t len, float pos) {
    float flen = static_cast<float>(len);
    float p = pos;
    while (p >= flen) p -= flen;
    while (p < 0.0f)  p += flen;
    uint32_t i0 = static_cast<uint32_t>(p);
    if (i0 >= len) i0 = 0;
    uint32_t i1 = (i0 + 1u < len) ? (i0 + 1u) : 0u;
    float frac = p - static_cast<float>(i0);
    float s0 = (static_cast<float>(pgm_read_byte(&TRANSIT_V9_DATA[offset + i0])) - 128.0f) * (1.0f / 127.0f);
    float s1 = (static_cast<float>(pgm_read_byte(&TRANSIT_V9_DATA[offset + i1])) - 128.0f) * (1.0f / 127.0f);
    return s0 + (s1 - s0) * frac;
}

static void IRAM_ATTR onAudioTimer() {
    size_t r = gReadIdx;
    uint16_t duty = PWM_MID;
    if (r != gWriteIdx) {
        duty = gRing[r];
        gReadIdx = (r + 1u) & (RING_SIZE - 1u);
    }
    LEDC.channel_group[0].channel[CH_AUDIO_PWM].duty.duty = static_cast<uint32_t>(duty) << 4;
    LEDC.channel_group[0].channel[CH_AUDIO_PWM].conf1.duty_start = 1;
}

static void audioTask(void* /*arg*/) {
    uint32_t rng = 0x13579BDFu;
    float phase = 0.0f;
    float gearPhase = 0.0f;
    float turboPhase = 0.0f;
    float beepTimer = 0.0f;
    float beepPhase = 0.0f;
    float hornP1 = 0.0f;
    float hornP2 = 0.0f;
    float hornEnv = 0.0f;
    float sRpm = 0.0f;
    float sThr = 0.0f;
    float sBoost = 0.0f;
    float lpNoise = 0.0f;
    float hpfPrevIn = 0.0f;
    float hpfPrevOut = 0.0f;
    float outLpf1 = 0.0f;
    float outLpf2 = 0.0f;

    // Mini-NFS v9 7-Bant PSOLA + v4 Soguk Mars durumu (16 kHz yerel ornekleme -> stepBase = 1.0)
    float bandPos[TRANSIT_V9_NUM_BANDS] = {0};
    float mechPos = 0.0f;
    float crankPos = static_cast<float>(TRANSIT_V9_CRANK_LEN);
    bool  wasCranking = false;
    float nfsLpState = 0.0f;

    const float sr = static_cast<float>(SAMPLE_RATE_HZ);
    uint8_t batchesSinceYield = 0;

    while (true) {
        size_t w = gWriteIdx;
        size_t r = gReadIdx;
        size_t freeSlots = (r - w - 1u) & (RING_SIZE - 1u);
        if (freeSlots < 64u) {
            batchesSinceYield = 0;
            vTaskDelay(2);
            continue;
        }
        if (++batchesSinceYield >= 3u) {
            batchesSinceYield = 0;
            vTaskDelay(1); // loop() ve Bluepad32 asla ac kalmaz
        }

        uint32_t now = millis();
        float targetRpm    = gParams.rpm;
        float targetThr    = gParams.throttle;
        float targetBoost  = gParams.boost;
        float wSpd         = fabsf(gParams.wheelSpeed);
        int8_t gear        = gParams.gear;
        bool running       = gParams.running;
        bool cranking      = gParams.cranking;
        bool revCut        = gParams.revCut;
        bool inStall       = (gParams.stallUntilMs != 0) && (static_cast<int32_t>(gParams.stallUntilMs - now) > 0);
        bool inShutdown    = (gParams.shutdownUntilMs != 0) && (static_cast<int32_t>(gParams.shutdownUntilMs - now) > 0);
        float shutT        = 0.0f;
        if (inShutdown) {
            uint32_t dur = (gParams.shutdownUntilMs > gParams.shutdownStartMs)
                               ? (gParams.shutdownUntilMs - gParams.shutdownStartMs)
                               : 680u;
            float elapsed = static_cast<float>(now - gParams.shutdownStartMs);
            shutT = constrain(elapsed / static_cast<float>(dur), 0.0f, 1.0f);
        }
        bool inShift       = (gParams.gearShiftMs != 0)  && (static_cast<int32_t>(gParams.gearShiftMs - now) > 0);
        bool inOverrun     = (gParams.overrunPopMs != 0) && (static_cast<int32_t>(gParams.overrunPopMs - now) > 0);
        bool inBlowOff     = (gParams.blowOffUntilMs != 0) && (static_cast<int32_t>(gParams.blowOffUntilMs - now) > 0);

        float redline      = max(2000.0f, static_cast<float>(gParams.redlineRpm));
        float clatterLvl   = gParams.dieselClatter;
        float bassW        = gParams.bassWeight;
        float rasp         = gParams.exhaustRasp;
        float turboLvl     = gParams.turboLevel;
        float whineLvl     = gParams.gearWhine;
        bool  revBeep      = gParams.reverseBeep;
        float revBeepLvl   = gParams.reverseBeepLevel;
        float hpfHz        = max(25.0f, static_cast<float>(gParams.hpfCutoffHz));
        float lpfHz        = max(400.0f, static_cast<float>(gParams.lpfCutoffHz));
        float mGain        = constrain(static_cast<float>(gParams.masterGain), 0.02f, 0.95f);
        bool  hornOn       = gParams.hornActive;

        float rcAlpha  = min(0.95f, (6.2831853f * lpfHz) / (sr + 6.2831853f * lpfHz));
        float hpfAlpha = sr / (sr + 6.2831853f * hpfHz);

        size_t batch = min<size_t>(freeSlots, 128u);

        // Paket basina 1 kez (125 Hz) agir bant/powf/cosf/sinf hesabi -> 16 kHz ic dongude 128x CPU tasarrufu!
        float bRpm = max(700.0f, sRpm);
        uint8_t bLoIdx = 0;
        for (uint8_t b = 0; b < TRANSIT_V9_NUM_BANDS - 1u; ++b) {
            if (bRpm >= TRANSIT_V9_BANDS[b].baseRpm) bLoIdx = b;
        }
        uint8_t bHiIdx = (bLoIdx + 1u < TRANSIT_V9_NUM_BANDS) ? (bLoIdx + 1u) : bLoIdx;
        float bCosW = 1.0f, bSinW = 0.0f, bRLo = 1.0f, bRHi = 1.0f;
        if (bLoIdx == bHiIdx) {
            bRLo = constrain(bRpm / TRANSIT_V9_BANDS[bLoIdx].baseRpm, 0.85f, 1.32f);
        } else {
            const auto& bLo = TRANSIT_V9_BANDS[bLoIdx];
            const auto& bHi = TRANSIT_V9_BANDS[bHiIdx];
            float wMix = constrain((bRpm - bLo.baseRpm) / (bHi.baseRpm - bLo.baseRpm), 0.0f, 1.0f);
            float ang  = wMix * 1.5707963f;
            bCosW = cosf(ang);
            bSinW = sinf(ang);
            bRLo  = constrain(bRpm / bLo.baseRpm, 0.82f, 1.24f);
            bRHi  = constrain(bRpm / bHi.baseRpm, 0.78f, 1.24f);
        }
        float bMechRate = constrain(powf(bRpm / 1800.0f, 0.45f), 0.85f, 1.28f);

        for (size_t i = 0; i < batch; ++i) {
            uint16_t duty = PWM_MID;

            if (cranking && !wasCranking) {
                crankPos = 0.0f;
            }
            wasCranking = cranking;

            if (running || cranking || inStall || inShutdown || hornOn || hornEnv > 0.002f) {
                float sig = 0.0f;
                if (running || cranking || inStall || inShutdown) {
                sRpm   += (targetRpm - sRpm) * 0.008f;
                sThr   += (targetThr - sThr) * 0.012f;
                sBoost += (targetBoost - sBoost) * 0.010f;

                float wn = static_cast<float>(static_cast<int32_t>(xorshift32(rng)) >> 16) / 32768.0f;
                lpNoise += (wn - lpNoise) * 0.14f;
                float hpNoise = wn - lpNoise;

                // 1) v4 Soguk Dizel Mars (0..2.10s mars + 2.10..2.90s rolantiye capraz gecis)
                float cVal = 0.0f;
                float cMix = 0.0f;
                if (crankPos < static_cast<float>(TRANSIT_V9_CRANK_LEN)) {
                    uint32_t ci = static_cast<uint32_t>(crankPos);
                    if (ci >= TRANSIT_V9_CRANK_LEN) ci = TRANSIT_V9_CRANK_LEN - 1u;
                    cVal = (static_cast<float>(pgm_read_byte(&TRANSIT_V9_DATA[TRANSIT_V9_CRANK_OFF + ci])) - 128.0f) * (1.0f / 127.0f);
                    crankPos += 1.0f;
                    if (cranking || crankPos < 33600.0f) {
                        cMix = 1.0f;
                    } else {
                        cMix = max(0.0f, 1.0f - (crankPos - 33600.0f) / 12800.0f);
                    }
                }

                // 2) 7-Bantli Saf Bosta PSOLA Motor Cekirdegi (935 -> 4200+ RPM, 0 sinf/cosf/powf!)
                float engShaped = 0.0f;
                if (inStall) {
                    phase += 20.0f / sr;
                    if (phase >= 1.0f) phase -= 1.0f;
                    engShaped = fastTanh(gSinTable[static_cast<uint8_t>(phase * 256.0f)] * 2.4f) * 0.45f + lpNoise * 0.22f;
                } else if (inShutdown) {
                    // Dizel kontak kapanis sesi: devri dusen rolanti banki + yavaslayan kompresyon sarsintisi
                    float shutRate = max(0.36f, 0.96f - 0.60f * shutT);
                    const auto& b0 = TRANSIT_V9_BANDS[0];
                    bandPos[0] += shutRate;
                    if (bandPos[0] >= static_cast<float>(b0.length)) bandPos[0] -= static_cast<float>(b0.length);
                    float idleDown = sampLinBank(b0.offset, b0.length, bandPos[0]);

                    float compHz = max(4.5f, 18.0f - 13.0f * shutT);
                    phase += compHz / sr;
                    if (phase >= 1.0f) phase -= 1.0f;
                    float compPulse = gSinTable[static_cast<uint8_t>(phase * 256.0f)];
                    float chug = fastTanh(compPulse * 2.2f) * (0.28f + 0.18f * (1.0f - shutT)) + lpNoise * 0.16f;
                    float fadeOut = (shutT > 0.82f) ? max(0.0f, (1.0f - shutT) / 0.18f) : 1.0f;
                    float env = (1.0f - 0.55f * shutT) * fadeOut;
                    engShaped = (idleDown * (0.72f * (1.0f - shutT)) + chug) * env;
                } else if (running || (cMix > 0.0f && cMix < 1.0f)) {
                    float rpm = max(700.0f, sRpm);
                    float eng = 0.0f;
                    if (bLoIdx == bHiIdx) {
                        const auto& bLo = TRANSIT_V9_BANDS[bLoIdx];
                        bandPos[bLoIdx] += bRLo;
                        if (bandPos[bLoIdx] >= static_cast<float>(bLo.length)) bandPos[bLoIdx] -= static_cast<float>(bLo.length);
                        eng = sampLinBank(bLo.offset, bLo.length, bandPos[bLoIdx]);
                    } else {
                        const auto& bLo = TRANSIT_V9_BANDS[bLoIdx];
                        const auto& bHi = TRANSIT_V9_BANDS[bHiIdx];
                        bandPos[bLoIdx] += bRLo;
                        if (bandPos[bLoIdx] >= static_cast<float>(bLo.length)) bandPos[bLoIdx] -= static_cast<float>(bLo.length);
                        bandPos[bHiIdx] += bRHi;
                        if (bandPos[bHiIdx] >= static_cast<float>(bHi.length)) bandPos[bHiIdx] -= static_cast<float>(bHi.length);
                        eng = sampLinBank(bLo.offset, bLo.length, bandPos[bLoIdx]) * bCosW
                            + sampLinBank(bHi.offset, bHi.length, bandPos[bHiIdx]) * bSinW;
                    }

                    // 0 km/h acik kaput mekanik dizel vurgusu (dieselClatter ile ayarlanabilir)
                    mechPos += bMechRate;
                    if (mechPos >= static_cast<float>(TRANSIT_V9_MECH_LEN)) mechPos -= static_cast<float>(TRANSIT_V9_MECH_LEN);
                    float mechVal  = sampLinBank(TRANSIT_V9_MECH_OFF, TRANSIT_V9_MECH_LEN, mechPos);
                    float mechGain = constrain((rpm - 1050.0f) / 1400.0f, 0.0f, 1.0f) * (0.10f + 0.24f * sThr) * (clatterLvl / 0.78f);

                    // Yuksek devir egzoz basinci & alt bas sicakligi
                    float hiDrive = max(0.0f, (rpm - 3100.0f) / 1400.0f) * sThr;
                    nfsLpState += 0.24f * (eng - nfsLpState);
                    float bassBoost = (0.15f + 0.32f * bassW) * (0.35f + 0.65f * hiDrive);
                    engShaped = eng * (0.95f + 0.30f * sThr) + mechVal * mechGain + nfsLpState * bassBoost;
                    if (hiDrive > 0.0f || rasp > 0.45f) {
                        float grit = 1.15f + 0.50f * hiDrive + max(0.0f, rasp - 0.45f) * 0.85f;
                        engShaped = fastTanh(engShaped * grit) / (1.0f + 0.20f * hiDrive);
                    }

                    // Opsiyonel turbo isligi & blow-off (varsayilan 0.0)
                    if (turboLvl > 0.02f) {
                        float rpmRatio = min(1.2f, rpm / redline);
                        float turboHz = 1400.0f + sBoost * 2400.0f + rpmRatio * 650.0f;
                        turboPhase += turboHz / sr;
                        if (turboPhase >= 1.0f) turboPhase -= 1.0f;
                        float whistle = gSinTable[static_cast<uint8_t>(turboPhase * 256.0f)] * (0.02f + 0.12f * sBoost * sBoost) * turboLvl;
                        float blow = inBlowOff ? (hpNoise * 0.22f * turboLvl) : 0.0f;
                        engShaped += whistle + blow;
                    }

                    if (revCut) engShaped *= 0.16f;
                    if (inOverrun && fabsf(wn) > 0.97f) engShaped += 0.26f * wn;
                    if (inShift) engShaped += 0.15f * lpNoise;

                    if (wSpd > 0.02f && whineLvl > 0.01f) {
                        float whineHz = ((gear == -1) ? 340.0f : 210.0f) + wSpd * 1700.0f;
                        gearPhase += whineHz / sr;
                        if (gearPhase >= 1.0f) gearPhase -= 1.0f;
                        float gMult = (gear == -1) ? 0.14f : 0.05f;
                        engShaped += gMult * whineLvl * gSinTable[static_cast<uint8_t>(gearPhase * 256.0f)];
                    }
                }

                sig = fastTanh((cVal * cMix + engShaped * (1.0f - cMix)) * 1.25f);

                // Geri vites uyarisi yalnizca arac gercekten geri giderken (wSpd > 0.03) calar
                if (running && gear == -1 && revBeep && revBeepLvl > 0.01f && wSpd > 0.03f) {
                    beepTimer += 1.0f / sr;
                    if (beepTimer >= 0.72f) beepTimer -= 0.72f;
                    if (beepTimer < 0.34f) {
                        beepPhase += 2350.0f / sr;
                        if (beepPhase >= 1.0f) beepPhase -= 1.0f;
                        sig += revBeepLvl * 0.32f * gSinTable[static_cast<uint8_t>(beepPhase * 256.0f)];
                    }
                } else {
                    beepTimer = 0.0f;
                }
                } else {
                    crankPos = static_cast<float>(TRANSIT_V9_CRANK_LEN);
                    beepTimer = 0.0f;
                }

                // Surekli basili tutmali gercek cift tonlu Transit kornasi (Y tusu — 0ms gecikme, wavetable -> 0 sinf!)
                hornEnv += ((hornOn ? 1.0f : 0.0f) - hornEnv) * (hornOn ? 0.009f : 0.005f);
                if (hornEnv > 0.002f) {
                    hornP1 += 375.0f / sr;
                    if (hornP1 >= 1.0f) hornP1 -= 1.0f;
                    hornP2 += 472.0f / sr;
                    if (hornP2 >= 1.0f) hornP2 -= 1.0f;
                    float h1 = gHornWave[static_cast<uint8_t>(hornP1 * 256.0f)];
                    float h2 = gHornWave[static_cast<uint8_t>(hornP2 * 256.0f)];
                    sig += fastTanh((h1 + 0.92f * h2) * 0.55f) * hornEnv * 0.78f;
                }

                float hpfOut = hpfAlpha * (hpfPrevOut + sig - hpfPrevIn);
                hpfPrevIn  = sig;
                hpfPrevOut = hpfOut;
                outLpf1 += (hpfOut - outLpf1) * rcAlpha;
                outLpf2 += (outLpf1 - outLpf2) * rcAlpha;

                // Tam 10-bit genlik (+11dB temiz SNR artisi, W103 daha kisik tutulabilir!)
                float finalSig = fastTanh(outLpf2 * 1.35f) * mGain;
                int d = static_cast<int>(lroundf(512.0f + finalSig * 490.0f));
                duty = static_cast<uint16_t>(constrain(d, 16, 1007));
            } else {
                // Motor duruyorken sifir ses: filtreyi yumusakca sifira cek -> klik ve hisirti yok
                crankPos = static_cast<float>(TRANSIT_V9_CRANK_LEN);
                hpfPrevIn  *= 0.95f;
                hpfPrevOut *= 0.95f;
                outLpf1    *= 0.95f;
                outLpf2    *= 0.95f;
                duty = PWM_MID;
            }

            gRing[w] = duty;
            w = (w + 1u) & (RING_SIZE - 1u);
        }
        gWriteIdx = w;
    }
}

static void begin(uint8_t outPin, const TuningConfig& cfg) {
    gAudioPin = outPin;
    gParams.redlineRpm       = cfg.redlineRpm;
    gParams.dieselClatter    = cfg.dieselClatter;
    gParams.bassWeight       = cfg.bassWeight;
    gParams.exhaustRasp      = cfg.exhaustRasp;
    gParams.turboLevel       = cfg.turboLevel;
    gParams.gearWhine        = cfg.gearWhine;
    gParams.reverseBeep      = cfg.reverseBeep;
    gParams.reverseBeepLevel = cfg.reverseBeepLevel;
    gParams.hpfCutoffHz      = cfg.hpfCutoffHz;
    gParams.lpfCutoffHz      = cfg.lpfCutoffHz;
    gParams.masterGain       = cfg.masterGain;

    for (size_t i = 0; i < RING_SIZE; ++i) gRing[i] = PWM_MID;
    for (size_t i = 0; i < 256; ++i) {
        float w = 6.2831853f * static_cast<float>(i) / 256.0f;
        gSinTable[i] = sinf(w);
        gHornWave[i] = sinf(w) + 0.65f * sinf(2.0f * w) + 0.45f * sinf(3.0f * w) + 0.22f * sinf(4.0f * w);
    }
    gReadIdx = 0;
    gWriteIdx = 0;

    ledcSetup(CH_AUDIO_PWM, PWM_CARRIER_HZ, PWM_RES_BITS);
    ledcAttachPin(gAudioPin, CH_AUDIO_PWM);
    ledcWrite(CH_AUDIO_PWM, PWM_MID);

    // Timer 3: 80MHz / 5 = 16MHz; her 1000 sayimda = tam 16.000 Hz ornekleme kesmesi
    gSampleTimer = timerBegin(3, 5, true);
    timerAttachInterrupt(gSampleTimer, &onAudioTimer, false);
    timerAlarmWrite(gSampleTimer, 1000, true);
    timerAlarmEnable(gSampleTimer);

    xTaskCreatePinnedToCore(audioTask, "engine_audio", 4096, nullptr, 2, nullptr, 1);
    Serial.printf("[SES] Mini-NFS v9 (7-Bant PSOLA, %u KB) + 78.125kHz 10-bit PWM hazir (GPIO %u)\n",
                  static_cast<unsigned>(sizeof(TRANSIT_V9_DATA) / 1024u), gAudioPin);
}

static void syncFrom(const EngineSim& sim, const TuningConfig& cfg) {
    gParams.rpm              = sim.rpm;
    gParams.throttle         = sim.throttle;
    gParams.boost            = sim.boost;
    gParams.wheelSpeed       = sim.wheelSpeed;
    gParams.gear             = sim.gear;
    gParams.running          = sim.running;
    gParams.cranking         = sim.cranking;
    gParams.revCut           = sim.revLimiterCut;
    gParams.stallUntilMs     = sim.stallUntilMs;
    gParams.shutdownStartMs  = sim.shutdownStartMs;
    gParams.shutdownUntilMs  = sim.shutdownUntilMs;
    gParams.gearShiftMs      = sim.gearShiftMs;
    gParams.overrunPopMs     = sim.overrunPopMs;
    gParams.blowOffUntilMs   = sim.blowOffUntilMs;

    gParams.redlineRpm       = cfg.redlineRpm;
    gParams.dieselClatter    = cfg.dieselClatter;
    gParams.bassWeight       = cfg.bassWeight;
    gParams.exhaustRasp      = cfg.exhaustRasp;
    gParams.turboLevel       = cfg.turboLevel;
    gParams.gearWhine        = cfg.gearWhine;
    gParams.reverseBeep      = cfg.reverseBeep;
    gParams.reverseBeepLevel = cfg.reverseBeepLevel;
    gParams.hpfCutoffHz      = cfg.hpfCutoffHz;
    gParams.lpfCutoffHz      = cfg.lpfCutoffHz;
    gParams.masterGain       = cfg.masterGain;
}

static void setHorn(bool active) {
    gParams.hornActive = active;
}

} // namespace EngineAudio
