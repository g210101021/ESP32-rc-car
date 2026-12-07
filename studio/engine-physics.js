// Ortak arac fizigi: Hassasiyet egrileri, olu bolge, debriyaj kavrama penceresi, turbo ve istop modeli.
export const PRESETS = {
  minibus: {
    name: "Commercial Minibus (Turbo Diesel)",
    idleRpm: 720,
    redlineRpm: 4400,
    revCutRpm: 4300,
    flywheelInertia: 0.42,
    dieselClatter: 0.78,
    bassWeight: 0.85,
    exhaustRasp: 0.45,
    turboLevel: 0.58,
    gearWhine: 0.25,
    reverseBeep: false,
    reverseBeepLevel: 0.35,
    hpfCutoffHz: 75,
    lpfCutoffHz: 2100,
    masterGain: 0.80,
    gearCount: 4,
    gearRatios: { "-1": 0.44, "1": 0.42, "2": 0.62, "3": 0.82, "4": 1.00, "5": 1.15 },
    stallRpm: 460,
    stallDelayMs: 220,
  },
  kamyonet: {
    name: "Heavy Utility Truck (Deep Diesel)",
    idleRpm: 620,
    redlineRpm: 3600,
    revCutRpm: 3500,
    flywheelInertia: 0.28,
    dieselClatter: 0.90,
    bassWeight: 0.95,
    exhaustRasp: 0.38,
    turboLevel: 0.72,
    gearWhine: 0.35,
    reverseBeep: true,
    reverseBeepLevel: 0.48,
    hpfCutoffHz: 65,
    lpfCutoffHz: 1750,
    masterGain: 0.48,
    gearCount: 4,
    gearRatios: { "-1": 0.40, "1": 0.38, "2": 0.58, "3": 0.80, "4": 1.00, "5": 1.12 },
    stallRpm: 430,
    stallDelayMs: 260,
  },
  spor4: {
    name: "Sport Inline-4 (Gasoline)",
    idleRpm: 880,
    redlineRpm: 7200,
    revCutRpm: 6980,
    flywheelInertia: 0.85,
    dieselClatter: 0.05,
    bassWeight: 0.48,
    exhaustRasp: 0.78,
    turboLevel: 0.30,
    gearWhine: 0.22,
    reverseBeep: false,
    reverseBeepLevel: 0.0,
    hpfCutoffHz: 85,
    lpfCutoffHz: 3400,
    masterGain: 0.42,
    gearCount: 4,
    gearRatios: { "-1": 0.48, "1": 0.45, "2": 0.66, "3": 0.84, "4": 1.00, "5": 1.16 },
    stallRpm: 500,
    stallDelayMs: 180,
  },
  ralli: {
    name: "Rally / 2-Step Limiter",
    idleRpm: 1050,
    redlineRpm: 7800,
    revCutRpm: 7450,
    flywheelInertia: 1.00,
    dieselClatter: 0.08,
    bassWeight: 0.55,
    exhaustRasp: 0.95,
    turboLevel: 0.82,
    gearWhine: 0.52,
    reverseBeep: false,
    reverseBeepLevel: 0.0,
    hpfCutoffHz: 90,
    lpfCutoffHz: 4200,
    masterGain: 0.42,
    gearCount: 4,
    gearRatios: { "-1": 0.50, "1": 0.48, "2": 0.68, "3": 0.86, "4": 1.00, "5": 1.18 },
    stallRpm: 550,
    stallDelayMs: 150,
  },
};

export const DEFAULT_CONFIG = {
  ...JSON.parse(JSON.stringify(PRESETS.minibus)),
  speedCapPct: 75,
  steerCenterUs: 1600,
  steerRightUs: 1320,
  steerLeftUs: 1830,
  steerDeadbandKickUs: 14,
  steerDeadzone: 0.08,
  steerExpo: 0.35,
  throttleDeadzone: 0.05,
  throttleExpo: 0.20,
  clutchDeadzone: 0.05,
  clutchBiteStart: 0.22, // 0..1 birakma ekseninde kavramaya baslama
  clutchBiteEnd: 0.78,   // tam ayirma noktasi
  brakeDeadzone: 0.08,
  mistThresholdPct: 20,
};

