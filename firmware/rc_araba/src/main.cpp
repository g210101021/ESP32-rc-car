#include <Arduino.h>
#include <Bluepad32.h>
extern "C" {
#include <uni_hid_device.h>
}
#include <WiFi.h>
#include <WebServer.h>
#include <driver/ledc.h>
#include "tuning_config.h"
#include "engine_sim.h"
#include "engine_audio.h"
#include "dfplayer_mini.h"

// Donanim Pinleri (ESP32 DevKit V4 - Faz 2/3/4/5 dogrulandi)
static constexpr uint8_t PIN_SERVO     = 18;
static constexpr uint8_t PIN_PIEZO_A   = 25; // DRV8833 IN3 (100-120kHz itme-cekme faz A)
static constexpr uint8_t PIN_PIEZO_B   = 32; // DRV8833 IN4 (180 derece ters faz B -> 0V DC ofset)
static constexpr uint8_t PIN_IN1       = 26; // DRV8833 IN1 (Arka motor)
static constexpr uint8_t PIN_IN2       = 27; // DRV8833 IN2 (Arka motor)
static constexpr uint8_t PIN_AUDIO_PDM = 23; // 78.125kHz PWM ses -> 330R + 0.1uF -> W103 -> 15k -> PAM8610
static constexpr uint8_t PIN_DF_RX     = 16; // ESP32 RX2 <- DFPlayer Pin 3 (TX)
static constexpr uint8_t PIN_DF_TX     = 17; // ESP32 TX2 -> 1k -> DFPlayer Pin 2 (RX)
static constexpr uint8_t PIN_DF_BUSY   = 34; // Input-only <- DFPlayer Pin 16 (BUSY, LOW=caliyor)
static constexpr uint8_t PIN_BEMF_A    = 35; // ADC1_CH7 <- OUT1 (33k/33k(3V3)/15k bolucu)
static constexpr uint8_t PIN_BEMF_B    = 39; // ADC1_CH3 (VN) <- OUT2 (33k/33k(3V3)/15k bolucu)
static constexpr uint8_t PIN_LED       = 2;
static constexpr uint8_t PIN_BOOT      = 0;

// LEDC Kanallari: 0 -> Timer 0 (50Hz), 2 & 3 -> Timer 1 (20kHz), 4 & 5 -> Timer 2 (piezo), 6 -> Timer 3 (78kHz ses)
static constexpr uint8_t CH_SERVO   = 0;
static constexpr uint8_t CH_IN1     = 2;
static constexpr uint8_t CH_IN2     = 3;
static constexpr uint8_t CH_PIEZO_A = 4;
static constexpr uint8_t CH_PIEZO_B = 5;

static constexpr uint32_t SERVO_FREQ_HZ  = 50;
static constexpr uint8_t  SERVO_RES_BIT  = 16;
static constexpr uint16_t SERVO_ABS_MIN  = 1280;
static constexpr uint16_t SERVO_ABS_MAX  = 1870;
static constexpr uint16_t DEF_CENTER_US  = 1600;

// DRV8833 Slow Decay 20kHz PWM
static constexpr uint32_t MOTOR_FREQ_HZ   = 20000;
static constexpr uint8_t  MOTOR_RES_BIT   = 10;
static constexpr uint16_t MOTOR_MAX_DUTY  = (1u << MOTOR_RES_BIT) - 1u; // 1023
static constexpr int      HARD_CAP_PCT    = 85;
static constexpr uint32_t WIFI_DEADMAN_MS = 1500;

// Piezo Ultrasonic Atomizer (~108-113kHz, DRV8833 Kanal B cift faz itme-cekme -> 0V DC ofset)
static constexpr uint32_t PIEZO_MIN_HZ      = 100000;
static constexpr uint32_t PIEZO_MAX_HZ      = 120000;
static constexpr uint8_t  PIEZO_RES_BIT     = 8;
static constexpr uint16_t PIEZO_HALF_PERIOD = 128;   // 8-bit yarim periyot (180 derece faz farki)
static constexpr uint8_t  PIEZO_SAFE_DUTY   = 115;   // ~%45 aktif -> ~460ns Coast olu zaman + simetrik AC
static constexpr uint32_t PIEZO_DRY_MAX_MS  = 45000; // 45sn kesintisiz kullanimda kuru koruma

static WebServer     webServer(80);
static ControllerPtr activePad = nullptr;
static TuningConfig  cfg;

static bool     wifiFallbackMode = false;
static int      currentMotorPct  = 0;
static uint16_t currentServoUs   = DEF_CENTER_US;
static uint32_t lastWifiCmdMs    = 0;

// Piezo durum degiskenleri (25 Hz / 40 ms oransal Burst PWM + birikimli kuru koruma)
static constexpr uint32_t MIST_BURST_PERIOD_MS = 40;
static bool     autoMistEnabled   = true;
static bool     mistOutputOn      = false;
static float    mistTargetLevel   = 0.0f; // 0.0..1.0 istenen duman yogunlugu
static uint32_t mistActiveAccumMs = 0;    // birikimli aktif piezo suresi
static uint32_t mistLastTickMs    = 0;
static bool     mistDryLocked     = false;

// USB Seri canli studyo koprusu durumu
static bool     liveBridgeActive = false;
static bool     liveAllowDrive   = false;
static float    liveSteerRaw     = 0.0f;
static uint32_t liveLastMs       = 0;
static char     serialLineBuf[128];
static size_t   serialLineLen    = 0;

// Merkez donusu MG90S olu-bant (deadband) telafisi
static int      prevSteerZone    = 0; // -1 sag, 0 merkez, +1 sol
static uint16_t kickBiasUs       = 0;
static int      kickDirSign      = 0;
static uint32_t kickUntilMs      = 0;

// Tus kenar algilama
static uint8_t  prevDpad         = 0;
static bool     prevBtnX         = false;
static bool     prevBtnY         = false;
static bool     prevBtnR1        = false;
static bool     prevBtnL1        = false;
static bool     l1UsedCombo      = false;
static bool     prevBtnStart     = false;
static bool     prevBtnSelect    = false;
static bool     prevBtnGearUp    = false;
static bool     prevBtnGearDn    = false;
static bool     prevBtnRadio     = false;
static bool     prevBtnNextTrack = false;
static bool     prevBtnEx1       = false;
static bool     prevBtnEx2       = false;
static bool     prevBtnEx3       = false;
static bool     prevBtnEx4       = false;
static bool     prevBtnA         = false;
static bool     prevBtnB         = false;
static bool     prevThumbL       = false;
static bool     prevThumbR       = false;
static bool     xSoundHeld       = false;
static bool     seenAnalogRT     = false;
static bool     seenAnalogLT     = false;
static uint32_t r2DigitalSinceMs = 0;
static uint32_t l2DigitalSinceMs = 0;
static bool     loggedRtMode     = false;
static bool     isRainbowGreen   = false;
static bool     btRawDump        = false;
static uint32_t lastRawDumpMs    = 0;
static bool     prevBootDown     = false;
static uint32_t bootDownMs       = 0;

