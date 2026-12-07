#pragma once
#include <Arduino.h>
#include <math.h>
#include "tuning_config.h"

static inline float applyDeadzoneAndExpo(float raw, float dz, float expo, bool signedAxis) {
    dz = constrain(dz, 0.0f, 0.45f);
    if (signedAxis) {
        float a = fabsf(raw);
        if (a <= dz) return 0.0f;
        float n = constrain((a - dz) / (1.0f - dz), 0.0f, 1.0f);
        float s = (1.0f - expo) * n + expo * n * n * n;
        return (raw >= 0.0f) ? s : -s;
    }
    if (raw <= dz) return 0.0f;
    float n = constrain((raw - dz) / (1.0f - dz), 0.0f, 1.0f);
    return (1.0f - expo) * n + expo * n * n * n;
}

// Stüdyo UI ile 1-1 eslesik vites kutusu, kavrama penceresi, turbo ve istop modeli.
struct EngineSim {
    bool     manualMode        = true;
    bool     running           = false;
    bool     cranking          = false;
    uint32_t crankUntilMs      = 0;
    uint32_t stallUntilMs      = 0;
    uint32_t stallLurchUntilMs = 0;
    uint32_t stallBrakeUntilMs = 0;
    int8_t   stallLurchDir     = 0;
    uint32_t shutdownStartMs   = 0;
    uint32_t shutdownUntilMs   = 0;
    uint32_t gearShiftMs       = 0;
    uint32_t overrunPopMs      = 0;
    uint32_t blowOffUntilMs    = 0;
    uint32_t lowRpmSinceMs     = 0;

    bool inStallLurch(uint32_t nowMs) const {
        return (stallLurchUntilMs != 0) && (static_cast<int32_t>(stallLurchUntilMs - nowMs) > 0);
    }

    bool inShutdown(uint32_t nowMs) const {
        return (shutdownUntilMs != 0) && (static_cast<int32_t>(shutdownUntilMs - nowMs) > 0);
    }

    int8_t   gear          = 0;     // -1: R, 0: N, 1..5
    float    rpm           = 0.0f;
    float    boost         = 0.0f;  // 0..1 turbo basinci
    float    wheelSpeed    = 0.0f;
    float    throttle      = 0.0f;
    float    clutch        = 0.0f;
    float    clutchEngage  = 1.0f;
    float    brake         = 0.0f;
    bool     revLimiterCut = false;

    int      outMotorPct      = 0;
    int      outBrakePct      = 0;     // 0..100% DRV8833 fiziksel motor freni (yigilma) / ayak freni
    float    smoothMotorPct   = 0.0f;
    uint32_t breakawayUntilMs = 0;
    bool     wantAutoMist     = false;
    float    wantMistLevel = 0.0f; // 0.0..1.0 oransal burst duman yogunlugu

    static float gearMaxRatio(const TuningConfig& c, int8_t g) {
        switch (g) {
            case -1: return c.gearRatioR;
            case 1:  return c.gearRatio1;
            case 2:  return c.gearRatio2;
            case 3:  return c.gearRatio3;
            case 4:  return c.gearRatio4;
            case 5:  return c.gearRatio5;
            default: return 0.0f;
        }
    }

    const char* gearName() const {
        switch (gear) {
            case -1: return "R";
            case 0:  return "N";
            case 1:  return "1";
            case 2:  return "2";
            case 3:  return "3";
            case 4:  return "4";
            case 5:  return "5";
            default: return "?";
        }
    }

    void startCrank(uint32_t nowMs) {
        if (running || cranking) return;
        cranking          = true;
        crankUntilMs      = nowMs + 2150;
        shutdownStartMs   = 0;
        shutdownUntilMs   = 0;
        stallLurchUntilMs = 0;
        stallBrakeUntilMs = 0;
        stallLurchDir     = 0;
        lowRpmSinceMs     = 0;
        Serial.println("[MOTOR] Soguk dizel mars basildi...");
    }

