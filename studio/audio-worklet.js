// Gercek zamanli Web AudioWorklet DSP sentezleyici: Mini-NFS v8 (7-Bantli Transit 2.5D) + Prosedurel Sentez
class EngineAudioProcessor extends AudioWorkletProcessor {
  constructor() {
    super();
    this.params = {
      soundEngine: "nfs_v8",
      rpm: 0,
      throttle: 0,
      boost: 0,
      wheelSpeed: 0,
      gear: 0,
      running: false,
      cranking: false,
      revCut: false,
      inStall: false,
      inShutdown: false,
      shutdownT: 0,
      inShift: false,
      inOverrun: false,
      inBlowOff: false,
      redlineRpm: 4400,
      dieselClatter: 0.78,
      bassWeight: 0.85,
      exhaustRasp: 0.45,
      turboLevel: 0.58,
      gearWhine: 0.25,
      reverseBeep: true,
      reverseBeepLevel: 0.35,
      hpfCutoffHz: 75,
      lpfCutoffHz: 2100,
      masterGain: 0.45,
    };

    this.phase = 0;
    this.prevHalfPhase = 0;
    this.knockEnv = 0;
    this.knockOscPhase = 0;
    this.starterPhase = 0;
    this.gearPhase = 0;
    this.turboPhase = 0;
    this.beepTimer = 0;
    this.beepPhase = 0;
    this.sRpm = 0;
    this.sThr = 0;
    this.sBoost = 0;
    this.rng = 0x13579bdf;
    this.lpNoise = 0;
    this.hpNoise = 0;
    this.hpfPrevIn = 0;
    this.hpfPrevOut = 0;
    this.outLpf1 = 0;
    this.outLpf2 = 0;
    this.scopeBuf = new Float32Array(128);
    this.scopeIdx = 0;
    this.scopeCounter = 0;
    this.peakLevel = 0;

    // Mini-NFS v8 7-bantli ornek bankasi durumu
    this.bank = null;
    this.bandPos = [];
    this.mechPos = 0;
    this.crankPos = 1e9;
    this.wasCranking = false;
    this.nfsLpState = 0;

    this.port.onmessage = (ev) => {
      if (!ev.data || typeof ev.data !== "object") return;
      if (ev.data.type === "loadBank" && ev.data.meta && ev.data.bytes) {
        this._loadBank(ev.data.meta, new Uint8Array(ev.data.bytes));
        return;
      }
      Object.assign(this.params, ev.data);
    };
  }

  _sliceU8ToFloat(bytes, offset, length) {
    const out = new Float32Array(length);
    for (let i = 0; i < length; i++) {
      out[i] = (bytes[offset + i] - 128) / 127.0;
    }
    return out;
  }

  _loadBank(meta, bytes) {
    const crank = this._sliceU8ToFloat(bytes, meta.crank.offset, meta.crank.length);
    const mech = this._sliceU8ToFloat(bytes, meta.mech.offset, meta.mech.length);
    const bands = meta.bands.map((b) => ({
      name: b.name,
      rpm: b.rpm,
      data: this._sliceU8ToFloat(bytes, b.offset, b.length),
    }));
    this.bank = { sampleRate: meta.sampleRate || 16000, crank, mech, bands };
    this.bandPos = bands.map(() => 0);
    this.mechPos = 0;
    this.crankPos = crank.length;
    this.port.postMessage({ bankReady: true, name: meta.name, kb: (bytes.length / 1024).toFixed(1) });
  }

  _sampLin(arr, pos) {
    const n = arr.length;
    let p = pos % n;
    if (p < 0) p += n;
    const i0 = p | 0;
    const frac = p - i0;
    const i1 = i0 + 1 < n ? i0 + 1 : 0;
    return arr[i0] * (1 - frac) + arr[i1] * frac;
  }

  rand() {
    this.rng ^= this.rng << 13;
    this.rng ^= this.rng >>> 17;
    this.rng ^= this.rng << 5;
    return (this.rng >> 16) / 32768;
  }

  tanhSafe(x) {
    return x / (1 + Math.abs(x));
  }