// Ham Bluetooth HID paket yakalayici + BIGBIG WON Rainbow 2 SE (Yesil XInput BLE, 331B desc, 17B report) tam cozucu
static report_parse_input_report_fn_t origParseInputReport = nullptr;
static bool     rainbowCustomParser = false;
static uint8_t  rawHidBuf[64]      = {0};
static uint8_t  lastHidPrinted[64] = {0};
static volatile uint16_t rawHidLen = 0;
static volatile uint32_t rawHidSeq = 0;
static uint32_t lastPrintedHidSeq  = 0;
static uint32_t lastHidDumpMs      = 0;
static bool     hidDumpEnabled     = false;

static void onRawHidInputReport(struct uni_hid_device_s* d, const uint8_t* report, uint16_t report_len) {
    uint16_t n = report_len > sizeof(rawHidBuf) ? sizeof(rawHidBuf) : report_len;
    if (report && n > 0) {
        memcpy(rawHidBuf, report, n);
        rawHidLen = n;
        rawHidSeq++;
    }
    if (rainbowCustomParser && d && report) {
        if (report_len >= 17 && report[0] == 0x01) {
            d->controller.klass = UNI_CONTROLLER_CLASS_GAMEPAD;
            uni_gamepad_t* gp = &d->controller.gamepad;
            auto u16ToAxis = [](uint8_t lo, uint8_t hi) -> int32_t {
                int32_t v = static_cast<int32_t>(static_cast<uint16_t>(lo) | (static_cast<uint16_t>(hi) << 8));
                return (v - 32768) / 64; // 0->-512, 32767/32768->0, 65535->+511
            };
            gp->axis_x   = u16ToAxis(report[1], report[2]);
            gp->axis_y   = u16ToAxis(report[3], report[4]);
            gp->axis_rx  = u16ToAxis(report[5], report[6]);
            gp->axis_ry  = u16ToAxis(report[7], report[8]);
            gp->brake    = static_cast<int32_t>((static_cast<uint16_t>(report[9])  | (static_cast<uint16_t>(report[10]) << 8)) & 0x03FFu);
            gp->throttle = static_cast<int32_t>((static_cast<uint16_t>(report[11]) | (static_cast<uint16_t>(report[12]) << 8)) & 0x03FFu);

            uint8_t dp = 0;
            switch (report[13] & 0x0Fu) {
                case 1: dp = DPAD_UP; break;
                case 2: dp = DPAD_UP | DPAD_RIGHT; break;
                case 3: dp = DPAD_RIGHT; break;
                case 4: dp = DPAD_DOWN | DPAD_RIGHT; break;
                case 5: dp = DPAD_DOWN; break;
                case 6: dp = DPAD_DOWN | DPAD_LEFT; break;
                case 7: dp = DPAD_LEFT; break;
                case 8: dp = DPAD_UP | DPAD_LEFT; break;
                default: dp = 0; break;
            }
            gp->dpad = dp;

            uint8_t b14 = report[14];
            uint8_t b15 = report[15];
            uint8_t b16 = report[16];
            uint16_t btns = 0;
            if (b14 & 0x01u) btns |= BUTTON_A;
            if (b14 & 0x02u) btns |= BUTTON_B;
            if (b14 & 0x04u) btns |= BUTTON_X;
            if (b14 & 0x08u) btns |= BUTTON_Y;
            if (b14 & 0x10u) btns |= BUTTON_SHOULDER_L; // L1
            if (b14 & 0x20u) btns |= BUTTON_SHOULDER_R; // R1
            if (b15 & 0x10u) btns |= BUTTON_TRIGGER_L;  // L2 (dijital)
            if (b15 & 0x20u) btns |= BUTTON_TRIGGER_R;  // R2 (dijital)
            if (b15 & 0x01u) btns |= BUTTON_THUMB_L;    // L3
            if (b15 & 0x02u) btns |= BUTTON_THUMB_R;    // R3
            gp->buttons = btns;

            uint8_t misc = 0;
            if (b15 & 0x04u) misc |= MISC_BUTTON_SYSTEM;
            if ((b14 & 0x40u) || (b16 & 0x01u)) misc |= MISC_BUTTON_SELECT;
            if (b14 & 0x80u) misc |= MISC_BUTTON_START;
            if (b15 & 0x08u) misc |= MISC_BUTTON_CAPTURE;
            gp->misc_buttons = misc;
        } else if (report_len >= 2 && report[0] == 0x04) {
            d->controller.battery = report[1];
        }
        return;
    }
    if (origParseInputReport) {
        origParseInputReport(d, report, report_len);
    }
}

static void dumpHidInfo(ControllerPtr ctl) {
    if (!ctl) { Serial.println("[HID] Bagli kol yok"); return; }
    uni_hid_device_t* d = uni_hid_device_get_instance_for_idx(ctl->index());
    if (!d) { Serial.println("[HID] Device bulunamadi"); return; }
    Serial.printf("[HID_INFO] idx=%d vid=0x%04x pid=0x%04x descLen=%u parseUsage=%d parseRaw=%d\n",
                  ctl->index(), d->vendor_id, d->product_id, d->hid_descriptor_len,
                  d->report_parser.parse_usage ? 1 : 0,
                  d->report_parser.parse_input_report ? 1 : 0);
    for (uint16_t i = 0; i < d->hid_descriptor_len; i += 24) {
        Serial.printf("[HID_DESC %03u]", i);
        for (uint16_t j = i; j < d->hid_descriptor_len && j < i + 24; j++) {
            Serial.printf(" %02X", d->hid_descriptor[j]);
        }
        Serial.println();
    }
}

// Sanal motor/vites/debriyaj durumu, DFPlayer ve onbelleklenmis kumanda girdileri
static EngineSim    engine;
static DFPlayerMini dfp;
static float    padThrottle      = 0.0f;
static float    padClutch        = 0.0f;
static float    padBrake         = 0.0f;
static bool     padManualMist    = false;
static bool     padEmergStop     = false;
static uint32_t lastSimTickMs    = 0;
static uint32_t lastTelemetryMs  = 0;

// Back-EMF Diferansiyel ADC1 Hiz Olcumu & Kapali Dongu Tork PI (G35=OUT1, G39=OUT2)
static constexpr float BEMF_DIV_SCALE = 4.20f; // 33k/33k/15k ofsetli bolucu kazanci: 1 / 0.2381
static bool     bemfHardwareOk   = false;
static bool     bemfDumpEnabled  = false;
static float    bemfZeroA_mV     = 786.0f;
static float    bemfZeroB_mV     = 786.0f;
static float    bemfZeroDiff_mV  = 0.0f;
static float    bemfRawA_mV      = 0.0f;
static float    bemfRawB_mV      = 0.0f;
static float    bemfFilt_mV      = 0.0f;
static float    bemfTarget_mV    = 0.0f;
static float    bemfIntPct       = 0.0f;
static int      bemfLastPidPct   = 0;
static int      lastBrakeCmd     = 0;
static uint32_t lastBemfSampleMs = 0;
static uint32_t lastBemfDumpMs   = 0;

static void writeServoUs(uint16_t us) {
    us = constrain(us, SERVO_ABS_MIN, SERVO_ABS_MAX);
    currentServoUs = us;
    uint32_t duty = (static_cast<uint32_t>(us) * 65536UL) / 20000UL;
    ledcWrite(CH_SERVO, duty);
}