    void killEngine(uint32_t nowMs, bool withShock) {
        bool wasRunning = running;
        running         = false;
        cranking        = false;
        revLimiterCut   = false;
        lowRpmSinceMs   = 0;
        boost           = 0.0f;
        if (withShock) {
            stallUntilMs    = nowMs + 380;
            shutdownStartMs = 0;
            shutdownUntilMs = 0;
            if (gear != 0) {
                stallLurchDir     = (gear < 0) ? -1 : 1;
                stallLurchUntilMs = nowMs + 150; // 150 ms kisa ileri/geri ziplama darbesi
                stallBrakeUntilMs = nowMs + 310; // ardindan 160 ms sert kompresyon durusu
            } else {
                stallLurchDir     = 0;
                stallLurchUntilMs = 0;
                stallBrakeUntilMs = 0;
            }
            Serial.println("[MOTOR] ISTOP etti (ziplama darbesi)! Start (+) ile tekrar calistir.");
        } else {
            stallLurchDir     = 0;
            stallLurchUntilMs = 0;
            stallBrakeUntilMs = 0;
            if (wasRunning) {
                rpm             = max(rpm, 680.0f);
                shutdownStartMs = nowMs;
                shutdownUntilMs = nowMs + 680; // 680 ms dizel kontak kapanis/durma sesi
            } else {
                rpm             = 0.0f;
                shutdownStartMs = 0;
                shutdownUntilMs = 0;
            }
            Serial.println("[MOTOR] Kontak kapatildi.");
        }
    }

    void toggleIgnition(uint32_t nowMs) {
        if (running || cranking) killEngine(nowMs, false);
        else startCrank(nowMs);
    }

    void shiftGear(int8_t delta, const TuningConfig& c, uint32_t nowMs) {
        if (!manualMode) return;
        int next = constrain(static_cast<int>(gear) + static_cast<int>(delta), -1, c.gearCount);
        if (next == gear) return;
        int8_t prev = gear;
        gear = static_cast<int8_t>(next);
        gearShiftMs = nowMs + 70;
        if (delta > 0 && prev >= 1 && boost > 0.35f) {
            blowOffUntilMs = nowMs + 220;
        }
        Serial.printf("[VITES] -> %s\n", gearName());
    }

    void toggleManualMode(const TuningConfig& c, uint32_t nowMs) {
        manualMode = !manualMode;
        if (!manualMode) {
            gear = 1;
            if (!running) {
                running = true;
                rpm = c.idleRpm;
            }
            Serial.println("[MOD] Otomatik / Kolay Surus Modu ACIK");
        } else {
            gear = 0;
            wheelSpeed = 0.0f;
            Serial.println("[MOD] Manuel Vites & Debriyaj Modu ACIK (Vites: N)");
        }
        gearShiftMs = nowMs + 60;
    }

