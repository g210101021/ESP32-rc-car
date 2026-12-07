#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include <string.h>

static constexpr uint32_t TUNE_CFG_MAGIC = 0x52433407UL; // RC4 v7 (Back-EMF Kapali Dongu 1. Vites Tork PID + Ses CPU Optimizasyonu)

// Dijital tus kodlamasi (uint8_t):
//   0x00       = Atanmamis
//   0x10..0x1F = BTN bit 0..15
//   0x20..0x27 = MISC bit 0..7
//   0x30..0x33 = DPAD bit 0..3 (0=UP, 1=DOWN, 2=RIGHT, 3=LEFT)
// Analog eksen kodlamasi (uint8_t):
//   0=Yok, 1=axisX, 2=axisY, 3=axisRX, 4=axisRY, 5=throttle, 6=brake

struct TuningConfig {
    uint32_t magic               = TUNE_CFG_MAGIC;
    uint16_t steerCenterUs       = 1600;
    uint16_t steerRightUs        = 1320;
    uint16_t steerLeftUs         = 1830;
    uint16_t steerDeadbandKickUs = 14;
    float    steerDeadzone       = 0.08f;
    float    steerExpo           = 0.35f;
    float    throttleDeadzone    = 0.05f;
    float    throttleExpo        = 0.20f;
    float    clutchDeadzone      = 0.05f;
    float    clutchBiteStart     = 0.22f;
    float    clutchBiteEnd       = 0.78f;
    float    brakeDeadzone       = 0.08f;

    int      speedCapPct         = 75;
    int      gearCount           = 4;
    float    gearRatioR          = 0.32f;
    float    gearRatio1          = 0.30f;
    float    gearRatio2          = 0.54f;
    float    gearRatio3          = 0.78f;
    float    gearRatio4          = 1.00f;
    float    gearRatio5          = 1.15f;

    float    idleRpm             = 720.0f;
    float    redlineRpm          = 4400.0f;
    float    revCutRpm           = 4300.0f;
    float    flywheelInertia     = 0.42f;
    float    stallRpm            = 460.0f;
    uint32_t stallDelayMs        = 220;

    float    dieselClatter       = 0.78f;
    float    bassWeight          = 0.85f;
    float    exhaustRasp         = 0.45f;
    float    turboLevel          = 0.00f;
    float    gearWhine           = 0.18f;
    bool     reverseBeep         = false;
    float    reverseBeepLevel    = 0.35f;
    float    hpfCutoffHz         = 65.0f;
    float    lpfCutoffHz         = 4200.0f;
    float    masterGain          = 0.85f;

    int      mistThresholdPct    = 20;
    uint32_t piezoFreqHz         = 110000;

    // Back-EMF Kapali Dongu Hiz/Tork PID (G35=OUT1, G39=OUT2, 33k/33k/15k ofsetli bolucu)
    bool     bemfEnable          = true;
    float    bemfFullMv          = 4800.0f; // %100 hedef teker hizinda motor ucu Back-EMF (mV)
    float    bemfKp              = 0.022f;  // Oransal tork kazanci (% PWM / mV)
    float    bemfKi              = 0.055f;  // Integral tork kazanci (% PWM / (mV*sn))

    // Canli ogretilebilir Gamepad Haritasi (Tam Ham HID Cozucu: RT=throttle, LT=brake, L1/R1/L3/R3 + Sag Cubuk aktif!)
    uint8_t  mapSteerAxis        = 1;    // axisX (Sol Cubuk X)
    uint8_t  mapThrAxis          = 5;    // throttle (RT 0..1023)
    uint8_t  mapCltAxis          = 6;    // brake (LT 0..1023)
    uint8_t  mapBtnGearUp        = 0x15; // R1 (BTN bit 5 = 0x0020)
    uint8_t  mapBtnGearDn        = 0x14; // L1 (BTN bit 4 = 0x0010)
    uint8_t  mapBtnIgn           = 0x22; // Start (+) (MISC bit 2 = 0x04)
    uint8_t  mapBtnMode          = 0x21; // Select (-) (MISC bit 1 = 0x02)
    uint8_t  mapBtnBrake         = 0x11; // B (BTN bit 1 = 0x0002)
    uint8_t  mapBtnMist          = 0x10; // A (BTN bit 0 = 0x0001)
    uint8_t  mapBtnSarimsak      = 0x12; // X (BTN bit 2 = 0x0004)
    uint8_t  mapBtnHorn          = 0x13; // Y (BTN bit 3 = 0x0008)
    uint8_t  mapBtnRadio         = 0x19; // R3 (BTN bit 9 = 0x0200)
    uint8_t  mapBtnNextTrack     = 0x32; // DPAD SAG
    uint8_t  mapBtnExtra1        = 0x18; // L3 (BTN bit 8 = 0x0100 -> Havali Korna)
    uint8_t  mapBtnExtra2        = 0x30; // DPAD YUKARI (Oto-Duman Ac/Kapa)
    uint8_t  mapBtnExtra3        = 0x31; // DPAD ASAGI (DFPlayer Ses +2)
    uint8_t  mapBtnExtra4        = 0x33; // DPAD SOL (DFPlayer Ses -2)
};