static void steerWithDeadbandComp(float steerRaw /* -1.0..+1.0, negatif=sol */) {
    float shaped = applyDeadzoneAndExpo(steerRaw, cfg.steerDeadzone, cfg.steerExpo, true);
    int zone = (shaped < -0.02f) ? 1 : ((shaped > 0.02f) ? -1 : 0);

    // Uzak konumdan tam merkeze donerken kisa geri-tepme telafisi
    if (zone == 0 && prevSteerZone != 0 && cfg.steerDeadbandKickUs > 0) {
        kickDirSign = -prevSteerZone;
        kickBiasUs  = cfg.steerDeadbandKickUs;
        kickUntilMs = millis() + 45;
    }
    if (zone != 0) {
        kickUntilMs = 0;
        prevSteerZone = zone;
    } else if (millis() >= kickUntilMs) {
        prevSteerZone = 0;
    }

    uint16_t targetUs = cfg.steerCenterUs;
    if (shaped < 0.0f) {
        targetUs = cfg.steerCenterUs + static_cast<uint16_t>((-shaped) * static_cast<float>(cfg.steerLeftUs - cfg.steerCenterUs));
    } else if (shaped > 0.0f) {
        targetUs = cfg.steerCenterUs - static_cast<uint16_t>(shaped * static_cast<float>(cfg.steerCenterUs - cfg.steerRightUs));
    } else if (millis() < kickUntilMs) {
        targetUs = static_cast<uint16_t>(static_cast<int>(cfg.steerCenterUs) + kickDirSign * static_cast<int>(kickBiasUs));
    }
    writeServoUs(targetUs);
}

// DRV8833 Slow Decay: aktif bacak HIGH (1023), diger bacak (1023 - duty)
// pct == 0 & brakePct == 0 -> Coast (0, 0) tam serbest teker!
// pct == 0 & brakePct > 0  -> Oransal elektromanyetik motor freni / yigilma (IN1=IN2=brakeDuty)!
// allowTorqueBoost == true -> Back-EMF PI engel/rampada 1. vites hizini korurken %85 tam torka cikabilir!
static void setMotorSlowDecay(int pct, int brakePct = 0, bool allowTorqueBoost = false) {
    int cap = allowTorqueBoost ? HARD_CAP_PCT : constrain(cfg.speedCapPct, 35, HARD_CAP_PCT);
    pct = constrain(pct, -cap, cap);
    currentMotorPct = pct;
    lastBrakeCmd    = (pct == 0) ? constrain(brakePct, 0, 100) : 0;
    if (pct == 0) {
        if (brakePct > 2) {
            uint32_t bDuty = (static_cast<uint32_t>(constrain(brakePct, 0, 100)) * MOTOR_MAX_DUTY) / 100UL;
            ledcWrite(CH_IN1, bDuty);
            ledcWrite(CH_IN2, bDuty);
        } else {
            ledcWrite(CH_IN1, 0);
            ledcWrite(CH_IN2, 0);
        }
        return;
    }
    int hwPct = -pct; // Ileri/geri yon duzeltmesi
    uint32_t duty = (static_cast<uint32_t>(abs(hwPct)) * MOTOR_MAX_DUTY) / 100UL;
    uint32_t inv  = MOTOR_MAX_DUTY - duty;
    if (hwPct > 0) {
        ledcWrite(CH_IN1, MOTOR_MAX_DUTY);
        ledcWrite(CH_IN2, inv);
    } else {
        ledcWrite(CH_IN1, inv);
        ledcWrite(CH_IN2, MOTOR_MAX_DUTY);
    }
}

static void calibrateBemfZero() {
    ledcWrite(CH_IN1, 0);
    ledcWrite(CH_IN2, 0);
    delay(6);
    uint32_t sumA = 0, sumB = 0;
    for (int i = 0; i < 32; ++i) {
        sumA += analogReadMilliVolts(PIN_BEMF_A);
        sumB += analogReadMilliVolts(PIN_BEMF_B);
    }
    bemfZeroA_mV    = static_cast<float>(sumA) / 32.0f;
    bemfZeroB_mV    = static_cast<float>(sumB) / 32.0f;
    bemfZeroDiff_mV = bemfZeroA_mV - bemfZeroB_mV;
    bemfFilt_mV     = 0.0f;
    bemfIntPct      = 0.0f;
    bemfHardwareOk  = (bemfZeroA_mV >= 400.0f && bemfZeroA_mV <= 1500.0f &&
                       bemfZeroB_mV >= 400.0f && bemfZeroB_mV <= 1500.0f);
    Serial.printf("[BEMF] Sifir: G35=%.0fmV G39=%.0fmV Fark=%.1fmV | Donanim=%s\n",
                  bemfZeroA_mV, bemfZeroB_mV, bemfZeroDiff_mV,
                  bemfHardwareOk ? "HAZIR (Kapali Dongu PID AKTIF)" : "BULUNAMADI (Acik Dongu)");
}

static void sampleBemfWindow(int restoreMotorPct, int restoreBrakePct, bool restoreBoost) {
    // 1.15 ms kisa Coast penceresi: bobin sonumu (800 us) + 8 cift ADC1 okuma -> hemen PWM'e don
    ledcWrite(CH_IN1, 0);
    ledcWrite(CH_IN2, 0);
    delayMicroseconds(800);
    uint32_t sumA = 0, sumB = 0;
    for (int i = 0; i < 8; ++i) {
        sumA += analogReadMilliVolts(PIN_BEMF_A);
        sumB += analogReadMilliVolts(PIN_BEMF_B);
    }
    setMotorSlowDecay(restoreMotorPct, restoreBrakePct, restoreBoost);

    bemfRawA_mV = static_cast<float>(sumA) * 0.125f;
    bemfRawB_mV = static_cast<float>(sumB) * 0.125f;
    float diffAdc = (bemfRawA_mV - bemfRawB_mV) - bemfZeroDiff_mV;
    float motorMv = diffAdc * BEMF_DIV_SCALE;
    if (fabsf(motorMv) < 35.0f) motorMv = 0.0f; // kucuk ADC gurultu olu-bandi
    bemfFilt_mV += (motorMv - bemfFilt_mV) * 0.35f;
}

static int applyBemfSpeedPid(int openLoopPct, float targetWheelSpd, float dt) {
    if (!cfg.bemfEnable || !bemfHardwareOk || openLoopPct == 0) {
        bemfIntPct     = 0.0f;
        bemfTarget_mV  = 0.0f;
        bemfLastPidPct = openLoopPct;
        return openLoopPct;
    }
    float sign       = (openLoopPct > 0) ? 1.0f : -1.0f;
    bemfTarget_mV    = fabsf(targetWheelSpd) * cfg.bemfFullMv;
    float actualMv   = fabsf(bemfFilt_mV);
    float errMv      = bemfTarget_mV - actualMv;

    // Anti-windup integral: duz zeminde yavaslatir (-35%), hali/rampada tam torka (+65%) kadar destekler
    bemfIntPct = constrain(bemfIntPct + errMv * cfg.bemfKi * dt, -35.0f, 65.0f);
    float ffPct = static_cast<float>(abs(openLoopPct));
    float cmd   = ffPct + errMv * cfg.bemfKp + bemfIntPct;
    int mag     = constrain(static_cast<int>(lroundf(cmd)), 12, HARD_CAP_PCT);
    bemfLastPidPct = static_cast<int>(sign) * mag;
    return bemfLastPidPct;
}