    void tick(float dt, float rawThr, float rawClt, float rawBrk, const TuningConfig& c,
              bool emergStop, uint32_t nowMs) {
        dt = constrain(dt, 0.001f, 0.05f);
        throttle = applyDeadzoneAndExpo(rawThr, c.throttleDeadzone, c.throttleExpo, false);
        clutch   = applyDeadzoneAndExpo(rawClt, c.clutchDeadzone, 0.0f, false);
        brake    = emergStop ? 1.0f : applyDeadzoneAndExpo(rawBrk, c.brakeDeadzone, 0.15f, false);

        float span = max(0.10f, c.clutchBiteEnd - c.clutchBiteStart);
        clutchEngage = constrain(1.0f - (clutch - c.clutchBiteStart) / span, 0.0f, 1.0f);

        float capNorm = static_cast<float>(c.speedCapPct) / 100.0f;

        if (!manualMode) {
            running = true;
            cranking = false;
            float net = throttle - brake;
            float targetSpd = net * capNorm;
            // Agir minibus ataleti: hizlanma daha yavas ve tok, frenleme akici
            float rate = (fabsf(targetSpd) > fabsf(wheelSpeed)) ? 0.55f : 1.45f;
            wheelSpeed += constrain(targetSpd - wheelSpeed, -rate * dt, rate * dt);
            if (emergStop) wheelSpeed = 0.0f;

            float spdFrac = constrain(fabsf(wheelSpeed) / max(0.15f, capNorm), 0.0f, 1.0f);
            float targetRpm = c.idleRpm + spdFrac * (c.redlineRpm - c.idleRpm) * 0.78f + throttle * 950.0f;
            rpm += (targetRpm - rpm) * min(1.0f, dt * 8.5f);
            boost += (constrain(throttle * spdFrac * 1.2f, 0.0f, 1.0f) - boost) * min(1.0f, dt * 4.0f);
            int brkOut = emergStop ? 100 : static_cast<int>(brake * 85.0f);
            finalizeMotorOutput(c, false, brkOut, dt, nowMs);
            return;
        }

        if (cranking) {
            rpm = 240.0f;
            wheelSpeed *= max(0.0f, 1.0f - 3.5f * dt);
            if (nowMs >= crankUntilMs) {
                cranking = false;
                running  = true;
                rpm      = c.idleRpm + 750.0f;
                Serial.println("[MOTOR] Calisti");
            }
            finalizeMotorOutput(c, true, 0, dt, nowMs);
            return;
        }

        if (!running) {
            bool lurching = !emergStop && (brake < 0.30f) && inStallLurch(nowMs) && (stallLurchDir != 0);
            bool lurchBraking = !lurching && (stallBrakeUntilMs != 0) &&
                                (static_cast<int32_t>(stallBrakeUntilMs - nowMs) > 0);
            float rpmDecay = inShutdown(nowMs) ? 1400.0f : 2200.0f;
            rpm = max(0.0f, rpm - rpmDecay * dt);
            boost = max(0.0f, boost - 3.0f * dt);

            if (lurching) {
                int lurchMag = min(56, max(34, c.speedCapPct));
                outMotorPct = static_cast<int>(stallLurchDir) * lurchMag;
                smoothMotorPct = static_cast<float>(outMotorPct);
                outBrakePct = 0;
                wantMistLevel = 0.65f;
                wantAutoMist  = true;
                return;
            }
            if (lurchBraking) {
                wheelSpeed = 0.0f;
                finalizeMotorOutput(c, true, max(85, static_cast<int>(brake * 95.0f)), dt, nowMs);
                return;
            }

            wheelSpeed = moveTowardZero(wheelSpeed, (0.35f + 2.8f * brake) * dt);
            finalizeMotorOutput(c, true, static_cast<int>(brake * 95.0f), dt, nowMs);
            return;
        }

        if (rpm >= c.revCutRpm) revLimiterCut = true;
        else if (rpm <= c.revCutRpm - 260.0f) revLimiterCut = false;

        float effThr = revLimiterCut ? 0.0f : throttle;
        float engage = clutchEngage;
        float inertiaRate = 0.55f + c.flywheelInertia * 0.85f;

        // Turbo basinci ve gaz birakis blow-off
        float targetBoost = constrain((rpm / max(2000.0f, c.redlineRpm)) * 1.15f * effThr, 0.0f, 1.0f);
        float prevBoost = boost;
        boost += (targetBoost - boost) * min(1.0f, dt * ((targetBoost > boost) ? 3.2f : 5.5f));
        if (prevBoost > 0.40f && throttle < 0.08f && (prevBoost - boost) > 0.03f) {
            blowOffUntilMs = nowMs + 220;
        }

        float freeTarget = c.idleRpm + effThr * (c.redlineRpm - c.idleRpm + 180.0f);
        // BOSTA (N) veya DEBRIYAJ TAM BASILI (engage < 0.08): TAM SERBESTLIK (motor tekerden ayri, DRV8833 Coast!)
        if (gear == 0 || engage < 0.08f) {
            float prevRpm = rpm;
            float upRate = (c.redlineRpm * 1.65f) * inertiaRate;
            float dnRate = (c.redlineRpm * 0.62f) * inertiaRate;
            float step = (freeTarget > rpm) ? upRate : dnRate;
            rpm += constrain(freeTarget - rpm, -step * dt, step * dt);
            if ((prevRpm - rpm) > 12.0f && rpm > c.redlineRpm * 0.55f && throttle < 0.08f) {
                overrunPopMs = nowMs + 180;
            }
            // Serbest suzulme: cok dusuk yuvarlanma surtunmesi (fren basilirsa durur)
            wheelSpeed = moveTowardZero(wheelSpeed, (0.10f + 2.6f * brake) * dt);
            lowRpmSinceMs = 0;
            // Motor tekeri itmez -> forceStop=true ile Coast (0,0), fren basiliysa oransal DRV8833 freni
            finalizeMotorOutput(c, true, static_cast<int>(brake * 95.0f), dt, nowMs);
            return;
        }

        float dir     = (gear < 0) ? -1.0f : 1.0f;
        float gearMax = gearMaxRatio(c, gear) * capNorm;
        float spdInDir = dir * wheelSpeed;
        float wheelRpm = constrain((spdInDir / max(0.10f, gearMax)) * c.redlineRpm, -1200.0f, c.redlineRpm + 300.0f);
        float gearTorque = 1.0f / (0.65f + 0.45f * static_cast<float>(abs(gear)));

        // Vitese bagli motor freni / kompresyon yigilma katsayisi (1. vites en guclu, 4. vites en serbest)
        float gearEngineBrake = 0.25f;
        switch (abs(gear)) {
            case 1: gearEngineBrake = 1.35f; break; // 1. vites & R: guclu yigilma
            case 2: gearEngineBrake = 0.85f; break; // 2. vites: belirgin motor freni
            case 3: gearEngineBrake = 0.45f; break; // 3. vites: hafif-orta
            default: gearEngineBrake = 0.25f; break; // 4-5. vites: rahat suzulme
        }

        int physBrakePct = static_cast<int>(brake * 95.0f);
        bool coastingInGear = false;

        if (brake > 0.05f) {
            wheelSpeed = moveTowardZero(wheelSpeed, (0.45f + 2.6f * brake) * dt);
        } else if (throttle > 0.03f) {
            float driveTarget = dir * gearMax * (0.08f + 0.92f * throttle);
            float accel = (0.38f * gearTorque * engage) * dt;
            if (revLimiterCut) {
                // Kesicide yakit kesilirken motor freni/stop yapma; teker hizini vites tavaninda koru
                if (dir > 0.0f && wheelSpeed < driveTarget) {
                    wheelSpeed = min(driveTarget, wheelSpeed + accel * 0.25f);
                } else if (dir < 0.0f && wheelSpeed > driveTarget) {
                    wheelSpeed = max(driveTarget, wheelSpeed - accel * 0.25f);
                }
            } else if (dir > 0.0f && wheelSpeed < driveTarget) {
                wheelSpeed = min(driveTarget, wheelSpeed + accel);
            } else if (dir < 0.0f && wheelSpeed > driveTarget) {
                wheelSpeed = max(driveTarget, wheelSpeed - accel);
            } else {
                // Vites hizinin ustunde (ornegin 3 -> 2 / 2 -> 1 dusurunce) debriyaj birakildi -> KOMPRESYON YIGILMASI!
                float overSpd = max(0.0f, spdInDir - fabsf(driveTarget));
                float drag = (0.20f + gearEngineBrake * (0.55f + 1.8f * overSpd) * engage) * dt;
                wheelSpeed = moveTowardZero(wheelSpeed, drag);
                coastingInGear = (overSpd > 0.03f);
                int engBrk = static_cast<int>(constrain(gearEngineBrake * engage * (35.0f + 120.0f * overSpd), 0.0f, 80.0f));
                physBrakePct = max(physBrakePct, engBrk);
            }
        } else {
            // Gaz kesik + vites takili + debriyaj birakili -> VITES & DEBRIYAJA GORE YIGILMA (motor freni)!
            coastingInGear = true;
            float overSpd = max(0.0f, spdInDir - gearMax);
            float drag = (0.12f + gearEngineBrake * (0.52f + 1.5f * overSpd) * engage) * dt;
            wheelSpeed = moveTowardZero(wheelSpeed, drag);
            // Fiziksel DRV8833 elektromanyetik motor freni (debriyaja basinca engage=0 -> aninda serbest kalir!)
            int engBrk = static_cast<int>(constrain(gearEngineBrake * engage * (45.0f + 90.0f * overSpd), 0.0f, 75.0f));
            physBrakePct = max(physBrakePct, engBrk);
        }

        float slipBonus = (1.0f - engage) * (c.redlineRpm * 0.42f) + effThr * (520.0f * gearTorque);
        float coupledTarget = max(wheelRpm, wheelRpm + slipBonus * effThr);
        if (abs(gear) <= 1 && effThr > 0.08f) {
            coupledTarget = max(coupledTarget, c.idleRpm + 240.0f + effThr * 950.0f);
        }
        if (revLimiterCut) {
            // Vites tavaninda da kesici ritmik sekilde sekip acilsin (rat-tat-tat)
            coupledTarget = min(coupledTarget, c.revCutRpm - 320.0f);
        }
        if (spdInDir < 0.02f && effThr < 0.12f && engage > 0.65f) {
            coupledTarget = c.stallRpm * 0.65f;
        }
        if (abs(gear) >= 2 && spdInDir < (0.12f * gearMax) && engage > 0.70f && effThr < 0.32f) {
            coupledTarget = min(coupledTarget, c.stallRpm * 0.75f + effThr * 350.0f);
        }

        float downMult = (brake > 0.10f && engage > 0.65f) ? 2.5f : 0.85f;
        float rpmRate  = ((coupledTarget > rpm) ? (c.redlineRpm * 1.25f) : (c.redlineRpm * downMult)) * inertiaRate;
        rpm += constrain(coupledTarget - rpm, -rpmRate * dt, rpmRate * dt);
        rpm = constrain(rpm, 180.0f, c.redlineRpm + 150.0f);

        if (engage > 0.65f && rpm < c.stallRpm) {
            if (lowRpmSinceMs == 0) lowRpmSinceMs = nowMs;
            else if (nowMs - lowRpmSinceMs >= c.stallDelayMs) {
                killEngine(nowMs, true);
                wheelSpeed = 0.0f;
                if (!emergStop && brake < 0.30f && stallLurchDir != 0) {
                    int lurchMag = min(56, max(34, c.speedCapPct));
                    outMotorPct = static_cast<int>(stallLurchDir) * lurchMag;
                    smoothMotorPct = static_cast<float>(outMotorPct);
                    outBrakePct = 0;
                    wantMistLevel = 0.65f;
                    wantAutoMist  = true;
                    return;
                }
            }
        } else {
            lowRpmSinceMs = 0;
        }

        // Gaz kesikken veya kompresyon yigilmasinda motor itme PWM'i 0, yerine fiziksel motor freni (physBrakePct) uygulanir!
        finalizeMotorOutput(c, coastingInGear || (brake > 0.05f), physBrakePct, dt, nowMs);
    }