export function clamp(v, lo, hi) {
  return Math.max(lo, Math.min(hi, v));
}

export function applyDeadzoneAndExpo(raw /* 0..1 or -1..1 */, deadzone, expo, signed = false) {
  const dz = clamp(deadzone, 0, 0.45);
  if (signed) {
    const abs = Math.abs(raw);
    if (abs <= dz) return 0;
    const norm = clamp((abs - dz) / (1 - dz), 0, 1);
    const shaped = (1 - expo) * norm + expo * norm * norm * norm;
    return Math.sign(raw) * shaped;
  }
  if (raw <= dz) return 0;
  const norm = clamp((raw - dz) / (1 - dz), 0, 1);
  return (1 - expo) * norm + expo * norm * norm * norm;
}

export class RcEngineSimulator {
  constructor(cfg = DEFAULT_CONFIG) {
    this.cfg = JSON.parse(JSON.stringify(cfg));
    this.manualMode = true;
    this.running = false;
    this.cranking = false;
    this.crankUntil = 0;
    this.stallUntil = 0;
    this.stallLurchUntil = 0;
    this.stallLurchDir = 0;
    this.shutdownStart = 0;
    this.shutdownUntil = 0;
    this.gearShiftUntil = 0;
    this.overrunUntil = 0;
    this.blowOffUntil = 0;
    this.lowRpmSince = 0;

    this.gear = 0; // -1=R, 0=N, 1..5
    this.rpm = 0;
    this.boost = 0; // 0..1 turbo basinci
    this.wheelSpeed = 0; // -0.5..+0.75
    this.throttle = 0;
    this.clutch = 0;
    this.clutchEngage = 1;
    this.brake = 0;
    this.steerOut = 0;
    this.steerUs = 1600;
    this.revLimiterCut = false;
    this.outMotorPct = 0;
    this.mistActive = false;
    this.autoMistEnabled = true;
    this.manualMist = false;
    this.lastEvent = "Ready — Press Enter or W to start";
  }

  gearLabel() {
    if (this.gear === -1) return "R";
    if (this.gear === 0) return "N";
    return String(this.gear);
  }

  applyPreset(presetKey) {
    const p = PRESETS[presetKey];
    if (!p) return;
    Object.assign(this.cfg, JSON.parse(JSON.stringify(p)));
    this.gear = clamp(this.gear, -1, this.cfg.gearCount);
    if (this.running) {
      this.rpm = clamp(this.rpm, this.cfg.idleRpm, this.cfg.redlineRpm);
    }
    this.lastEvent = `Preset loaded: ${p.name}`;
  }

  startCrank(nowMs, crankMs = 2150) {
    if (this.running || this.cranking) return;
    this.cranking = true;
    this.crankUntil = nowMs + crankMs;
    this.shutdownStart = 0;
    this.shutdownUntil = 0;
    this.stallLurchUntil = 0;
    this.stallLurchDir = 0;
    this.lowRpmSince = 0;
    this.lastEvent = "Cranking diesel starter...";
  }

  killEngine(nowMs, stalled = false) {
    const wasRunning = this.running;
    this.running = false;
    this.cranking = false;
    this.revLimiterCut = false;
    this.lowRpmSince = 0;
    this.boost = 0;
    if (stalled) {
      this.stallUntil = nowMs + 380;
      this.shutdownStart = 0;
      this.shutdownUntil = 0;
      if (this.gear !== 0) {
        this.stallLurchDir = this.gear < 0 ? -1 : 1;
        this.stallLurchUntil = nowMs + 150;
      } else {
        this.stallLurchDir = 0;
        this.stallLurchUntil = 0;
      }
      this.lastEvent = "STALLED (Lurch)! Press Enter / Start to restart";
    } else {
      this.stallLurchDir = 0;
      this.stallLurchUntil = 0;
      if (wasRunning) {
        this.rpm = Math.max(this.rpm, 680);
        this.shutdownStart = nowMs;
        this.shutdownUntil = nowMs + 680;
      } else {
        this.rpm = 0;
        this.shutdownStart = 0;
        this.shutdownUntil = 0;
      }
      this.lastEvent = "Ignition OFF";
    }
  }