// Cift faz itme-cekme (+/-8.4V, 0V DC ofset): bobin DC doyumunu onler, pasifte iki uc LOW (Coast).
static void applyPiezoOutputs(bool active) {
    uint32_t duty   = active ? PIEZO_SAFE_DUTY : 0u;
    uint32_t hpoint = active ? PIEZO_HALF_PERIOD : 0u;
    ledc_set_duty_with_hpoint(LEDC_HIGH_SPEED_MODE, static_cast<ledc_channel_t>(CH_PIEZO_A), duty, 0u);
    ledc_set_duty_with_hpoint(LEDC_HIGH_SPEED_MODE, static_cast<ledc_channel_t>(CH_PIEZO_B), duty, hpoint);
    ledc_update_duty(LEDC_HIGH_SPEED_MODE, static_cast<ledc_channel_t>(CH_PIEZO_A));
    ledc_update_duty(LEDC_HIGH_SPEED_MODE, static_cast<ledc_channel_t>(CH_PIEZO_B));
}

static void updateMistLevel(float level01, uint32_t now) {
    uint32_t dt = (mistLastTickMs == 0) ? 0u : (now - mistLastTickMs);
    if (dt > 100u) dt = 100u;
    mistLastTickMs = now;

    mistTargetLevel = constrain(level01, 0.0f, 1.0f);

    if (mistTargetLevel <= 0.05f) {
        mistDryLocked = false;
        // Kapaliyken kuru-koruma sayacini 2x hizla sogut
        uint32_t cool = dt * 2u;
        mistActiveAccumMs = (mistActiveAccumMs > cool) ? (mistActiveAccumMs - cool) : 0u;
        if (mistOutputOn) {
            mistOutputOn = false;
            applyPiezoOutputs(false);
        }
        return;
    }

    if (mistDryLocked) {
        if (mistOutputOn) {
            mistOutputOn = false;
            applyPiezoOutputs(false);
        }
        return;
    }

    uint32_t onMs = static_cast<uint32_t>(lroundf(mistTargetLevel * static_cast<float>(MIST_BURST_PERIOD_MS)));
    bool wantOut  = (mistTargetLevel >= 0.96f) || ((now % MIST_BURST_PERIOD_MS) < onMs);

    if (wantOut) {
        mistActiveAccumMs += dt;
        if (mistActiveAccumMs > PIEZO_DRY_MAX_MS) {
            mistDryLocked = true;
            wantOut = false;
            Serial.println("[PIEZO] 45 sn birikimli kuru-yanma korumasi devreye girdi");
        }
    }

    if (wantOut != mistOutputOn) {
        mistOutputOn = wantOut;
        applyPiezoOutputs(mistOutputOn);
    }
}

static void updateMist(bool wantOn) {
    updateMistLevel(wantOn ? 1.0f : 0.0f, millis());
}

static void failSafeStop() {
    setMotorSlowDecay(0);
    writeServoUs(cfg.steerCenterUs);
    updateMist(false);
}

static void saveTrim() {
    saveTuningConfig(cfg);
}

static void adjustPiezoFreq(int32_t deltaHz) {
    int32_t nextHz = static_cast<int32_t>(cfg.piezoFreqHz) + deltaHz;
    cfg.piezoFreqHz = constrain(nextHz, static_cast<int32_t>(PIEZO_MIN_HZ), static_cast<int32_t>(PIEZO_MAX_HZ));
    ledcChangeFrequency(CH_PIEZO_A, cfg.piezoFreqHz, PIEZO_RES_BIT);
    applyPiezoOutputs(mistOutputOn);
    saveTrim();
    Serial.printf("[PIEZO] Frekans -> %lu Hz\n", (unsigned long)cfg.piezoFreqHz);
}

static void handleSerialLine(char* line, uint32_t now) {
    while (*line == ' ' || *line == '\r' || *line == '\n') ++line;
    if (!*line) return;

    if (!strcmp(line, "PING")) {
        Serial.println("PONG");
        return;
    }
    if (!strcmp(line, "SAVE")) {
        saveTuningConfig(cfg);
        Serial.println("SAVED");
        return;
    }
    if (!strcmp(line, "RESET")) {
        cfg = TuningConfig();
        saveTuningConfig(cfg);
        EngineAudio::syncFrom(engine, cfg);
        Serial.println("RESET_OK");
        return;
    }
    if (!strncmp(line, "SET ", 4)) {
        char* key = line + 4;
        char* sp  = strchr(key, ' ');
        if (!sp) return;
        *sp = '\0';
        float val = strtof(sp + 1, nullptr);
        if (applyConfigKey(cfg, key, val)) {
            EngineAudio::syncFrom(engine, cfg);
        }
        return;
    }
    if (!strncmp(line, "CMD ", 4)) {
        const char* op = line + 4;
        if (!strcmp(op, "crank"))      engine.startCrank(now);
        else if (!strcmp(op, "stop"))  engine.killEngine(now, false);
        else if (!strcmp(op, "ign"))   engine.toggleIgnition(now);
        else if (!strcmp(op, "shift+")) engine.shiftGear(1, cfg, now);
        else if (!strcmp(op, "shift-")) engine.shiftGear(-1, cfg, now);
        else if (!strcmp(op, "mode"))   engine.toggleManualMode(cfg, now);
        else if (!strcmp(op, "auto"))   { if (engine.manualMode) engine.toggleManualMode(cfg, now); }
        else if (!strcmp(op, "manual")) { if (!engine.manualMode) engine.toggleManualMode(cfg, now); }
        else if (!strcmp(op, "automist1")) autoMistEnabled = true;
        else if (!strcmp(op, "automist0")) autoMistEnabled = false;
        EngineAudio::syncFrom(engine, cfg);
        return;
    }
    if (!strcmp(line, "DF_STATUS")) { dfp.printStatus(); return; }
    if (!strcmp(line, "BT_DUMP1"))  { btRawDump = true;  Serial.println("[RAW] Acik"); return; }
    if (!strcmp(line, "BT_DUMP0"))  { btRawDump = false; Serial.println("[RAW] Kapali"); return; }
    if (!strcmp(line, "HID_INFO"))  { dumpHidInfo(activePad); return; }
    if (!strcmp(line, "HID_DUMP1")) { hidDumpEnabled = true;  Serial.println("[HID] Dump Acik"); return; }
    if (!strcmp(line, "HID_DUMP0")) { hidDumpEnabled = false; Serial.println("[HID] Dump Kapali"); return; }
    if (!strcmp(line, "BEMF_CAL"))  { calibrateBemfZero(); return; }
    if (!strcmp(line, "BEMF_DUMP1")) { bemfDumpEnabled = true;  Serial.println("[BEMF] Dump Acik"); return; }
    if (!strcmp(line, "BEMF_DUMP0")) { bemfDumpEnabled = false; Serial.println("[BEMF] Dump Kapali"); return; }
    if (!strcmp(line, "GET_MAP")) {
        Serial.printf("[MAP] mapSteerAxis=%u mapThrAxis=%u mapCltAxis=%u mapBtnGearUp=%u mapBtnGearDn=%u mapBtnIgn=%u mapBtnMode=%u mapBtnBrake=%u mapBtnMist=%u mapBtnSarimsak=%u mapBtnHorn=%u mapBtnRadio=%u mapBtnNextTrack=%u mapBtnExtra1=%u mapBtnExtra2=%u mapBtnExtra3=%u mapBtnExtra4=%u\n",
                      cfg.mapSteerAxis, cfg.mapThrAxis, cfg.mapCltAxis,
                      cfg.mapBtnGearUp, cfg.mapBtnGearDn, cfg.mapBtnIgn, cfg.mapBtnMode,
                      cfg.mapBtnBrake, cfg.mapBtnMist, cfg.mapBtnSarimsak, cfg.mapBtnHorn,
                      cfg.mapBtnRadio, cfg.mapBtnNextTrack,
                      cfg.mapBtnExtra1, cfg.mapBtnExtra2, cfg.mapBtnExtra3, cfg.mapBtnExtra4);
        return;
    }
    if (!strcmp(line, "DF_HORN"))   { dfp.playHorn();    return; }
    if (!strcmp(line, "DF_NEXT"))   { dfp.nextTrack();   return; }
    if (!strcmp(line, "DF_PREV"))   { dfp.prevTrack();   return; }
    if (!strcmp(line, "DF_PAUSE"))  { dfp.toggleRadio(); return; }
    if (!strcmp(line, "DF_STOP"))   { dfp.stop();        return; }
    if (!strncmp(line, "DF_PLAY ", 8)) {
        dfp.playTrack(static_cast<uint16_t>(atoi(line + 8)));
        return;
    }
    if (!strncmp(line, "DF_VOL ", 7)) {
        dfp.setVolume(static_cast<uint8_t>(constrain(atoi(line + 7), 0, 30)));
        return;
    }
    if (!strncmp(line, "DF_FOLDER ", 10)) {
        int fl = 1, tr = 1;
        if (sscanf(line + 10, "%d %d", &fl, &tr) >= 2) dfp.playFolder(fl, tr);
        return;
    }
    if (!strncmp(line, "LIVE ", 5)) {
        // LIVE <drive 0|1> <steer -1..1> <thr 0..1> <clt 0..1> <brk 0..1> <emerg 0|1> <mist 0|1>
        int drv = 0, emg = 0, mst = 0;
        float st = 0.0f, th = 0.0f, cl = 0.0f, br = 0.0f;
        if (sscanf(line + 5, "%d %f %f %f %f %d %d", &drv, &st, &th, &cl, &br, &emg, &mst) >= 5) {
            liveBridgeActive = true;
            liveLastMs       = now;
            liveAllowDrive   = (drv != 0);
            liveSteerRaw     = constrain(st, -1.0f, 1.0f);
            padThrottle      = constrain(th, 0.0f, 1.0f);
            padClutch        = engine.manualMode ? constrain(cl, 0.0f, 1.0f) : 0.0f;
            padBrake         = constrain(br, 0.0f, 1.0f);
            padEmergStop     = (emg != 0);
            padManualMist    = (mst != 0);
            steerWithDeadbandComp(liveAllowDrive ? liveSteerRaw : 0.0f);
        }
    }
}