  process(_inputs, outputs) {
    const out = outputs[0][0];
    if (!out) return true;
    const sr = sampleRate;
    const p = this.params;

    // 2-kutuplu LPF ve 1-kutuplu HPF (laptop hoparlor koruma & ton ayari)
    const rcAlpha = Math.min(0.95, (2 * Math.PI * p.lpfCutoffHz) / (sr + 2 * Math.PI * p.lpfCutoffHz));
    const hpfAlpha = sr / (sr + 2 * Math.PI * Math.max(25, p.hpfCutoffHz || 75));

    for (let i = 0; i < out.length; i++) {
      this.sRpm += (p.rpm - this.sRpm) * 0.003;
      this.sThr += (p.throttle - this.sThr) * 0.005;
      this.sBoost += (p.boost - this.sBoost) * 0.004;

      const wn = this.rand();
      this.lpNoise += (wn - this.lpNoise) * 0.14;
      this.hpNoise = wn - this.lpNoise;

      let sig = 0;
      const useNfs = (p.soundEngine === "nfs_v9" || p.soundEngine === "nfs_v8") && this.bank !== null;

      if (useNfs) {
        const bk = this.bank;
        const stepBase = bk.sampleRate / sr;
        if (p.cranking && !this.wasCranking) {
          this.crankPos = 0;
        }
        this.wasCranking = Boolean(p.cranking);
        if (!p.running && !p.cranking && !p.inStall && !p.inShutdown) {
          this.crankPos = bk.crank.length;
        }

        let cVal = 0;
        let cMix = 0;
        if (this.crankPos < bk.crank.length) {
          const i0 = this.crankPos | 0;
          const f = this.crankPos - i0;
          const i1 = i0 + 1 < bk.crank.length ? i0 + 1 : bk.crank.length - 1;
          cVal = bk.crank[i0] * (1 - f) + bk.crank[i1] * f;
          this.crankPos += stepBase;
          const tCrank = this.crankPos / bk.sampleRate;
          if (p.cranking || tCrank < 2.1) {
            cMix = 1.0;
          } else {
            cMix = Math.max(0.0, 1.0 - (tCrank - 2.1) / 0.8);
          }
        }

        let engShaped = 0;
        if (p.inStall) {
          this.phase = (this.phase + 20 / sr) % 1;
          engShaped = this.tanhSafe(Math.sin(2 * Math.PI * this.phase) * 2.4) * 0.45 + this.lpNoise * 0.22;
        } else if (p.inShutdown) {
          const t = Math.max(0, Math.min(1, p.shutdownT || 0));
          const shutRate = Math.max(0.36, 0.96 - 0.60 * t);
          this.bandPos[0] += shutRate * stepBase;
          const idleDown = this._sampLin(bk.bands[0].data, this.bandPos[0]);
          const compHz = Math.max(4.5, 18.0 - 13.0 * t);
          this.phase = (this.phase + compHz / sr) % 1;
          const compPulse = Math.sin(2 * Math.PI * this.phase);
          const chug = this.tanhSafe(compPulse * 2.2) * (0.28 + 0.18 * (1 - t)) + this.lpNoise * 0.16;
          const fadeOut = t > 0.82 ? Math.max(0, (1 - t) / 0.18) : 1.0;
          const env = (1 - 0.55 * t) * fadeOut;
          engShaped = (idleDown * (0.72 * (1 - t)) + chug) * env;
        } else if (p.running || (cMix > 0 && cMix < 1.0)) {
          const rpm = Math.max(700, this.sRpm);
          const load = this.sThr;
          const bands = bk.bands;
          let loIdx = 0;
          for (let b = 0; b < bands.length - 1; b++) {
            if (rpm >= bands[b].rpm) loIdx = b;
          }
          const hiIdx = Math.min(bands.length - 1, loIdx + 1);

          let eng = 0;
          if (loIdx === hiIdx) {
            const rate = Math.max(0.85, Math.min(1.32, rpm / bands[loIdx].rpm));
            this.bandPos[loIdx] += rate * stepBase;
            eng = this._sampLin(bands[loIdx].data, this.bandPos[loIdx]);
          } else {
            const rLo = bands[loIdx].rpm;
            const rHi = bands[hiIdx].rpm;
            const w = Math.max(0, Math.min(1, (rpm - rLo) / (rHi - rLo)));
            const ang = w * 0.5 * Math.PI;
            const rateLo = Math.max(0.82, Math.min(1.26, rpm / rLo));
            const rateHi = Math.max(0.78, Math.min(1.26, rpm / rHi));
            this.bandPos[loIdx] += rateLo * stepBase;
            this.bandPos[hiIdx] += rateHi * stepBase;
            eng = this._sampLin(bands[loIdx].data, this.bandPos[loIdx]) * Math.cos(ang) +
                  this._sampLin(bands[hiIdx].data, this.bandPos[hiIdx]) * Math.sin(ang);
          }

          // 0 km/h acik kaput mekanik dizel dokusu (dieselClatter slider ile canli kontrol)
          const mechRate = Math.max(0.85, Math.min(1.28, Math.pow(rpm / 1800, 0.45)));
          this.mechPos += mechRate * stepBase;
          const mechVal = this._sampLin(bk.mech, this.mechPos);
          const mechGain = Math.max(0, Math.min(1, (rpm - 1050) / 1400)) * (0.12 + 0.30 * load) * (p.dieselClatter / 0.78);

          // Yuksek devir egzoz basinci doygunlugu & bas sicakligi (bassWeight + exhaustRasp)
          const hiDrive = Math.max(0, (rpm - 3100) / 1400) * load;
          this.nfsLpState += (0.24 * stepBase) * (eng - this.nfsLpState);
          const bassBoost = (0.18 + 0.35 * p.bassWeight) * (0.35 + 0.65 * hiDrive);
          engShaped = eng * (0.95 + 0.32 * load) + mechVal * mechGain + this.nfsLpState * bassBoost;
          if (hiDrive > 0 || p.exhaustRasp > 0.45) {
            const grit = 1.15 + 0.55 * hiDrive + Math.max(0, p.exhaustRasp - 0.45) * 0.9;
            engShaped = Math.tanh(engShaped * grit) / (1.0 + 0.22 * hiDrive);
          }

          // Opsiyonel turbo isligi & blow-off (turboLevel > 0 ise)
          if (p.turboLevel > 0.02) {
            const rpmRatio = Math.min(1.2, rpm / Math.max(2000, p.redlineRpm));
            const turboHz = 1400 + this.sBoost * 2400 + rpmRatio * 650;
            this.turboPhase = (this.turboPhase + turboHz / sr) % 1;
            const whistle = Math.sin(2 * Math.PI * this.turboPhase) * (0.02 + 0.12 * this.sBoost * this.sBoost) * p.turboLevel;
            const blow = p.inBlowOff ? this.hpNoise * 0.22 * p.turboLevel : 0;
            engShaped += whistle + blow;
          }

          if (p.revCut) engShaped *= 0.16;
          if (p.inShift) engShaped += 0.16 * this.lpNoise;

          const wSpd = Math.abs(p.wheelSpeed);
          if (wSpd > 0.02 && p.gearWhine > 0.01) {
            const whineHz = (p.gear === -1 ? 340 : 210) + wSpd * 1700;
            this.gearPhase = (this.gearPhase + whineHz / sr) % 1;
            engShaped += (p.gear === -1 ? 0.14 : 0.05) * p.gearWhine * Math.sin(2 * Math.PI * this.gearPhase);
          }
        }

        sig = Math.tanh((cVal * cMix + engShaped * (1 - cMix)) * 1.25);

        if (p.running && p.gear === -1 && p.reverseBeep && p.reverseBeepLevel > 0.01) {
          this.beepTimer = (this.beepTimer + 1 / sr) % 0.72;
          if (this.beepTimer < 0.34) {
            this.beepPhase = (this.beepPhase + 2350 / sr) % 1;
            sig += p.reverseBeepLevel * 0.32 * Math.sin(2 * Math.PI * this.beepPhase);
          }
        } else {
          this.beepTimer = 0;
        }
      } else if (p.cranking) {
        // Agir dizel mars motoru sikistirma ritmi (~5.8 Hz)
        this.starterPhase = (this.starterPhase + 5.8 / sr) % 1;
        this.gearPhase = (this.gearPhase + 340 / sr) % 1;
        const comp = 0.52 + 0.48 * Math.sin(2 * Math.PI * this.starterPhase);
        const knockTap = this.starterPhase < 0.12 ? 0.55 : 0.0;
        sig = comp * (0.40 * Math.sin(2 * Math.PI * this.gearPhase) + 0.35 * Math.sin(2 * Math.PI * 3.5 * this.starterPhase) + 0.30 * this.lpNoise) + knockTap * 0.25 * this.hpNoise;
      } else if (p.inStall) {
        this.phase = (this.phase + 20 / sr) % 1;
        sig = this.tanhSafe(Math.sin(2 * Math.PI * this.phase) * 2.4) * 0.45 + this.lpNoise * 0.22;
      } else if (p.inShutdown) {
        const t = Math.max(0, Math.min(1, p.shutdownT || 0));
        const compHz = Math.max(4.5, 18.0 - 13.0 * t);
        this.phase = (this.phase + compHz / sr) % 1;
        const fadeOut = t > 0.82 ? Math.max(0, (1 - t) / 0.18) : 1.0;
        sig = (this.tanhSafe(Math.sin(2 * Math.PI * this.phase) * 2.3) * 0.42 + this.lpNoise * 0.18) * (1 - 0.55 * t) * fadeOut;
      } else if (p.running) {
        const rpmRatio = Math.min(1.2, this.sRpm / Math.max(2000, p.redlineRpm));
        // 4-silindir 4-zamanli atesleme frekansi
        const fireHz = Math.max(15, (this.sRpm / 60) * 2.0);
        this.phase = (this.phase + (fireHz * 0.5) / sr) % 2.0; // 0..2 = 1 krang turu

        // Her atesleme vurumunda enjektor dizel takirti zarfini tetikle (phase 0.5 adimlarda!)
        const fireSlot = (this.phase * 2) % 1;
        if (fireSlot < this.prevHalfPhase) {
          this.knockEnv = 1.0;
        }
        this.prevHalfPhase = fireSlot;
        this.knockEnv *= Math.exp(-1 / (sr * 0.0065)); // ~6.5ms dizel vuruntu sonumu

        const ang = this.phase * Math.PI;
        const sub = (0.45 + 0.45 * p.bassWeight) * Math.sin(ang);
        const h1 = (0.80 + 0.35 * p.bassWeight) * Math.sin(2 * ang);
        const h2 = (0.28 + 0.52 * this.sThr) * Math.sin(4 * ang + 0.35);
        const h3 = (0.12 + 0.38 * this.sThr) * Math.sin(6 * ang);

        // Dizel enjektor "tak-tak-tak" mekanik vuruntu (~1050 Hz metalik rezonans)
        this.knockOscPhase = (this.knockOscPhase + (950 + rpmRatio * 450) / sr) % 1;
        const clatterGain = p.dieselClatter * (1.05 - 0.35 * rpmRatio + 0.30 * this.sThr);
        const knock = this.knockEnv * clatterGain * (0.55 * Math.sin(2 * Math.PI * this.knockOscPhase) + 0.45 * this.hpNoise);

        // Egzoz basinc gurultusu
        const pulseEnv = 0.55 + 0.45 * Math.sin(2 * ang);
        const exhNoise = this.lpNoise * pulseEnv * (0.30 + 0.65 * this.sThr) * (0.5 + 0.8 * p.exhaustRasp);

        const drive = 1.15 + 1.45 * this.sThr + 0.9 * p.exhaustRasp;
        let engineWave = this.tanhSafe((sub + h1 + h2 + h3 + exhNoise) * drive) + knock * 0.65;

        // Turbo ıslığı + blow-off (çuff)
        if (p.turboLevel > 0.01) {
          const turboHz = 1400 + this.sBoost * 2400 + rpmRatio * 650;
          this.turboPhase = (this.turboPhase + turboHz / sr) % 1;
          const whistle = Math.sin(2 * Math.PI * this.turboPhase) * (0.04 + 0.18 * this.sBoost * this.sBoost) * p.turboLevel;
          const blow = p.inBlowOff ? this.hpNoise * 0.24 * p.turboLevel : 0;
          engineWave += whistle + blow;
        }

        // Kesici
        if (p.revCut) engineWave *= 0.14;
        if (p.inOverrun && Math.abs(wn) > 0.965) engineWave += 0.38 * wn;

        // Sanziman / Geri vites disli viziltisi
        const wSpd = Math.abs(p.wheelSpeed);
        if (wSpd > 0.02 && p.gearWhine > 0.01) {
          const whineHz = (p.gear === -1 ? 340 : 210) + wSpd * 1700;
          this.gearPhase = (this.gearPhase + whineHz / sr) % 1;
          const gMult = p.gear === -1 ? 0.18 : 0.07;
          engineWave += gMult * p.gearWhine * Math.sin(2 * Math.PI * this.gearPhase);
        }

        if (p.inShift) engineWave += 0.25 * this.lpNoise;
        sig = engineWave;

        // Minibus geri vites "dit-dit" uyarisi (gear == -1)
        if (p.gear === -1 && p.reverseBeep && p.reverseBeepLevel > 0.01) {
          this.beepTimer = (this.beepTimer + 1 / sr) % 0.72;
          if (this.beepTimer < 0.34) {
            this.beepPhase = (this.beepPhase + 2350 / sr) % 1;
            sig += p.reverseBeepLevel * 0.32 * Math.sin(2 * Math.PI * this.beepPhase);
          }
        } else {
          this.beepTimer = 0;
        }
      }

      // 1-kutuplu HPF (kucuk hoparlorun zirildamasini onler) + 2-kutuplu LPF
      const hpfOut = hpfAlpha * (this.hpfPrevOut + sig - this.hpfPrevIn);
      this.hpfPrevIn = sig;
      this.hpfPrevOut = hpfOut;
      this.outLpf1 += (hpfOut - this.outLpf1) * rcAlpha;
      this.outLpf2 += (this.outLpf1 - this.outLpf2) * rcAlpha;

      const sample = this.tanhSafe(this.outLpf2) * p.masterGain;
      out[i] = sample;

      this.peakLevel = Math.max(this.peakLevel * 0.999, Math.abs(sample));
      if ((this.scopeCounter++ & 1) === 0) {
        this.scopeBuf[this.scopeIdx++] = sample;
        if (this.scopeIdx >= this.scopeBuf.length) {
          this.scopeIdx = 0;
          this.port.postMessage({ scope: this.scopeBuf.slice(), peak: this.peakLevel });
        }
      }
    }
    return true;
  }
}

registerProcessor("engine-audio-processor", EngineAudioProcessor);