static inline void loadTuningConfig(TuningConfig& cfg) {
    Preferences p;
    p.begin("rc_tune", true);
    size_t len = p.getBytesLength("cfg");
    if (len == sizeof(TuningConfig)) {
        TuningConfig tmp;
        p.getBytes("cfg", &tmp, sizeof(tmp));
        if (tmp.magic == TUNE_CFG_MAGIC) {
            cfg = tmp;
            p.end();
            return;
        }
    }
    p.end();

    // Ilk yuklemede onceki rc_car trimlerini koru
    p.begin("rc_car", true);
    cfg.steerCenterUs = constrain(p.getUShort("center_us", 1600), 1500, 1700);
    cfg.speedCapPct   = constrain(p.getInt("cap_pct", 75), 45, 85);
    cfg.piezoFreqHz   = constrain(p.getUInt("piezo_hz", 110000), 100000U, 120000U);
    p.end();
}

static inline void saveTuningConfig(const TuningConfig& cfg) {
    Preferences p;
    p.begin("rc_tune", false);
    p.putBytes("cfg", &cfg, sizeof(cfg));
    p.end();

    p.begin("rc_car", false);
    p.putUShort("center_us", cfg.steerCenterUs);
    p.putInt("cap_pct", cfg.speedCapPct);
    p.putUInt("piezo_hz", cfg.piezoFreqHz);
    p.end();
}