static void pollSerialCommands(uint32_t now) {
    while (Serial.available() > 0) {
        int ch = Serial.read();
        if (ch < 0) break;
        if (ch == '\n' || ch == '\r') {
            if (serialLineLen > 0) {
                serialLineBuf[serialLineLen] = '\0';
                handleSerialLine(serialLineBuf, now);
                serialLineLen = 0;
            }
        } else if (serialLineLen + 1 < sizeof(serialLineBuf)) {
            serialLineBuf[serialLineLen++] = static_cast<char>(ch);
        } else {
            serialLineLen = 0; // tasan satiri at
        }
    }
}

// --- Bluepad32 Geri Cagrilari ---
static void onConnectedController(ControllerPtr ctl) {
    if (activePad == nullptr) {
        activePad = ctl;
        ControllerProperties p = ctl->getProperties();
        isRainbowGreen = (p.vendor_id == 0x045e && p.product_id == 0x02e0);
        uni_hid_device_t* dev = uni_hid_device_get_instance_for_idx(ctl->index());
        rainbowCustomParser = (dev && isRainbowGreen && dev->hid_descriptor_len == 331);
        if (dev && dev->report_parser.parse_input_report != onRawHidInputReport) {
            origParseInputReport = dev->report_parser.parse_input_report;
            dev->report_parser.parse_input_report = onRawHidInputReport;
        }
        if (rainbowCustomParser) {
            dev->report_parser.init_report = nullptr;
            dev->report_parser.parse_usage = nullptr;
        }
        Serial.printf("[BT] Baglandi: %s (VID=0x%04x PID=0x%04x) %s\n",
                      ctl->getModelName().c_str(), p.vendor_id, p.product_id,
                      rainbowCustomParser ? "[Rainbow2SE Ozel Tam HID Cozucu AKTIF]" : "[Standart]");
        ctl->playDualRumble(0, 180, 0x60, 0x40);
        if (engine.manualMode && !engine.running && !engine.cranking) {
            engine.startCrank(millis());
        }
    }
}

static void onDisconnectedController(ControllerPtr ctl) {
    if (activePad == ctl) {
        Serial.println("[BT] Kumanda ayrildi -> guvenli durus");
        activePad = nullptr;
        padThrottle = 0.0f;
        padClutch   = 0.0f;
        padBrake    = 1.0f;
        padManualMist = false;
        padEmergStop  = false;
        xSoundHeld    = false;
        seenAnalogRT  = false;
        seenAnalogLT  = false;
        loggedRtMode  = false;
        isRainbowGreen = false;
        rainbowCustomParser = false;
        origParseInputReport = nullptr;
        EngineAudio::setHorn(false);
        dfp.stop();
        engine.wheelSpeed = 0.0f;
        engine.killEngine(millis(), false);
        EngineAudio::syncFrom(engine, cfg);
        failSafeStop();
    }
}

static float readMappedAxis(ControllerPtr ctl, uint8_t axisId, bool signedCenter) {
    int raw = 0;
    switch (axisId) {
        case 1: raw = ctl->axisX(); break;
        case 2: raw = ctl->axisY(); break;
        case 3: raw = ctl->axisRX(); break;
        case 4: raw = ctl->axisRY(); break;
        case 5: return constrain(static_cast<float>(ctl->throttle()) / 1023.0f, 0.0f, 1.0f);
        case 6: return constrain(static_cast<float>(ctl->brake()) / 1023.0f, 0.0f, 1.0f);
        default: return 0.0f;
    }
    if (signedCenter) return constrain(static_cast<float>(raw) / 512.0f, -1.0f, 1.0f);
    return constrain(static_cast<float>(-raw) / 512.0f, 0.0f, 1.0f);
}

static bool readMappedBtn(ControllerPtr ctl, uint8_t code) {
    if (code == 0) return false;
    uint8_t kind = code & 0xF0;
    uint8_t bit  = code & 0x0F;
    if (kind == 0x10) return ((ctl->buttons() >> bit) & 1u) != 0;
    if (kind == 0x20) return ((ctl->miscButtons() >> bit) & 1u) != 0;
    if (kind == 0x30) {
        static constexpr uint8_t dpMask[4] = {DPAD_UP, DPAD_DOWN, DPAD_RIGHT, DPAD_LEFT};
        return (bit < 4) && ((ctl->dpad() & dpMask[bit]) != 0);
    }
    return false;
}