  private:
    static float moveTowardZero(float val, float delta) {
        if (val > delta) return val - delta;
        if (val < -delta) return val + delta;
        return 0.0f;
    }

    void finalizeMotorOutput(const TuningConfig& c, bool forceCoastOrBrake, int brakePct, float dt, uint32_t nowMs) {
        outBrakePct = constrain(brakePct, 0, 100);
        if (forceCoastOrBrake || fabsf(wheelSpeed) < 0.025f) {
            smoothMotorPct   = 0.0f;
            outMotorPct      = 0;
            breakawayUntilMs = 0;
        } else {
            outBrakePct = 0;
            if (outMotorPct == 0) {
                // Yumusak statik surtunme kirici: sadece 45ms kisa dokunus (ziplama yapmaz)
                breakawayUntilMs = nowMs + 45;
            }
            float capNorm = static_cast<float>(c.speedCapPct) / 100.0f;
            float frac = constrain((fabsf(wheelSpeed) - 0.025f) / max(0.10f, capNorm - 0.025f), 0.0f, 1.0f);
            // Agir kalkis egrisi: %26 taban -> karesel/yumusak yukselis -> tavan
            float curve = 0.65f * frac + 0.35f * frac * frac;
            int minPwm = min(26, c.speedCapPct);
            float targetMag = static_cast<float>(minPwm) + curve * static_cast<float>(max(0, c.speedCapPct - minPwm));
            if (nowMs < breakawayUntilMs) {
                targetMag = min(static_cast<float>(c.speedCapPct), max(targetMag, 36.0f));
            }
            float targetSigned = (wheelSpeed > 0.0f) ? targetMag : -targetMag;
            // Slew-rate limitleyici: gaza abansan bile motor PWM'i agir arac gibi yumusak tirmanir (45 %/sn)
            float maxStep = (fabsf(targetSigned) > fabsf(smoothMotorPct)) ? (45.0f * dt) : (180.0f * dt);
            smoothMotorPct += constrain(targetSigned - smoothMotorPct, -maxStep, maxStep);
            outMotorPct = static_cast<int>(lroundf(smoothMotorPct));
        }

        if (!running && !cranking) {
            wantMistLevel = 0.0f;
            wantAutoMist  = false;
        } else if (cranking) {
            // Soguk mars esnasinda hafif ilk atesleme buhari
            wantMistLevel = 0.35f;
            wantAutoMist  = true;
        } else {
            float rpmFrac   = constrain((rpm - c.idleRpm) / max(500.0f, c.redlineRpm - c.idleRpm), 0.0f, 1.0f);
            float loadDrive = max(throttle, rpmFrac * 0.72f);
            // Rolantide ince %22 buhar, gaza ve devire gore %100'e oransal tirmanis
            float lvl = 0.22f + 0.78f * loadDrive;
            if (revLimiterCut || (nowMs < gearShiftMs) || (nowMs < overrunPopMs)) {
                lvl = max(lvl, 0.95f);
            }
            wantMistLevel = constrain(lvl, 0.0f, 1.0f);
            wantAutoMist  = (wantMistLevel > 0.05f);
        }
    }
};