static inline bool applyConfigKey(TuningConfig& c, const char* k, float v) {
    if (!strcmp(k, "steerCenterUs"))       c.steerCenterUs = constrain((int)lroundf(v), 1500, 1700);
    else if (!strcmp(k, "steerRightUs"))   c.steerRightUs  = constrain((int)lroundf(v), 1250, 1450);
    else if (!strcmp(k, "steerLeftUs"))    c.steerLeftUs   = constrain((int)lroundf(v), 1700, 1900);
    else if (!strcmp(k, "steerDeadbandKickUs")) c.steerDeadbandKickUs = constrain((int)lroundf(v), 0, 30);
    else if (!strcmp(k, "steerDeadzone"))  c.steerDeadzone = constrain(v, 0.0f, 0.40f);
    else if (!strcmp(k, "steerExpo"))      c.steerExpo     = constrain(v, 0.0f, 0.90f);
    else if (!strcmp(k, "throttleDeadzone")) c.throttleDeadzone = constrain(v, 0.0f, 0.40f);
    else if (!strcmp(k, "throttleExpo"))   c.throttleExpo  = constrain(v, 0.0f, 0.90f);
    else if (!strcmp(k, "clutchDeadzone")) c.clutchDeadzone = constrain(v, 0.0f, 0.40f);
    else if (!strcmp(k, "clutchBiteStart")) c.clutchBiteStart = constrain(v, 0.05f, 0.60f);
    else if (!strcmp(k, "clutchBiteEnd"))  c.clutchBiteEnd = constrain(v, max(0.20f, c.clutchBiteStart + 0.08f), 0.98f);
    else if (!strcmp(k, "brakeDeadzone"))  c.brakeDeadzone = constrain(v, 0.0f, 0.40f);
    else if (!strcmp(k, "speedCapPct"))    c.speedCapPct   = constrain((int)lroundf(v), 35, 85);
    else if (!strcmp(k, "gearCount"))      c.gearCount     = constrain((int)lroundf(v), 4, 5);
    else if (!strcmp(k, "gearRatioR") || !strcmp(k, "gear:-1")) c.gearRatioR = constrain(v, 0.20f, 0.75f);
    else if (!strcmp(k, "gearRatio1") || !strcmp(k, "gear:1"))  c.gearRatio1 = constrain(v, 0.20f, 0.70f);
    else if (!strcmp(k, "gearRatio2") || !strcmp(k, "gear:2"))  c.gearRatio2 = constrain(v, 0.35f, 0.85f);
    else if (!strcmp(k, "gearRatio3") || !strcmp(k, "gear:3"))  c.gearRatio3 = constrain(v, 0.50f, 0.98f);
    else if (!strcmp(k, "gearRatio4") || !strcmp(k, "gear:4"))  c.gearRatio4 = constrain(v, 0.65f, 1.10f);
    else if (!strcmp(k, "gearRatio5") || !strcmp(k, "gear:5"))  c.gearRatio5 = constrain(v, 0.80f, 1.30f);
    else if (!strcmp(k, "idleRpm"))        c.idleRpm       = constrain(v, 450.0f, 1400.0f);
    else if (!strcmp(k, "redlineRpm"))     c.redlineRpm    = constrain(v, 2800.0f, 8200.0f);
    else if (!strcmp(k, "revCutRpm"))      c.revCutRpm     = constrain(v, 2500.0f, 8000.0f);
    else if (!strcmp(k, "flywheelInertia")) c.flywheelInertia = constrain(v, 0.10f, 1.50f);
    else if (!strcmp(k, "stallRpm"))       c.stallRpm      = constrain(v, 250.0f, 800.0f);
    else if (!strcmp(k, "stallDelayMs"))   c.stallDelayMs  = constrain((int)lroundf(v), 60, 800);
    else if (!strcmp(k, "dieselClatter"))  c.dieselClatter = constrain(v, 0.0f, 1.2f);
    else if (!strcmp(k, "bassWeight"))     c.bassWeight    = constrain(v, 0.0f, 1.2f);
    else if (!strcmp(k, "exhaustRasp"))    c.exhaustRasp   = constrain(v, 0.0f, 1.2f);
    else if (!strcmp(k, "turboLevel"))     c.turboLevel    = constrain(v, 0.0f, 1.2f);
    else if (!strcmp(k, "gearWhine"))      c.gearWhine     = constrain(v, 0.0f, 1.2f);
    else if (!strcmp(k, "reverseBeep"))    c.reverseBeep   = (v >= 0.5f);
    else if (!strcmp(k, "reverseBeepLevel")) c.reverseBeepLevel = constrain(v, 0.0f, 1.2f);
    else if (!strcmp(k, "hpfCutoffHz"))    c.hpfCutoffHz   = constrain(v, 25.0f, 250.0f);
    else if (!strcmp(k, "lpfCutoffHz"))    c.lpfCutoffHz   = constrain(v, 500.0f, 6000.0f);
    else if (!strcmp(k, "masterGain"))     c.masterGain    = constrain(v, 0.02f, 0.90f);
    else if (!strcmp(k, "mistThresholdPct")) c.mistThresholdPct = constrain((int)lroundf(v), 10, 60);
    else if (!strcmp(k, "bemfEnable"))      c.bemfEnable      = (v >= 0.5f);
    else if (!strcmp(k, "bemfFullMv"))      c.bemfFullMv      = constrain(v, 1000.0f, 8000.0f);
    else if (!strcmp(k, "bemfKp"))          c.bemfKp          = constrain(v, 0.0f, 0.15f);
    else if (!strcmp(k, "bemfKi"))          c.bemfKi          = constrain(v, 0.0f, 0.30f);
    else if (!strcmp(k, "mapSteerAxis"))    c.mapSteerAxis    = (uint8_t)constrain((int)lroundf(v), 0, 6);
    else if (!strcmp(k, "mapThrAxis"))      c.mapThrAxis      = (uint8_t)constrain((int)lroundf(v), 0, 6);
    else if (!strcmp(k, "mapCltAxis"))      c.mapCltAxis      = (uint8_t)constrain((int)lroundf(v), 0, 6);
    else if (!strcmp(k, "mapBtnGearUp"))    c.mapBtnGearUp    = (uint8_t)constrain((int)lroundf(v), 0, 255);
    else if (!strcmp(k, "mapBtnGearDn"))    c.mapBtnGearDn    = (uint8_t)constrain((int)lroundf(v), 0, 255);
    else if (!strcmp(k, "mapBtnIgn"))       c.mapBtnIgn       = (uint8_t)constrain((int)lroundf(v), 0, 255);
    else if (!strcmp(k, "mapBtnMode"))      c.mapBtnMode      = (uint8_t)constrain((int)lroundf(v), 0, 255);
    else if (!strcmp(k, "mapBtnBrake"))     c.mapBtnBrake     = (uint8_t)constrain((int)lroundf(v), 0, 255);
    else if (!strcmp(k, "mapBtnMist"))      c.mapBtnMist      = (uint8_t)constrain((int)lroundf(v), 0, 255);
    else if (!strcmp(k, "mapBtnSarimsak"))  c.mapBtnSarimsak  = (uint8_t)constrain((int)lroundf(v), 0, 255);
    else if (!strcmp(k, "mapBtnHorn"))      c.mapBtnHorn      = (uint8_t)constrain((int)lroundf(v), 0, 255);
    else if (!strcmp(k, "mapBtnRadio"))     c.mapBtnRadio     = (uint8_t)constrain((int)lroundf(v), 0, 255);
    else if (!strcmp(k, "mapBtnNextTrack")) c.mapBtnNextTrack = (uint8_t)constrain((int)lroundf(v), 0, 255);
    else if (!strcmp(k, "mapBtnExtra1"))    c.mapBtnExtra1    = (uint8_t)constrain((int)lroundf(v), 0, 255);
    else if (!strcmp(k, "mapBtnExtra2"))    c.mapBtnExtra2    = (uint8_t)constrain((int)lroundf(v), 0, 255);
    else if (!strcmp(k, "mapBtnExtra3"))    c.mapBtnExtra3    = (uint8_t)constrain((int)lroundf(v), 0, 255);
    else if (!strcmp(k, "mapBtnExtra4"))    c.mapBtnExtra4    = (uint8_t)constrain((int)lroundf(v), 0, 255);
    else return false;
    return true;
}