static void processGamepad(ControllerPtr ctl) {
    uint32_t now = millis();
    if (btRawDump && (now - lastRawDumpMs) >= 65) {
        lastRawDumpMs = now;
        Serial.printf("[RAW] X=%d Y=%d RX=%d RY=%d THR=%d BRK=%d BTN=0x%04X MISC=0x%02X DP=0x%02X\n",
                      ctl->axisX(), ctl->axisY(), ctl->axisRX(), ctl->axisRY(),
                      ctl->throttle(), ctl->brake(), ctl->buttons(), ctl->miscButtons(), ctl->dpad());
    }

    // 1. Direksiyon, Gaz ve Debriyaj (NVS'ten canli ogretilebilir eksen haritasi!)
    float steerNormF = readMappedAxis(ctl, cfg.mapSteerAxis, true);
    steerWithDeadbandComp(steerNormF);

    float rtNorm = readMappedAxis(ctl, cfg.mapThrAxis, false);
    float ltNorm = readMappedAxis(ctl, cfg.mapCltAxis, false);

    // 2. Mod / Kombo tusu (Select): tek tik = Manuel/Oto, basili tutup D-Pad/Start/A/B/X/Y = Ayarlar
    bool btnMode = readMappedBtn(ctl, cfg.mapBtnMode);
    if (btnMode && !prevBtnL1) l1UsedCombo = false;

    bool btnBrake    = readMappedBtn(ctl, cfg.mapBtnBrake);
    bool btnMist     = readMappedBtn(ctl, cfg.mapBtnMist);
    bool btnSarimsak = readMappedBtn(ctl, cfg.mapBtnSarimsak);
    bool btnHorn     = readMappedBtn(ctl, cfg.mapBtnHorn);
    bool btnIgn      = readMappedBtn(ctl, cfg.mapBtnIgn);
    bool btnGearUp   = readMappedBtn(ctl, cfg.mapBtnGearUp);
    bool btnGearDn   = readMappedBtn(ctl, cfg.mapBtnGearDn);
    bool btnRadio    = readMappedBtn(ctl, cfg.mapBtnRadio);
    bool btnNextTrk  = readMappedBtn(ctl, cfg.mapBtnNextTrack);
    bool btnEx1      = readMappedBtn(ctl, cfg.mapBtnExtra1);
    bool btnEx2      = readMappedBtn(ctl, cfg.mapBtnExtra2);
    bool btnEx3      = readMappedBtn(ctl, cfg.mapBtnExtra3);
    bool btnEx4      = readMappedBtn(ctl, cfg.mapBtnExtra4);

    padThrottle   = rtNorm;
    padClutch     = engine.manualMode ? ltNorm : 0.0f;
    padBrake      = engine.manualMode ? (btnBrake && !btnMode ? 1.0f : 0.0f) : max(ltNorm, (btnBrake && !btnMode ? 1.0f : 0.0f));
    padEmergStop  = btnBrake && !btnMode;
    padManualMist = btnMist && !btnMode;

    // 3. Kontak / Mars (Mod+Kontak = Trim Sifirla)
    if (btnIgn && !prevBtnStart) {
        if (btnMode) {
            l1UsedCombo = true;
            cfg.steerCenterUs = DEF_CENTER_US;
            saveTrim();
            Serial.printf("[TRIM] Merkez sifirlandi -> %u us\n", cfg.steerCenterUs);
        } else {
            engine.toggleIgnition(now);
        }
    }
    prevBtnStart = btnIgn;

    // Mod tusu kombosuz birakilinca Manuel/Oto gecisi
    if (!btnMode && prevBtnL1 && !l1UsedCombo) {
        engine.toggleManualMode(cfg, now);
    }
    prevBtnL1 = btnMode;

    // 4. Vites + / - (Mod basiliyken Hiz Kademesi %48/%60/%75)
    if (btnGearUp && !prevBtnGearUp) {
        if (btnMode) {
            l1UsedCombo = true;
            cfg.speedCapPct = (cfg.speedCapPct < 55) ? 60 : 75;
            saveTrim();
            Serial.printf("[HIZ] Mod -> %%%d (%s)\n", cfg.speedCapPct, cfg.speedCapPct >= 70 ? "SERI" : "NORMAL");
        } else {
            engine.shiftGear(1, cfg, now);
        }
    }
    prevBtnGearUp = btnGearUp;

    if (btnGearDn && !prevBtnGearDn) {
        if (btnMode) {
            l1UsedCombo = true;
            cfg.speedCapPct = (cfg.speedCapPct > 65) ? 60 : 48;
            saveTrim();
            Serial.printf("[HIZ] Mod -> %%%d (%s)\n", cfg.speedCapPct, cfg.speedCapPct <= 50 ? "AGIR MINIBUS" : "NORMAL");
        } else {
            engine.shiftGear(-1, cfg, now);
        }
    }
    prevBtnGearDn = btnGearDn;

    // 5. Radyo / Sonraki Sarki (Mod basiliyken Direksiyon Trim Sag/Sol)
    if (btnRadio && !prevBtnRadio) {
        if (btnMode) {
            l1UsedCombo = true;
            cfg.steerCenterUs = constrain(cfg.steerCenterUs - 5, 1500, 1700);
            saveTrim();
            Serial.printf("[TRIM] Merkez Sag -> %u us\n", cfg.steerCenterUs);
        } else {
            dfp.toggleRadio();
        }
    }
    prevBtnRadio = btnRadio;

    if (btnNextTrk && !prevBtnNextTrack) {
        if (btnMode) {
            l1UsedCombo = true;
            cfg.steerCenterUs = constrain(cfg.steerCenterUs + 5, 1500, 1700);
            saveTrim();
            Serial.printf("[TRIM] Merkez Sol -> %u us\n", cfg.steerCenterUs);
        } else {
            dfp.nextTrack();
        }
    }
    prevBtnNextTrack = btnNextTrk;

    // 6. Sarimsak (Basili tutarken 01/003.mp3 calar, birakinca durur, tekrar basinca basa sarar) | Mod+Sarimsak = Ses -2
    if (btnMode) {
        if (xSoundHeld) { xSoundHeld = false; dfp.stop(); }
        if (btnSarimsak && !prevBtnX) { l1UsedCombo = true; dfp.adjustVolume(-2); }
    } else {
        if (btnSarimsak && !prevBtnX) {
            xSoundHeld = true;
            dfp.playFolder(1, 3, 0);
        } else if (!btnSarimsak && xSoundHeld) {
            xSoundHeld = false;
            dfp.stop();
        }
    }
    prevBtnX = btnSarimsak;

    // 7. Korna (Basili tuttukca 0ms surekli Transit kornasi) | Mod+Korna = Ses +2
    if (btnMode) {
        EngineAudio::setHorn(false);
        if (btnHorn && !prevBtnY) { l1UsedCombo = true; dfp.adjustVolume(+2); }
    } else {
        EngineAudio::setHorn(btnHorn);
    }
    prevBtnY = btnHorn;

    // 8. Mod+Duman = Oto-Duman ac/kapa | Mod+Fren = DFPlayer Durdur
    if (btnMist && !prevBtnA && btnMode) {
        l1UsedCombo = true;
        autoMistEnabled = !autoMistEnabled;
        Serial.printf("[PIEZO] Otomatik duman %s\n", autoMistEnabled ? "ACIK" : "KAPALI");
    }
    prevBtnA = btnMist;

    if (btnBrake && !prevBtnB && btnMode) {
        l1UsedCombo = true;
        dfp.stop();
    }
    prevBtnB = btnBrake;

    // 9. Ek Tuslar (M1..M4 veya herhangi bir ek tus):
    //    Extra1 = DFPlayer Havali Korna (01/001) | Extra2 = Oto-Duman Ac/Kapa | Extra3 = DF Ses +2 | Extra4 = DF Ses -2
    if (btnEx1 && !prevBtnEx1) dfp.playHorn();
    prevBtnEx1 = btnEx1;

    if (btnEx2 && !prevBtnEx2) {
        autoMistEnabled = !autoMistEnabled;
        Serial.printf("[PIEZO] Otomatik duman %s\n", autoMistEnabled ? "ACIK" : "KAPALI");
    }
    prevBtnEx2 = btnEx2;

    if (btnEx3 && !prevBtnEx3) dfp.adjustVolume(+2);
    prevBtnEx3 = btnEx3;

    if (btnEx4 && !prevBtnEx4) dfp.adjustVolume(-2);
    prevBtnEx4 = btnEx4;
}