  toggleIgnition(nowMs, crankMs = 2150) {
    if (this.running || this.cranking) this.killEngine(nowMs, false);
    else this.startCrank(nowMs, crankMs);
  }

  toggleManualMode(nowMs) {
    this.manualMode = !this.manualMode;
    if (!this.manualMode) {
      this.gear = 1;
      if (!this.running) {
        this.running = true;
        this.rpm = this.cfg.idleRpm;
      }
      this.lastEvent = "Automatic Mode (Easy Drive)";
    } else {
      this.gear = 0;
      this.wheelSpeed = 0;
      this.lastEvent = "Manual Gearbox & Clutch Mode";
    }
    this.gearShiftUntil = nowMs + 60;
  }

  shiftGear(delta, nowMs) {
    if (!this.manualMode) return;
    const maxG = this.cfg.gearCount || 4;
    const next = clamp(this.gear + delta, -1, maxG);
    if (next === this.gear) return;
    const prev = this.gear;
    this.gear = next;
    this.gearShiftUntil = nowMs + 70;
    if (delta > 0 && prev >= 1 && this.boost > 0.35) {
      this.blowOffUntil = nowMs + 220;
    }
    this.lastEvent = `Gear: ${this.gearLabel()}`;
  }

  tick(dt, inputs, nowMs) {
    dt = clamp(dt, 0.001, 0.05);
    const c = this.cfg;

    // 1. Direksiyon olu bolge + hassasiyet egrisi
    const steerShaped = applyDeadzoneAndExpo(inputs.steerRaw || 0, c.steerDeadzone, c.steerExpo, true);
    this.steerOut = steerShaped;
    if (steerShaped < 0) {
      this.steerUs = Math.round(c.steerCenterUs + (-steerShaped) * (c.steerLeftUs - c.steerCenterUs));
    } else {
      this.steerUs = Math.round(c.steerCenterUs - steerShaped * (c.steerCenterUs - c.steerRightUs));
    }

    // 2. Pedallar olu bolge + hassasiyet
    this.throttle = applyDeadzoneAndExpo(inputs.throttleRaw || 0, c.throttleDeadzone, c.throttleExpo, false);
    this.clutch = applyDeadzoneAndExpo(inputs.clutchRaw || 0, c.clutchDeadzone, 0, false);
    this.brake = inputs.emergStop ? 1 : applyDeadzoneAndExpo(inputs.brakeRaw || 0, c.brakeDeadzone, 0.15, false);
    this.manualMist = Boolean(inputs.manualMist);

    // Debriyaj kavrama penceresi (BiteStart..BiteEnd arasi dogrusal kavrar)
    const span = Math.max(0.1, c.clutchBiteEnd - c.clutchBiteStart);
    this.clutchEngage = clamp(1 - (this.clutch - c.clutchBiteStart) / span, 0, 1);

    const capNorm = c.speedCapPct / 100;

    if (!this.manualMode) {
      this.running = true;
      this.cranking = false;
      const net = this.throttle - this.brake;
      const targetSpd = net * capNorm;
      const rate = Math.abs(targetSpd) > Math.abs(this.wheelSpeed) ? 1.8 : 2.8;
      this.wheelSpeed += clamp(targetSpd - this.wheelSpeed, -rate * dt, rate * dt);
      if (inputs.emergStop) this.wheelSpeed = 0;

      const spdFrac = clamp(Math.abs(this.wheelSpeed) / Math.max(0.15, capNorm), 0, 1);
      const targetRpm = c.idleRpm + spdFrac * (c.redlineRpm - c.idleRpm) * 0.85 + this.throttle * 750;
      this.rpm += (targetRpm - this.rpm) * Math.min(1, dt * 8);
      this.boost += (clamp(this.throttle * spdFrac * 1.2, 0, 1) - this.boost) * Math.min(1, dt * 4);
      this._finalize(false, nowMs);
      return;
    }

    if (this.cranking) {
      this.rpm = 240;
      this.wheelSpeed *= Math.max(0, 1 - 3.5 * dt);
      if (nowMs >= this.crankUntil) {
        this.cranking = false;
        this.running = true;
        this.rpm = c.idleRpm + 750;
        this.lastEvent = "Engine Running";
      }
      this._finalize(true, nowMs);
      return;
    }

    if (!this.running) {
      const lurching = !inputs.emergStop && this.brake < 0.3 && nowMs < this.stallLurchUntil && this.stallLurchDir !== 0;
      const decay = nowMs < this.shutdownUntil ? 1400 : 2200;
      this.rpm = Math.max(0, this.rpm - decay * dt);
      this.boost = Math.max(0, this.boost - 3.0 * dt);
      if (lurching) {
        this.outMotorPct = this.stallLurchDir * Math.min(56, Math.max(34, c.speedCapPct));
        this.mistActive = this.autoMistEnabled;
        return;
      }
      this.wheelSpeed = this._moveTowardZero(this.wheelSpeed, (1.1 + 3.2 * this.brake) * dt);
      this._finalize(true, nowMs);
      return;
    }

    // Kesici
    if (this.rpm >= c.revCutRpm) this.revLimiterCut = true;
    else if (this.rpm <= c.revCutRpm - 260) this.revLimiterCut = false;

    const effThr = this.revLimiterCut ? 0 : this.throttle;
    const engage = this.clutchEngage;
    const inertiaRate = 0.55 + c.flywheelInertia * 0.85; // dusuk = agir dizel volan

    // Turbo dolum & blow-off
    const targetBoost = clamp((this.rpm / c.redlineRpm) * 1.15 * effThr, 0, 1);
    const prevBoost = this.boost;
    this.boost += (targetBoost - this.boost) * Math.min(1, dt * (targetBoost > this.boost ? 3.2 : 5.5));
    if (prevBoost > 0.40 && this.throttle < 0.08 && prevBoost - this.boost > 0.03) {
      this.blowOffUntil = nowMs + 220;
    }

    // Bosta veya tam debriyaj
    const freeTarget = c.idleRpm + effThr * (c.redlineRpm - c.idleRpm + 180);
    if (this.gear === 0 || engage < 0.05) {
      const prevRpm = this.rpm;
      const upRate = (c.redlineRpm * 1.65) * inertiaRate;
      const dnRate = (c.redlineRpm * 0.62) * inertiaRate;
      const rStep = freeTarget > this.rpm ? upRate : dnRate;
      this.rpm += clamp(freeTarget - this.rpm, -rStep * dt, rStep * dt);
      if (prevRpm - this.rpm > 12 && this.rpm > c.redlineRpm * 0.55 && this.throttle < 0.08) {
        this.overrunUntil = nowMs + 180;
      }
      this.wheelSpeed = this._moveTowardZero(this.wheelSpeed, (0.42 + 2.8 * this.brake) * dt);
      this.lowRpmSince = 0;
      this._finalize(false, nowMs);
      return;
    }

    // Kavranmis surus
    const dir = this.gear < 0 ? -1 : 1;
    const ratio = (c.gearRatios && c.gearRatios[String(this.gear)]) || 0.6;
    const gearMax = ratio * capNorm;
    const spdInDir = dir * this.wheelSpeed;
    const wheelRpm = clamp((spdInDir / Math.max(0.1, gearMax)) * c.redlineRpm, -1200, c.redlineRpm + 300);
    const gearTorque = 1.0 / (0.65 + 0.45 * Math.abs(this.gear));

    if (this.brake > 0.05) {
      this.wheelSpeed = this._moveTowardZero(this.wheelSpeed, (0.5 + 2.6 * this.brake) * dt);
    } else if (this.throttle > 0.02) {
      const targetWheel = dir * gearMax * (0.12 + 0.88 * this.throttle);
      const accel = (0.95 * gearTorque * engage) * dt;
      if (this.revLimiterCut) {
        if (dir > 0 && this.wheelSpeed < targetWheel) {
          this.wheelSpeed = Math.min(targetWheel, this.wheelSpeed + accel * 0.25);
        } else if (dir < 0 && this.wheelSpeed > targetWheel) {
          this.wheelSpeed = Math.max(targetWheel, this.wheelSpeed - accel * 0.25);
        }
      } else if (dir > 0 && this.wheelSpeed < targetWheel) {
        this.wheelSpeed = Math.min(targetWheel, this.wheelSpeed + accel);
      } else if (dir < 0 && this.wheelSpeed > targetWheel) {
        this.wheelSpeed = Math.max(targetWheel, this.wheelSpeed - accel);
      } else {
        this.wheelSpeed = this._moveTowardZero(this.wheelSpeed, (0.45 + 0.35 * engage) * dt);
      }
    } else {
      this.wheelSpeed = this._moveTowardZero(this.wheelSpeed, (0.38 + 0.30 * engage) * dt);
    }

    const slipBonus = (1 - engage) * (c.redlineRpm * 0.42) + effThr * (520 * gearTorque);
    let coupledTarget = Math.max(wheelRpm, wheelRpm + slipBonus * effThr);
    if (Math.abs(this.gear) <= 1 && effThr > 0.08) {
      coupledTarget = Math.max(coupledTarget, c.idleRpm + 240 + effThr * 950);
    }
    if (this.revLimiterCut) {
      coupledTarget = Math.min(coupledTarget, c.revCutRpm - 320);
    }
    if (spdInDir < 0.02 && effThr < 0.12 && engage > 0.65) {
      coupledTarget = c.stallRpm * 0.65;
    }
    if (Math.abs(this.gear) >= 2 && spdInDir < 0.12 * gearMax && engage > 0.70 && effThr < 0.32) {
      coupledTarget = Math.min(coupledTarget, c.stallRpm * 0.75 + effThr * 350);
    }

    const downMult = (this.brake > 0.10 && engage > 0.65) ? 2.5 : 0.85;
    const rpmStep = (coupledTarget > this.rpm ? c.redlineRpm * 1.25 : c.redlineRpm * downMult) * inertiaRate;
    this.rpm += clamp(coupledTarget - this.rpm, -rpmStep * dt, rpmStep * dt);
    this.rpm = clamp(this.rpm, 180, c.redlineRpm + 150);

    // Istop
    if (engage > 0.65 && this.rpm < c.stallRpm) {
      if (this.lowRpmSince === 0) this.lowRpmSince = nowMs;
      else if (nowMs - this.lowRpmSince >= c.stallDelayMs) {
        this.killEngine(nowMs, true);
        this.wheelSpeed = 0;
      }
    } else {
      this.lowRpmSince = 0;
    }

    this._finalize(false, nowMs);
  }