// --- Yedek Wi-Fi Telefon Surus Modu (Acilista BOOT basili tutulursa) ---
static const char WIFI_HTML[] PROGMEM = R"HTML(<!doctype html>
<html lang="tr"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
<title>RC Araba (WiFi Yedek)</title>
<style>
body{font-family:system-ui,sans-serif;background:#0f172a;color:#f8fafc;margin:0;padding:14px}
.card{background:#1e293b;border-radius:12px;padding:14px;margin-bottom:12px}
input[type=range]{width:100%;height:38px}
.row{display:flex;gap:8px;margin-top:10px}
button{flex:1;padding:14px;border:0;border-radius:10px;font-size:16px;font-weight:700;color:#fff;background:#334155;touch-action:manipulation}
.go{background:#059669}.rev{background:#d97706}.stp{background:#dc2626}
</style></head><body>
<div class="card">
  <h3>Direksiyon: <span id="sv">1600</span> us</h3>
  <input id="sr" type="range" min="-512" max="512" value="0" oninput="send()" onchange="resetSteer()">
</div>
<div class="card">
  <h3>Gaz Tavani: <span id="gv">60</span>%</h3>
  <input id="gr" type="range" min="20" max="75" value="60" oninput="document.getElementById('gv').textContent=this.value">
  <div class="row">
    <button class="go" onpointerdown="hold(1)" onpointerup="hold(0)" onpointercancel="hold(0)">ILERI</button>
    <button class="rev" onpointerdown="hold(-1)" onpointerup="hold(0)" onpointercancel="hold(0)">GERI</button>
  </div>
  <div class="row"><button class="stp" onclick="hold(0)">DUR</button></div>
</div>
<script>
let dir=0,tm=null;
function send(){
  const s=parseInt(document.getElementById('sr').value,10);
  const p=dir*parseInt(document.getElementById('gr').value,10);
  fetch('/cmd?s='+s+'&m='+p).then(r=>r.json()).then(d=>{document.getElementById('sv').textContent=d.us;}).catch(()=>{});
}
function resetSteer(){ document.getElementById('sr').value=0; send(); }
function hold(d){ dir=d; if(tm){clearInterval(tm);tm=null;} send(); if(d!==0) tm=setInterval(send,250); }
</script></body></html>)HTML";

static void setupWifiFallback() {
    WiFi.mode(WIFI_AP);
    WiFi.softAP("RC-Araba", "12345678");
    webServer.on("/", HTTP_GET, []() { webServer.send_P(200, "text/html; charset=utf-8", WIFI_HTML); });
    webServer.on("/cmd", HTTP_GET, []() {
        int s = webServer.hasArg("s") ? constrain(webServer.arg("s").toInt(), -512, 512) : 0;
        int m = webServer.hasArg("m") ? constrain(webServer.arg("m").toInt(), -HARD_CAP_PCT, HARD_CAP_PCT) : 0;
        steerWithDeadbandComp(static_cast<float>(s) / 512.0f);
        setMotorSlowDecay(m);
        updateMist(autoMistEnabled && abs(m) >= cfg.mistThresholdPct);
        lastWifiCmdMs = millis();
        webServer.send(200, "application/json", "{\"us\":" + String(currentServoUs) + "}");
    });
    webServer.begin();
    Serial.printf("[WIFI] Yedek surus AP aktif -> SSID: RC-Araba | IP: %s\n", WiFi.softAPIP().toString().c_str());
}

void setup() {
    pinMode(PIN_LED, OUTPUT);
    pinMode(PIN_BOOT, INPUT_PULLUP);
    digitalWrite(PIN_LED, LOW);

    Serial.begin(115200);
    delay(200);

    loadTuningConfig(cfg);

    // PWM kurulumu
    ledcSetup(CH_IN1, MOTOR_FREQ_HZ, MOTOR_RES_BIT);
    ledcAttachPin(PIN_IN1, CH_IN1);
    ledcSetup(CH_IN2, MOTOR_FREQ_HZ, MOTOR_RES_BIT);
    ledcAttachPin(PIN_IN2, CH_IN2);
    setMotorSlowDecay(0);

    analogReadResolution(12);
    analogSetPinAttenuation(PIN_BEMF_A, ADC_11db);
    analogSetPinAttenuation(PIN_BEMF_B, ADC_11db);
    calibrateBemfZero();

    ledcSetup(CH_SERVO, SERVO_FREQ_HZ, SERVO_RES_BIT);
    ledcAttachPin(PIN_SERVO, CH_SERVO);
    writeServoUs(cfg.steerCenterUs);

    ledcSetup(CH_PIEZO_A, cfg.piezoFreqHz, PIEZO_RES_BIT);
    ledcSetup(CH_PIEZO_B, cfg.piezoFreqHz, PIEZO_RES_BIT);
    ledcAttachPin(PIN_PIEZO_A, CH_PIEZO_A);
    ledcAttachPin(PIN_PIEZO_B, CH_PIEZO_B);
    applyPiezoOutputs(false);
    updateMist(false);

    EngineAudio::begin(PIN_AUDIO_PDM, cfg);
    dfp.begin(PIN_DF_RX, PIN_DF_TX, PIN_DF_BUSY, 22);
    lastSimTickMs = millis();

    // Acilista BOOT tusu basili tutulursa yedek Wi-Fi moduna girer
    if (digitalRead(PIN_BOOT) == LOW) {
        delay(250);
        if (digitalRead(PIN_BOOT) == LOW) {
            wifiFallbackMode = true;
        }
    }

    Serial.printf("\n=== RC Araba Faz 4 (Minibus + USB Studyo) | Merkez=%u us | Tavan=%%%d | Mod=%s ===\n",
                  cfg.steerCenterUs, cfg.speedCapPct, wifiFallbackMode ? "WIFI_YEDEK" : "BLUETOOTH_GAMEPAD");

    if (wifiFallbackMode) {
        setupWifiFallback();
    } else {
        const uint8_t* addr = BP32.localBdAddress();
        Serial.printf("ESP32 BT Adresi: %02X:%02X:%02X:%02X:%02X:%02X\n",
                      addr[0], addr[1], addr[2], addr[3], addr[4], addr[5]);
        BP32.setup(&onConnectedController, &onDisconnectedController);
        BP32.enableVirtualDevice(false);
        BP32.enableNewBluetoothConnections(true);
    }
}

void loop() {
    uint32_t now = millis();
    pollSerialCommands(now);
    dfp.tick(now);

    if (liveBridgeActive && (now - liveLastMs) > 450) {
        liveBridgeActive = false;
        padThrottle      = 0.0f;
        padClutch        = 0.0f;
        padBrake         = 0.0f;
        padManualMist    = false;
        padEmergStop     = false;
        setMotorSlowDecay(0);
    }

    if (wifiFallbackMode) {
        webServer.handleClient();
        if (currentMotorPct != 0 && (now - lastWifiCmdMs) > WIFI_DEADMAN_MS) {
            setMotorSlowDecay(0);
            updateMistLevel(0.0f, now);
        }
        engine.running    = true;
        engine.throttle   = static_cast<float>(abs(currentMotorPct)) / static_cast<float>(max(1, cfg.speedCapPct));
        engine.wheelSpeed = static_cast<float>(currentMotorPct) / 100.0f;
        engine.rpm        = cfg.idleRpm + engine.throttle * (cfg.redlineRpm - cfg.idleRpm) * 0.9f;
        updateMistLevel(autoMistEnabled ? (0.22f + 0.78f * engine.throttle) : 0.0f, now);
        EngineAudio::syncFrom(engine, cfg);
        vTaskDelay(1);
        return;
    }

    // Bluepad32 dongusu (canli USB koprusu aktif degilken direksiyonu yonetir)
    if (hidDumpEnabled && rawHidSeq != lastPrintedHidSeq && (now - lastHidDumpMs) >= 40) {
        uint16_t n = rawHidLen;
        uint8_t snap[64];
        memcpy(snap, rawHidBuf, n);
        lastPrintedHidSeq = rawHidSeq;
        if (n > 0 && memcmp(snap, lastHidPrinted, n) != 0) {
            memcpy(lastHidPrinted, snap, n);
            lastHidDumpMs = now;
            Serial.printf("[HID len=%u]", n);
            for (uint16_t i = 0; i < n; i++) Serial.printf(" %02X", snap[i]);
            Serial.println();
        }
    }
    if (BP32.update()) {
        if (!liveBridgeActive && activePad && activePad->isConnected() && activePad->hasData() && activePad->isGamepad()) {
            processGamepad(activePad);
        }
    } else if (!liveBridgeActive) {
        if (now < kickUntilMs) {
            float sx = activePad ? constrain(static_cast<float>(activePad->axisX()) / 512.0f, -1.0f, 1.0f) : 0.0f;
            steerWithDeadbandComp(sx);
        } else if (now >= kickUntilMs && prevSteerZone != 0 && (!activePad || abs(activePad->axisX()) <= 35)) {
            steerWithDeadbandComp(0.0f);
        }
    }

    // Her 20ms'de (50 Hz) 1.15ms Coast penceresiyle gercek motor Back-EMF hizini oku
    if ((now - lastBemfSampleMs) >= 20) {
        lastBemfSampleMs = now;
        bool useBoost = (cfg.bemfEnable && bemfHardwareOk && currentMotorPct != 0);
        sampleBemfWindow(currentMotorPct, lastBrakeCmd, useBoost);
        if (bemfDumpEnabled && (now - lastBemfDumpMs) >= 150) {
            lastBemfDumpMs = now;
            Serial.printf("[BEMF] G35=%.0fmV G39=%.0fmV Vbemf=%.0fmV Hedef=%.0fmV Open=%d%% PID=%d%%\n",
                          bemfRawA_mV, bemfRawB_mV, bemfFilt_mV, bemfTarget_mV, engine.outMotorPct, bemfLastPidPct);
        }
    }

    // Her 10ms'de motor/vites/debriyaj/ses fizigini adimla
    if ((now - lastSimTickMs) >= 10) {
        float dt = static_cast<float>(now - lastSimTickMs) / 1000.0f;
        lastSimTickMs = now;
        bool hasInput = liveBridgeActive || (activePad && activePad->isConnected()) ||
                        engine.running || engine.cranking ||
                        engine.inStallLurch(now) || engine.inShutdown(now) ||
                        ((engine.stallBrakeUntilMs != 0) && (static_cast<int32_t>(engine.stallBrakeUntilMs - now) > 0));
        if (hasInput) {
            engine.tick(dt, padThrottle, padClutch, padBrake, cfg, padEmergStop, now);
            int openCmd  = (liveBridgeActive && !liveAllowDrive) ? 0 : engine.outMotorPct;
            int brakeCmd = (liveBridgeActive && !liveAllowDrive) ? 0 : engine.outBrakePct;
            bool pidOn   = (cfg.bemfEnable && bemfHardwareOk && openCmd != 0 && !engine.inStallLurch(now));
            int motorCmd = pidOn ? applyBemfSpeedPid(openCmd, engine.wheelSpeed, dt) : openCmd;
            if (!pidOn) { bemfIntPct = 0.0f; bemfTarget_mV = 0.0f; bemfLastPidPct = openCmd; }
            setMotorSlowDecay(motorCmd, brakeCmd, pidOn);
            float wantMistLvl = padEmergStop ? 0.0f : (padManualMist ? 1.0f : (autoMistEnabled ? engine.wantMistLevel : 0.0f));
            mistTargetLevel = wantMistLvl;
            EngineAudio::syncFrom(engine, cfg);

            if ((now - lastTelemetryMs) >= 400 && (engine.throttle > 0.05f || motorCmd != 0 || engine.clutch > 0.1f || mistTargetLevel > 0.25f)) {
                lastTelemetryMs = now;
                Serial.printf("[SIM %s] Vites:%s RPM:%.0f Gaz:%.0f%% Deb:%.0f%% PWM:%d%% BEMF:%.0f/%.0fmV Duman:%.0f%%\n",
                              engine.manualMode ? "MAN" : "OTO", engine.gearName(),
                              engine.rpm, engine.throttle * 100.0f, engine.clutch * 100.0f, motorCmd,
                              bemfFilt_mV, bemfTarget_mV, mistTargetLevel * 100.0f);
            }
        } else {
            mistTargetLevel = 0.0f;
        }
    }

    // 25 Hz (40 ms) oransal burst duman penceresini 1 ms cozunurlukle guncelle
    updateMistLevel(mistTargetLevel, now);

    // Kumandadayken BOOT'a 3 saniye basili tut -> BT eslesme hafizasini sifirla
    bool bootDown = (digitalRead(PIN_BOOT) == LOW);
    if (bootDown && !prevBootDown) {
        bootDownMs = millis();
    } else if (bootDown && prevBootDown && (millis() - bootDownMs) > 3000) {
        Serial.println("[BT] Eslesme anahtarlari temizlendi!");
        BP32.forgetBluetoothKeys();
        bootDownMs = millis() + 60000UL;
    }
    prevBootDown = bootDown;

    vTaskDelay(1);
}