  _moveTowardZero(v, d) {
    if (v > d) return v - d;
    if (v < -d) return v + d;
    return 0;
  }

  _finalize(forceStop, nowMs) {
    const cap = this.cfg.speedCapPct;
    if (forceStop || Math.abs(this.wheelSpeed) < 0.025) {
      this.outMotorPct = 0;
    } else {
      const capNorm = cap / 100;
      const frac = clamp((Math.abs(this.wheelSpeed) - 0.025) / Math.max(0.1, capNorm - 0.025), 0, 1);
      const mag = 14 + Math.round(frac * (cap - 14));
      this.outMotorPct = this.wheelSpeed > 0 ? mag : -mag;
    }

    const thrHit = this.cfg.mistThresholdPct;
    let autoWant = false;
    if (this.running) {
      if (!this.manualMode) autoWant = Math.abs(this.outMotorPct) >= thrHit;
      else {
        const freeRev = (this.gear === 0 || this.clutch > 0.7) && (this.throttle > 0.45 || this.rpm > this.cfg.redlineRpm * 0.62);
        autoWant = Math.abs(this.outMotorPct) >= thrHit || this.revLimiterCut || freeRev || nowMs < this.overrunUntil;
      }
    }
    this.mistActive = !this.brake && (this.manualMist || (this.autoMistEnabled && autoWant));
  }
}
