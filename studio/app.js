import {
  DEFAULT_CONFIG,
  PRESETS,
  RcEngineSimulator,
  applyDeadzoneAndExpo,
  clamp,
} from "./engine-physics.js";

const STORAGE_KEY = "rc_araba_studio_en_v1";

const DEFAULT_BINDINGS = {
  shiftUp:        { label: "Shift Up",           btn: 5, hint: "R1 / RB" },
  shiftDown:      { label: "Shift Down",         btn: 4, hint: "L1 / LB" },
  ignition:       { label: "Ignition / Crank",   btn: 9, hint: "Start (+)" },
  toggleMode:     { label: "Manual / Auto Mode", btn: 8, hint: "Select (-)" },
  emergBrake:     { label: "Emergency Brake",    btn: 1, hint: "B" },
  manualMist:     { label: "Manual Smoke",       btn: 0, hint: "A" },
  toggleAutoMist: { label: "Auto-Smoke On/Off",  btn: 2, hint: "X" },
  centerReset:    { label: "Reset Steer Trim",   btn: 3, hint: "Y" },
};

const AUDIO_SLIDERS = [
  { key: "masterGain",       label: "Master Volume / Speaker Limit", min: 0.05, max: 0.85, step: 0.01, fmt: (v) => `${Math.round(v * 100)}%` },
  { key: "idleRpm",          label: "Idle RPM",                      min: 550,  max: 1200, step: 10,   fmt: (v) => `${Math.round(v)} RPM` },
  { key: "redlineRpm",       label: "Redline RPM",                   min: 3200, max: 7800, step: 100,  fmt: (v) => `${Math.round(v)} RPM` },
  { key: "revCutRpm",        label: "Rev Limiter RPM",               min: 3000, max: 7600, step: 50,   fmt: (v) => `${Math.round(v)} RPM` },
  { key: "dieselClatter",    label: "Diesel Clatter / Knock",        min: 0,    max: 1.0,  step: 0.02, fmt: (v) => `${Math.round(v * 100)}%` },
  { key: "bassWeight",       label: "Sub-Bass / Diesel Rumble",      min: 0,    max: 1.0,  step: 0.02, fmt: (v) => `${Math.round(v * 100)}%` },
  { key: "exhaustRasp",      label: "Exhaust Rasp / Grit",           min: 0,    max: 1.0,  step: 0.02, fmt: (v) => `${Math.round(v * 100)}%` },
  { key: "turboLevel",       label: "Turbo Whistle & Blow-Off",      min: 0,    max: 1.0,  step: 0.02, fmt: (v) => `${Math.round(v * 100)}%` },
  { key: "gearWhine",        label: "Transmission Gear Whine",       min: 0,    max: 1.0,  step: 0.02, fmt: (v) => `${Math.round(v * 100)}%` },
  { key: "reverseBeepLevel", label: "Reverse Beep Volume",           min: 0,    max: 1.0,  step: 0.05, fmt: (v) => `${Math.round(v * 100)}%` },
  { key: "hpfCutoffHz",      label: "Speaker High-Pass (HPF)",       min: 30,   max: 180,  step: 5,    fmt: (v) => `${Math.round(v)} Hz` },
  { key: "lpfCutoffHz",      label: "Speaker Low-Pass (LPF)",        min: 700,  max: 5000, step: 50,   fmt: (v) => `${Math.round(v)} Hz` },
];

const CONTROL_SLIDERS = [
  { key: "steerDeadzone",       label: "Steering Deadzone",          min: 0,    max: 0.25, step: 0.01, fmt: (v) => `${Math.round(v * 100)}%` },
  { key: "steerExpo",           label: "Steering Expo Curve",        min: 0,    max: 0.85, step: 0.05, fmt: (v) => `${Math.round(v * 100)}% Expo` },
  { key: "steerCenterUs",       label: "Steering Center Trim",       min: 1500, max: 1700, step: 5,    fmt: (v) => `${Math.round(v)} µs` },
  { key: "steerRightUs",        label: "Steering Right Limit",       min: 1250, max: 1450, step: 10,   fmt: (v) => `${Math.round(v)} µs` },
  { key: "steerLeftUs",         label: "Steering Left Limit",        min: 1700, max: 1900, step: 10,   fmt: (v) => `${Math.round(v)} µs` },
  { key: "steerDeadbandKickUs", label: "Center Return Kick",         min: 0,    max: 30,   step: 1,    fmt: (v) => `${Math.round(v)} µs` },
  { key: "throttleDeadzone",    label: "Throttle Deadzone",          min: 0,    max: 0.20, step: 0.01, fmt: (v) => `${Math.round(v * 100)}%` },
  { key: "throttleExpo",        label: "Throttle Expo Curve",        min: 0,    max: 0.70, step: 0.05, fmt: (v) => `${Math.round(v * 100)}% Expo` },
  { key: "clutchDeadzone",      label: "Clutch Deadzone",            min: 0,    max: 0.20, step: 0.01, fmt: (v) => `${Math.round(v * 100)}%` },
  { key: "clutchBiteStart",     label: "Clutch Bite Start",          min: 0.05, max: 0.50, step: 0.02, fmt: (v) => `${Math.round(v * 100)}%` },
  { key: "clutchBiteEnd",       label: "Clutch Full Disengage",      min: 0.55, max: 0.95, step: 0.02, fmt: (v) => `${Math.round(v * 100)}%` },
  { key: "brakeDeadzone",       label: "Brake Deadzone",             min: 0,    max: 0.25, step: 0.01, fmt: (v) => `${Math.round(v * 100)}%` },
];

const GEAR_SLIDERS = [
  { key: "speedCapPct",      label: "Global Speed Cap (DRV8833)",    min: 35,  max: 85,  step: 5,    fmt: (v) => `${Math.round(v)}%` },
  { key: "gearCount",        label: "Forward Gears",                 min: 4,   max: 5,   step: 1,    fmt: (v) => `${Math.round(v)} Speed` },
  { key: "gear:-1",          label: "Reverse (R) Ratio",             min: 0.25,max: 0.70,step: 0.02, fmt: (v) => `${Math.round(v * 100)}%` },
  { key: "gear:1",           label: "1st Gear Ratio",                min: 0.25,max: 0.65,step: 0.02, fmt: (v) => `${Math.round(v * 100)}%` },
  { key: "gear:2",           label: "2nd Gear Ratio",                min: 0.40,max: 0.80,step: 0.02, fmt: (v) => `${Math.round(v * 100)}%` },
  { key: "gear:3",           label: "3rd Gear Ratio",                min: 0.55,max: 0.95,step: 0.02, fmt: (v) => `${Math.round(v * 100)}%` },
  { key: "gear:4",           label: "4th Gear Ratio",                min: 0.70,max: 1.05,step: 0.02, fmt: (v) => `${Math.round(v * 100)}%` },
  { key: "gear:5",           label: "5th Gear Ratio",                min: 0.85,max: 1.25,step: 0.02, fmt: (v) => `${Math.round(v * 100)}%` },
  { key: "flywheelInertia",  label: "Flywheel Lightness (Rev Rate)", min: 0.15,max: 1.20,step: 0.05, fmt: (v) => `${v.toFixed(2)}x` },
  { key: "stallRpm",         label: "Stall RPM Threshold",           min: 300, max: 680, step: 10,   fmt: (v) => `${Math.round(v)} RPM` },
  { key: "stallDelayMs",     label: "Stall Grace Delay",             min: 80,  max: 500, step: 20,   fmt: (v) => `${Math.round(v)} ms` },
  { key: "mistThresholdPct", label: "Auto-Smoke Throttle Threshold", min: 10,  max: 50,  step: 5,    fmt: (v) => `${Math.round(v)}%` },
];

const state = loadState();
const sim = new RcEngineSimulator(state.config);
let audioCtx = null;
let workletNode = null;
let audioRunning = false;
let soundEngine = state.soundEngine || "nfs_v9";
let loadedBankKey = "";
let mouseThrottle = 0;
let triggerSource = state.triggerSource || "auto"; // auto | buttons67 | axes25 | axes45
let learningAction = null;
let prevBtnStates = {};
let prevPresetKey = state.presetKey || "minibus";
let scopeSamples = new Float32Array(128);
let scopePeak = 0;
let espConnected = false;
let espPortName = "";
let liveCmdInFlight = false;
let lastSerialSendMs = 0;
let lastStatusPollMs = 0;
const pendingSets = {};
let setFlushTimer = null;
const keyDown = new Set();

function loadState() {
  try {
    const raw = localStorage.getItem(STORAGE_KEY);
    if (raw) {
      const parsed = JSON.parse(raw);
      return {
        presetKey: parsed.presetKey || "minibus",
        soundEngine: parsed.soundEngine || "nfs_v9",
        triggerSource: parsed.triggerSource || "auto",
        config: { ...JSON.parse(JSON.stringify(DEFAULT_CONFIG)), ...(parsed.config || {}) },
        bindings: { ...JSON.parse(JSON.stringify(DEFAULT_BINDINGS)), ...(parsed.bindings || {}) },
      };
    }
  } catch (_) {}
  return {
    presetKey: "minibus",
    soundEngine: "nfs_v9",
    triggerSource: "auto",
    config: JSON.parse(JSON.stringify(DEFAULT_CONFIG)),
    bindings: JSON.parse(JSON.stringify(DEFAULT_BINDINGS)),
  };
}

function saveState() {
  try {
    localStorage.setItem(STORAGE_KEY, JSON.stringify({
      presetKey: prevPresetKey,
      soundEngine,
      triggerSource,
      config: sim.cfg,
      bindings: state.bindings,
    }));
  } catch (_) {}
}

// --- UI Kurulumu ---
const el = (id) => document.getElementById(id);

function buildSliders(containerId, defs) {
  const host = el(containerId);
  defs.forEach((d) => {
    const box = document.createElement("div");
    box.className = "slider-item";
    const head = document.createElement("div");
    head.className = "slider-head";
    const lbl = document.createElement("span");
    lbl.textContent = d.label;
    const valSpan = document.createElement("span");
    valSpan.className = "val";
    valSpan.id = `val_${d.key}`;
    head.append(lbl, valSpan);

    const inp = document.createElement("input");
    inp.type = "range";
    inp.min = d.min;
    inp.max = d.max;
    inp.step = d.step;
    inp.id = `sl_${d.key}`;
    inp.value = getConfigVal(d.key);
    valSpan.textContent = d.fmt(parseFloat(inp.value));

    inp.addEventListener("input", () => {
      const num = parseFloat(inp.value);
      setConfigVal(d.key, num);
      valSpan.textContent = d.fmt(num);
      saveState();
      queueEspSet(d.key, num);
      if (d.key.startsWith("steer")) drawCurveCanvas();
    });

    box.append(head, inp);
    host.appendChild(box);
  });
}

function getConfigVal(key) {
  if (key.startsWith("gear:")) {
    return sim.cfg.gearRatios[key.split(":")[1]] ?? 0.5;
  }
  return sim.cfg[key] ?? 0;
}

function setConfigVal(key, val) {
  if (key.startsWith("gear:")) {
    sim.cfg.gearRatios[key.split(":")[1]] = val;
  } else {
    sim.cfg[key] = val;
  }
}

function refreshAllSliders() {
  [...AUDIO_SLIDERS, ...CONTROL_SLIDERS, ...GEAR_SLIDERS].forEach((d) => {
    const inp = el(`sl_${d.key}`);
    const valSpan = el(`val_${d.key}`);
    if (inp && valSpan) {
      const v = getConfigVal(d.key);
      inp.value = v;
      valSpan.textContent = d.fmt(parseFloat(v));
    }
  });
  const revChk = el("chkReverseBeep");
  if (revChk) revChk.checked = Boolean(sim.cfg.reverseBeep);
  drawCurveCanvas();
}

function buildExtraControls() {
  // Audio tab: Reverse beep checkbox
  const revBox = document.createElement("div");
  revBox.className = "slider-item";
  revBox.innerHTML = `<div class="slider-head"><span>Reverse Warning Beep</span></div>
    <label style="display:flex;align-items:center;gap:8px;cursor:pointer;">
      <input type="checkbox" id="chkReverseBeep" ${sim.cfg.reverseBeep ? "checked" : ""} />
      <span>Play warning beep in Reverse (R)</span>
    </label>`;
  el("audioTab").appendChild(revBox);
  el("chkReverseBeep").addEventListener("change", (e) => {
    sim.cfg.reverseBeep = e.target.checked;
    saveState();
    queueEspSet("reverseBeep", e.target.checked ? 1 : 0);
  });

  // Control tab: Trigger Axis Selector
  const trgBox = document.createElement("div");
  trgBox.className = "slider-item";
  trgBox.innerHTML = `<div class="slider-head"><span>Trigger (RT / LT) Input Mode</span></div>
    <select id="triggerSrcSelect" style="width:100%;">
      <option value="auto">Auto Detect (Standard / Linux X-Input)</option>
      <option value="buttons67">Standard Buttons (Btn 7 = Gas, Btn 6 = Clutch)</option>
      <option value="axes25">Linux Axes (-1..+1: Axis 5 = RT, Axis 2 = LT)</option>
      <option value="axes45">Alt Axes (-1..+1: Axis 5 = RT, Axis 4 = LT)</option>
    </select>`;
  el("controlTab").prepend(trgBox);
  el("triggerSrcSelect").value = triggerSource;
  el("triggerSrcSelect").addEventListener("change", (e) => {
    triggerSource = e.target.value;
    saveState();
  });
}

function buildButtonMapUI() {
  const grid = el("buttonMapGrid");
  grid.innerHTML = "";
  Object.entries(state.bindings).forEach(([action, info]) => {
    const item = document.createElement("div");
    item.className = "btn-map-item";
    item.id = `bmap_${action}`;
    item.innerHTML = `
      <div class="btn-map-top">
        <span class="btn-fn">${info.label}</span>
        <button class="mini-btn" data-learn="${action}">Bind</button>
      </div>
      <div class="btn-code" id="bcode_${action}">Btn ${info.btn} (${info.hint})</div>
    `;
    item.querySelector("button").addEventListener("click", () => {
      learningAction = learningAction === action ? null : action;
      Object.keys(prevBtnStates).forEach((k) => {
        if (k.startsWith("learn_")) delete prevBtnStates[k];
      });
      Object.keys(state.bindings).forEach((k) => {
        el(`bmap_${k}`).classList.toggle("learning", learningAction === k);
      });
    });
    grid.appendChild(item);
  });
}

// --- Sekme gecisleri ---
document.querySelectorAll(".tab-btn").forEach((btn) => {
  btn.addEventListener("click", () => {
    document.querySelectorAll(".tab-btn").forEach((b) => b.classList.remove("active"));
    document.querySelectorAll(".tab-panel").forEach((p) => p.classList.remove("active"));
    btn.classList.add("active");
    el(btn.dataset.tab).classList.add("active");
  });
});

// --- Audio Start / Stop ---
const BANK_FILES = {
  nfs_v9: { json: "./assets/transit_v9_psola.json", bin: "./assets/transit_v9_psola.bin", label: "Mini-NFS v9 PSOLA" },
  nfs_v8: { json: "./assets/transit_v8.json", bin: "./assets/transit_v8.bin", label: "Mini-NFS v8 Highway" },
};

async function loadNfsBankIntoWorklet(engineKey = soundEngine) {
  const spec = BANK_FILES[engineKey];
  if (!workletNode || !spec || loadedBankKey === engineKey) return;
  try {
    const [metaRes, binRes] = await Promise.all([fetch(spec.json), fetch(spec.bin)]);
    if (!metaRes.ok || !binRes.ok) return;
    const meta = await metaRes.json();
    const buf = await binRes.arrayBuffer();
    workletNode.port.postMessage({ type: "loadBank", meta, bytes: buf }, [buf]);
    loadedBankKey = engineKey;
  } catch (err) {
    console.warn("Failed to load Mini-NFS bank:", err);
  }
}

function currentCrankMs() {
  return (soundEngine === "nfs_v9" || soundEngine === "nfs_v8") ? 2150 : 480;
}

let audioInitPromise = null;
async function ensureAudioStarted() {
  if (audioRunning) return;
  if (!audioInitPromise) {
    audioInitPromise = toggleAudio().finally(() => { audioInitPromise = null; });
  }
  await audioInitPromise;
}

async function toggleAudio() {
  if (!audioCtx) {
    audioCtx = new (window.AudioContext || window.webkitAudioContext)();
    await audioCtx.audioWorklet.addModule("./audio-worklet.js");
    workletNode = new AudioWorkletNode(audioCtx, "engine-audio-processor", {
      numberOfInputs: 0,
      numberOfOutputs: 1,
      outputChannelCount: [1],
    });
    workletNode.port.onmessage = (ev) => {
      if (ev.data.scope) {
        scopeSamples = ev.data.scope;
        scopePeak = ev.data.peak || 0;
      } else if (ev.data.bankReady) {
        sim.lastEvent = `${ev.data.name || "Mini-NFS"} ready (${ev.data.kb} KB) — Press Enter or W!`;
      }
    };
    workletNode.connect(audioCtx.destination);
    if (soundEngine === "nfs_v9") {
      sim.cfg.lpfCutoffHz = Math.max(sim.cfg.lpfCutoffHz, 4600);
      sim.cfg.turboLevel = 0.0;
      refreshAllSliders();
    }
    await loadNfsBankIntoWorklet(soundEngine);
    audioRunning = true;
  } else if (audioRunning) {
    await audioCtx.suspend();
    audioRunning = false;
  } else {
    await audioCtx.resume();
    audioRunning = true;
  }
  const btn = el("audioToggleBtn");
  btn.textContent = audioRunning ? "Mute Audio" : "Start Audio";
  btn.className = audioRunning ? "danger" : "ok";
  const prompt = el("kbdPrompt");
  if (prompt && audioRunning) {
    prompt.innerHTML = '<span>Audio Active — Hold <strong>W</strong> to rev, <strong>Space</strong> for clutch, <strong>E / Q</strong> to shift, <strong>Enter</strong> to start/stop!</span>';
  }
}

el("audioToggleBtn").addEventListener("click", toggleAudio);

// Kullanici daha once v8 kaydettiyse bile yeni v9 varsayilanini kolayca secsin:
if (soundEngine === "nfs_v8" && !localStorage.getItem("rc_araba_v9_seen")) {
  soundEngine = "nfs_v9";
  localStorage.setItem("rc_araba_v9_seen", "1");
  saveState();
}
el("soundEngineSelect").value = soundEngine;
el("soundEngineSelect").addEventListener("change", async (e) => {
  soundEngine = e.target.value;
  if (soundEngine === "nfs_v9") {
    sim.cfg.lpfCutoffHz = 4600;
    sim.cfg.turboLevel = 0.0;
    refreshAllSliders();
    await loadNfsBankIntoWorklet("nfs_v9");
  } else if (soundEngine === "nfs_v8") {
    sim.cfg.lpfCutoffHz = Math.max(sim.cfg.lpfCutoffHz, 3400);
    sim.cfg.turboLevel = 0.0;
    refreshAllSliders();
    await loadNfsBankIntoWorklet("nfs_v8");
  }
  saveState();
  sim.lastEvent = BANK_FILES[soundEngine]?.label ? `Audio Engine: ${BANK_FILES[soundEngine].label}` : "Audio Engine: Procedural Synth";
});

el("ignBtn").addEventListener("click", async () => {
  if (!audioRunning) await toggleAudio();
  sim.toggleIgnition(performance.now(), currentCrankMs());
  sendEspLines(["CMD ign"]);
});

const revHoldBtn = el("revHoldBtn");
const setRevHold = (on) => {
  mouseThrottle = on ? 1 : 0;
  revHoldBtn.className = on ? "ok" : "";
};
revHoldBtn.addEventListener("pointerdown", async () => {
  if (!audioRunning) await toggleAudio();
  if (!sim.running && !sim.cranking) sim.startCrank(performance.now(), currentCrankMs());
  setRevHold(true);
});
window.addEventListener("pointerup", () => setRevHold(false));
window.addEventListener("pointercancel", () => setRevHold(false));

el("presetSelect").value = prevPresetKey;
el("presetSelect").addEventListener("change", (e) => {
  prevPresetKey = e.target.value;
  sim.applyPreset(prevPresetKey);
  refreshAllSliders();
  saveState();
  syncAllConfigToEsp();
});

el("resetBtn").addEventListener("click", () => {
  localStorage.removeItem(STORAGE_KEY);
  state.bindings = JSON.parse(JSON.stringify(DEFAULT_BINDINGS));
  sim.cfg = JSON.parse(JSON.stringify(DEFAULT_CONFIG));
  prevPresetKey = "minibus";
  el("presetSelect").value = "minibus";
  triggerSource = "auto";
  el("triggerSrcSelect").value = "auto";
  buildButtonMapUI();
  refreshAllSliders();
  syncAllConfigToEsp();
});

// --- Disa Aktar (C++ / JSON) ---
el("exportBtn").addEventListener("click", () => {
  const c = sim.cfg;
  const cpp = `// ESP32 Diesel RC Car Studio Export (${new Date().toISOString()})
// Preset: ${PRESETS[prevPresetKey]?.name || "Custom"}
struct TuningConfig {
    uint16_t steerCenterUs       = ${Math.round(c.steerCenterUs)};
    uint16_t steerRightUs        = ${Math.round(c.steerRightUs)};
    uint16_t steerLeftUs         = ${Math.round(c.steerLeftUs)};
    uint16_t steerDeadbandKickUs = ${Math.round(c.steerDeadbandKickUs)};
    float    steerDeadzone       = ${c.steerDeadzone.toFixed(2)}f;
    float    steerExpo           = ${c.steerExpo.toFixed(2)}f;
    float    throttleDeadzone    = ${c.throttleDeadzone.toFixed(2)}f;
    float    throttleExpo        = ${c.throttleExpo.toFixed(2)}f;
    float    clutchDeadzone      = ${c.clutchDeadzone.toFixed(2)}f;
    float    clutchBiteStart     = ${c.clutchBiteStart.toFixed(2)}f;
    float    clutchBiteEnd       = ${c.clutchBiteEnd.toFixed(2)}f;
    float    brakeDeadzone       = ${c.brakeDeadzone.toFixed(2)}f;
    int      speedCapPct         = ${Math.round(c.speedCapPct)};
    int      gearCount           = ${Math.round(c.gearCount)};
    float    gearRatioR          = ${c.gearRatios["-1"].toFixed(2)}f;
    float    gearRatio1          = ${c.gearRatios["1"].toFixed(2)}f;
    float    gearRatio2          = ${c.gearRatios["2"].toFixed(2)}f;
    float    gearRatio3          = ${c.gearRatios["3"].toFixed(2)}f;
    float    gearRatio4          = ${c.gearRatios["4"].toFixed(2)}f;
    float    gearRatio5          = ${c.gearRatios["5"].toFixed(2)}f;
    float    idleRpm             = ${Math.round(c.idleRpm)}.0f;
    float    redlineRpm          = ${Math.round(c.redlineRpm)}.0f;
    float    revCutRpm           = ${Math.round(c.revCutRpm)}.0f;
    float    flywheelInertia     = ${c.flywheelInertia.toFixed(2)}f;
    float    stallRpm            = ${Math.round(c.stallRpm)}.0f;
    uint32_t stallDelayMs        = ${Math.round(c.stallDelayMs)};
    float    dieselClatter       = ${c.dieselClatter.toFixed(2)}f;
    float    bassWeight          = ${c.bassWeight.toFixed(2)}f;
    float    exhaustRasp         = ${c.exhaustRasp.toFixed(2)}f;
    float    turboLevel          = ${c.turboLevel.toFixed(2)}f;
    float    gearWhine           = ${c.gearWhine.toFixed(2)}f;
    bool     reverseBeep         = ${c.reverseBeep ? "true" : "false"};
    float    reverseBeepLevel    = ${c.reverseBeepLevel.toFixed(2)}f;
    float    hpfCutoffHz         = ${Math.round(c.hpfCutoffHz)}.0f;
    float    lpfCutoffHz         = ${Math.round(c.lpfCutoffHz)}.0f;
    float    masterGain          = ${c.masterGain.toFixed(2)}f;
    int      mistThresholdPct    = ${Math.round(c.mistThresholdPct)};
};`;
  el("exportArea").value = cpp;
  el("exportDialog").showModal();
});

el("copyExportBtn").addEventListener("click", async () => {
  await navigator.clipboard.writeText(el("exportArea").value);
  el("copyExportBtn").textContent = "Copied!";
  setTimeout(() => (el("copyExportBtn").textContent = "Copy"), 1500);
});

el("downloadJsonBtn").addEventListener("click", () => {
  const blob = new Blob([JSON.stringify({ config: sim.cfg, bindings: state.bindings }, null, 2)], { type: "application/json" });
  const a = document.createElement("a");
  a.href = URL.createObjectURL(blob);
  a.download = "rc_araba_tuning.json";
  a.click();
});

// --- USB /dev/ttyUSB0 Uzerinden ESP32 Canli Seri Koprusu ---
async function sendEspLines(lines) {
  if (!espConnected || !lines || lines.length === 0) return;
  try {
    const res = await fetch("/api/serial/cmd", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ lines }),
    });
    if (!res.ok) {
      updateEspUi(false, "");
    }
  } catch (_) {}
}

function queueEspSet(key, val) {
  if (!espConnected) return;
  pendingSets[key] = Number(val);
  if (setFlushTimer) return;
  setFlushTimer = setTimeout(() => {
    setFlushTimer = null;
    const batch = Object.entries(pendingSets).map(([k, v]) => `SET ${k} ${v}`);
    Object.keys(pendingSets).forEach((k) => delete pendingSets[k]);
    sendEspLines(batch);
  }, 45);
}

function syncAllConfigToEsp() {
  if (!espConnected) return;
  const lines = [];
  [...AUDIO_SLIDERS, ...CONTROL_SLIDERS, ...GEAR_SLIDERS].forEach((d) => {
    lines.push(`SET ${d.key} ${getConfigVal(d.key)}`);
  });
  lines.push(`SET reverseBeep ${sim.cfg.reverseBeep ? 1 : 0}`);
  lines.push(sim.manualMode ? "CMD manual" : "CMD auto");
  lines.push(sim.autoMistEnabled ? "CMD automist1" : "CMD automist0");
  if (sim.running || sim.cranking) lines.push("CMD crank");
  sendEspLines(lines);
}

function updateEspUi(connected, port) {
  espConnected = connected;
  espPortName = port || "";
  const btn = el("serialBtn");
  btn.textContent = connected ? `Disconnect ESP32 (${espPortName})` : "Connect ESP32 USB";
  btn.className = connected ? "danger" : "primary";
  el("liveDriveWrap").style.display = connected ? "inline-flex" : "none";
  el("saveEspBtn").style.display = connected ? "inline-block" : "none";
  el("espLogBox").style.display = connected ? "block" : "none";
}

el("serialBtn").addEventListener("click", async () => {
  if (espConnected) {
    await fetch("/api/serial/disconnect", { method: "POST" });
    updateEspUi(false, "");
    return;
  }
  el("serialBtn").textContent = "Connecting...";
  try {
    const res = await fetch("/api/serial/connect", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({}),
    });
    const data = await res.json();
    if (data.ok) {
      updateEspUi(true, data.port);
      setTimeout(syncAllConfigToEsp, 350);
    } else {
      updateEspUi(false, "");
      alert("Could not connect to ESP32 serial: " + (data.detail || "No port found"));
    }
  } catch (err) {
    updateEspUi(false, "");
    alert("Local USB bridge (studio/server.py) is not running. In hosted demo mode, use keyboard or a browser gamepad!");
  }
});

el("saveEspBtn").addEventListener("click", async () => {
  if (!espConnected) return;
  syncAllConfigToEsp();
  await new Promise((r) => setTimeout(r, 80));
  await sendEspLines(["SAVE"]);
  el("saveEspBtn").textContent = "Saved to NVS!";
  setTimeout(() => (el("saveEspBtn").textContent = "Save to ESP32"), 1600);
});

// --- Keyboard Quick-Drive Controls (Auto-unlocks Web Audio on first press!) ---
const KBD_CHIP_MAP = {
  enter: "kbd_enter",
  w: "kbd_w",
  arrowup: "kbd_w",
  s: "kbd_s",
  arrowdown: "kbd_s",
  a: "kbd_a",
  arrowleft: "kbd_a",
  d: "kbd_d",
  arrowright: "kbd_d",
  " ": "kbd_space",
  e: "kbd_e",
  q: "kbd_q",
  m: "kbd_m",
  f: "kbd_f",
};

function normalizeDriveKey(rawKey) {
  const k = rawKey.toLowerCase();
  if (k === "arrowup") return "w";
  if (k === "arrowdown") return "s";
  if (k === "arrowleft") return "a";
  if (k === "arrowright") return "d";
  return k;
}

function updateKbdChips() {
  const activeIds = new Set();
  keyDown.forEach((k) => {
    const id = KBD_CHIP_MAP[k];
    if (id) activeIds.add(id);
  });
  Object.values(KBD_CHIP_MAP).forEach((id) => {
    el(id)?.classList.toggle("active", activeIds.has(id));
  });
}

async function triggerKeyAction(k) {
  const now = performance.now();
  if (!audioRunning && (k === "enter" || k === "w" || k === "e" || k === "q" || k === " " || k === "m" || k === "f")) {
    await ensureAudioStarted();
  }
  if (k === "w" && !sim.running && !sim.cranking) {
    sim.startCrank(now, currentCrankMs());
    sendEspLines(["CMD crank"]);
  }
  if (k === "e") { sim.shiftGear(1, now); sendEspLines(["CMD shift+"]); }
  if (k === "q") { sim.shiftGear(-1, now); sendEspLines(["CMD shift-"]); }
  if (k === "enter") { sim.toggleIgnition(now, currentCrankMs()); sendEspLines(["CMD ign"]); }
  if (k === "m") { sim.toggleManualMode(now); sendEspLines(["CMD mode"]); }
}

window.addEventListener("keydown", (e) => {
  if (e.target.tagName === "INPUT" || e.target.tagName === "SELECT" || e.target.tagName === "TEXTAREA") return;
  const raw = e.key.toLowerCase();
  if (raw === " " || raw.startsWith("arrow")) e.preventDefault();
  const k = normalizeDriveKey(raw);
  if (!keyDown.has(k)) {
    triggerKeyAction(k);
  }
  keyDown.add(k);
  updateKbdChips();
});

window.addEventListener("keyup", (e) => {
  const k = normalizeDriveKey(e.key);
  keyDown.delete(k);
  updateKbdChips();
});

window.addEventListener("blur", () => {
  keyDown.clear();
  updateKbdChips();
});

// Make keyboard chips clickable/holdable with mouse or touch as well
document.querySelectorAll("[data-click-key]").forEach((chip) => {
  chip.addEventListener("click", () => {
    const k = chip.dataset.clickKey;
    triggerKeyAction(k);
    chip.classList.add("active");
    setTimeout(() => chip.classList.remove("active"), 160);
  });
});
document.querySelectorAll("[data-hold-key]").forEach((chip) => {
  const k = chip.dataset.holdKey;
  chip.addEventListener("pointerdown", () => {
    triggerKeyAction(k);
    keyDown.add(k);
    updateKbdChips();
  });
  const release = () => {
    if (keyDown.delete(k)) updateKbdChips();
  };
  window.addEventListener("pointerup", release);
  window.addEventListener("pointercancel", release);
});

// --- Oyun Kolu Okuma ---
function readTriggers(gp) {
  let rt = gp.buttons[7]?.value || 0;
  let lt = gp.buttons[6]?.value || 0;
  const ax = gp.axes || [];

  const mode = triggerSource;
  const axNorm = (idx) => (ax[idx] !== undefined ? clamp((ax[idx] + 1) / 2, 0, 1) : 0);

  if (mode === "axes25") {
    rt = axNorm(5);
    lt = axNorm(2);
  } else if (mode === "axes45") {
    rt = axNorm(5);
    lt = axNorm(4);
  } else if (mode === "auto" && gp.mapping !== "standard") {
    // Bazi Linux xpad / HID suruculerinde tetikler axes[5] / axes[2] veya axes[4] olur
    if (ax.length >= 6 && (ax[5] < -0.5 || ax[2] < -0.5)) {
      rt = axNorm(5);
      lt = axNorm(2);
    }
  }
  return { rt, lt };
}

let autoStartedOnPad = false;
function pollGamepad(nowMs) {
  const pads = navigator.getGamepads ? navigator.getGamepads() : [];
  let gp = null;
  for (const p of pads) {
    if (p && p.connected) { gp = p; break; }
  }

  const badge = el("padBadge");
  if (!gp) {
    badge.className = "badge warn";
    badge.textContent = "Keyboard Active (or press a gamepad button)";
    return {
      steerRaw: (keyDown.has("d") ? 1 : 0) - (keyDown.has("a") ? 1 : 0),
      throttleRaw: Math.max(keyDown.has("w") ? 1 : 0, mouseThrottle),
      clutchRaw: keyDown.has(" ") ? 1 : 0,
      brakeRaw: keyDown.has("s") ? 1 : 0,
      emergStop: keyDown.has("b"),
      manualMist: keyDown.has("f"),
    };
  }

  badge.className = "badge live";
  badge.textContent = `Gamepad: ${gp.id.slice(0, 34)}`;
  if (!autoStartedOnPad) {
    autoStartedOnPad = true;
    if (sim.manualMode && !sim.running && !sim.cranking) sim.startCrank(nowMs, currentCrankMs());
  }

  // Ogrenme modu
  if (learningAction) {
    for (let i = 0; i < gp.buttons.length; i++) {
      if (gp.buttons[i].pressed && !prevBtnStates[`learn_${i}`]) {
        state.bindings[learningAction].btn = i;
        state.bindings[learningAction].hint = `Btn ${i}`;
        el(`bcode_${learningAction}`).textContent = `Btn ${i}`;
        el(`bmap_${learningAction}`).classList.remove("learning");
        learningAction = null;
        saveState();
        break;
      }
      prevBtnStates[`learn_${i}`] = gp.buttons[i].pressed;
    }
  }

  // Tuş durumları ve kenar tetikleri
  const pressedList = [];
  gp.buttons.forEach((b, idx) => {
    if (b.pressed || b.value > 0.25) pressedList.push(`B${idx}(${b.value.toFixed(1)})`);
  });

  Object.entries(state.bindings).forEach(([action, info]) => {
    const isDown = Boolean(gp.buttons[info.btn]?.pressed);
    const wasDown = Boolean(prevBtnStates[action]);
    el(`bmap_${action}`)?.classList.toggle("active", isDown);

    if (isDown && !wasDown) {
      if (action === "shiftUp") { sim.shiftGear(1, nowMs); sendEspLines(["CMD shift+"]); }
      else if (action === "shiftDown") { sim.shiftGear(-1, nowMs); sendEspLines(["CMD shift-"]); }
      else if (action === "ignition") { sim.toggleIgnition(nowMs, currentCrankMs()); sendEspLines(["CMD ign"]); }
      else if (action === "toggleMode") { sim.toggleManualMode(nowMs); sendEspLines(["CMD mode"]); }
      else if (action === "toggleAutoMist") {
        sim.autoMistEnabled = !sim.autoMistEnabled;
        sim.lastEvent = `Auto-Smoke ${sim.autoMistEnabled ? "ON" : "OFF"}`;
        sendEspLines([sim.autoMistEnabled ? "CMD automist1" : "CMD automist0"]);
      } else if (action === "centerReset") {
        sim.cfg.steerCenterUs = 1600;
        refreshAllSliders();
        queueEspSet("steerCenterUs", 1600);
        sim.lastEvent = "Center Trim -> 1600 µs";
      }
    }
    prevBtnStates[action] = isDown;
  });

  // D-Pad hiz tavani & trim kisayollari (standart 12..15)
  const dpUp = gp.buttons[12]?.pressed;
  const dpDn = gp.buttons[13]?.pressed;
  const dpLt = gp.buttons[14]?.pressed;
  const dpRt = gp.buttons[15]?.pressed;
  if (dpUp && !prevBtnStates.dpUp) { sim.cfg.speedCapPct = clamp(sim.cfg.speedCapPct + 15, 45, 75); refreshAllSliders(); saveState(); queueEspSet("speedCapPct", sim.cfg.speedCapPct); }
  if (dpDn && !prevBtnStates.dpDn) { sim.cfg.speedCapPct = clamp(sim.cfg.speedCapPct - 15, 45, 75); refreshAllSliders(); saveState(); queueEspSet("speedCapPct", sim.cfg.speedCapPct); }
  if (dpLt && !prevBtnStates.dpLt) { sim.cfg.steerCenterUs = clamp(sim.cfg.steerCenterUs + 5, 1500, 1700); refreshAllSliders(); saveState(); queueEspSet("steerCenterUs", sim.cfg.steerCenterUs); }
  if (dpRt && !prevBtnStates.dpRt) { sim.cfg.steerCenterUs = clamp(sim.cfg.steerCenterUs - 5, 1500, 1700); refreshAllSliders(); saveState(); queueEspSet("steerCenterUs", sim.cfg.steerCenterUs); }
  prevBtnStates.dpUp = dpUp; prevBtnStates.dpDn = dpDn; prevBtnStates.dpLt = dpLt; prevBtnStates.dpRt = dpRt;

  const { rt, lt } = readTriggers(gp);
  const ry = -(gp.axes[3] ?? 0); // yukari itis = +
  const stickGas = ry > 0 ? ry : 0;
  const stickBrk = ry < 0 ? -ry : 0;

  const axesStr = (gp.axes || []).slice(0, 6).map((a, i) => `A${i}:${a.toFixed(2)}`).join(" ");
  el("rawGamepadBox").textContent = `Map:${gp.mapping || "raw"} | Pressed: [${pressedList.join(" ") || "-"}] | ${axesStr}`;

  return {
    steerRaw: gp.axes[0] ?? 0,
    throttleRaw: Math.max(rt, stickGas, mouseThrottle),
    clutchRaw: sim.manualMode ? lt : 0,
    brakeRaw: sim.manualMode ? stickBrk : Math.max(lt, stickBrk),
    emergStop: Boolean(gp.buttons[state.bindings.emergBrake.btn]?.pressed),
    manualMist: Boolean(gp.buttons[state.bindings.manualMist.btn]?.pressed),
  };
}

// --- Canvas Cizimleri ---
function drawTachometer() {
  const canvas = el("tachoCanvas");
  const ctx = canvas.getContext("2d");
  const w = canvas.width, h = canvas.height;
  const cx = w / 2, cy = h * 0.62, r = 64;
  ctx.clearRect(0, 0, w, h);

  const startAng = Math.PI * 0.78;
  const endAng = Math.PI * 2.22;
  const maxRpm = Math.max(4000, sim.cfg.redlineRpm);

  // Arka yay
  ctx.lineWidth = 10;
  ctx.strokeStyle = "#1e293b";
  ctx.beginPath();
  ctx.arc(cx, cy, r, startAng, endAng);
  ctx.stroke();

  // Kirmizi bolge yayi
  const redFrac = clamp((sim.cfg.revCutRpm - 300) / maxRpm, 0.7, 0.95);
  ctx.strokeStyle = "#ef4444";
  ctx.beginPath();
  ctx.arc(cx, cy, r, startAng + (endAng - startAng) * redFrac, endAng);
  ctx.stroke();

  // Dolu RPM yayi
  const frac = clamp(sim.rpm / maxRpm, 0, 1);
  ctx.strokeStyle = sim.revLimiterCut ? "#ef4444" : "#38bdf8";
  ctx.beginPath();
  ctx.arc(cx, cy, r, startAng, startAng + (endAng - startAng) * frac);
  ctx.stroke();

  // Ibre
  const ang = startAng + (endAng - startAng) * frac;
  ctx.strokeStyle = "#f8fafc";
  ctx.lineWidth = 3;
  ctx.beginPath();
  ctx.moveTo(cx, cy);
  ctx.lineTo(cx + Math.cos(ang) * (r - 8), cy + Math.sin(ang) * (r - 8));
  ctx.stroke();

  ctx.fillStyle = "#94a3b8";
  ctx.font = "10px system-ui";
  ctx.textAlign = "center";
  ctx.fillText(`0`, cx - 44, cy + 36);
  ctx.fillText(`${(maxRpm / 1000).toFixed(1)}k`, cx + 44, cy + 36);
}

function drawCurveCanvas() {
  const canvas = el("curveCanvas");
  const ctx = canvas.getContext("2d");
  const w = canvas.width, h = canvas.height;
  ctx.clearRect(0, 0, w, h);

  // Grid + orta cizgiler
  ctx.strokeStyle = "#1e293b";
  ctx.lineWidth = 1;
  ctx.beginPath();
  ctx.moveTo(w / 2, 0); ctx.lineTo(w / 2, h);
  ctx.moveTo(0, h / 2); ctx.lineTo(w, h / 2);
  ctx.stroke();

  // Olu bolge seridi
  const dzPx = sim.cfg.steerDeadzone * (w / 2);
  ctx.fillStyle = "rgba(245, 158, 11, 0.14)";
  ctx.fillRect(w / 2 - dzPx, 0, dzPx * 2, h);

  // Hassasiyet egrisi
  ctx.strokeStyle = "#38bdf8";
  ctx.lineWidth = 2;
  ctx.beginPath();
  for (let px = 0; px <= w; px += 2) {
    const raw = (px / w) * 2 - 1;
    const out = applyDeadzoneAndExpo(raw, sim.cfg.steerDeadzone, sim.cfg.steerExpo, true);
    const py = h / 2 - out * (h / 2 - 6);
    if (px === 0) ctx.moveTo(px, py);
    else ctx.lineTo(px, py);
  }
  ctx.stroke();

  // Canli nokta
  const dotX = (lastRawInputs.steerRaw + 1) * (w / 2);
  const dotY = h / 2 - sim.steerOut * (h / 2 - 6);
  ctx.fillStyle = "#22c55e";
  ctx.beginPath();
  ctx.arc(dotX, dotY, 4.5, 0, Math.PI * 2);
  ctx.fill();
}

function drawScope() {
  const canvas = el("scopeCanvas");
  const ctx = canvas.getContext("2d");
  const w = canvas.width, h = canvas.height;
  ctx.clearRect(0, 0, w, h);

  ctx.strokeStyle = "#1e293b";
  ctx.beginPath();
  ctx.moveTo(0, h / 2); ctx.lineTo(w, h / 2);
  ctx.stroke();

  ctx.strokeStyle = scopePeak > 0.78 ? "#ef4444" : "#38bdf8";
  ctx.lineWidth = 2;
  ctx.beginPath();
  for (let i = 0; i < scopeSamples.length; i++) {
    const x = (i / (scopeSamples.length - 1)) * w;
    const y = h / 2 - clamp(scopeSamples[i], -0.95, 0.95) * (h * 0.45);
    if (i === 0) ctx.moveTo(x, y);
    else ctx.lineTo(x, y);
  }
  ctx.stroke();
  el("peakLabel").textContent = `Peak: ${Math.round(scopePeak * 100)}%${scopePeak > 0.78 ? " (HIGH!)" : ""}`;
}

let lastRawInputs = { steerRaw: 0, throttleRaw: 0, clutchRaw: 0, brakeRaw: 0 };
let lastFrameMs = performance.now();

function loop(nowMs) {
  const dt = Math.min(0.05, (nowMs - lastFrameMs) / 1000);
  lastFrameMs = nowMs;

  lastRawInputs = pollGamepad(nowMs);
  sim.tick(dt, lastRawInputs, nowMs);

  // AudioWorklet guncelle
  if (workletNode && audioRunning) {
    workletNode.port.postMessage({
      soundEngine,
      rpm: sim.rpm,
      throttle: sim.throttle,
      boost: sim.boost,
      wheelSpeed: sim.wheelSpeed,
      gear: sim.gear,
      running: sim.running,
      cranking: sim.cranking,
      revCut: sim.revLimiterCut,
      inStall: nowMs < sim.stallUntil,
      inShutdown: nowMs < sim.shutdownUntil,
      shutdownT: nowMs < sim.shutdownUntil
        ? Math.max(0, Math.min(1, (nowMs - sim.shutdownStart) / Math.max(1, sim.shutdownUntil - sim.shutdownStart)))
        : 0,
      inShift: nowMs < sim.gearShiftUntil,
      inOverrun: nowMs < sim.overrunUntil,
      inBlowOff: nowMs < sim.blowOffUntil,
      redlineRpm: sim.cfg.redlineRpm,
      dieselClatter: sim.cfg.dieselClatter,
      bassWeight: sim.cfg.bassWeight,
      exhaustRasp: sim.cfg.exhaustRasp,
      turboLevel: sim.cfg.turboLevel,
      gearWhine: sim.cfg.gearWhine,
      reverseBeep: sim.cfg.reverseBeep,
      reverseBeepLevel: sim.cfg.reverseBeepLevel,
      hpfCutoffHz: sim.cfg.hpfCutoffHz,
      lpfCutoffHz: sim.cfg.lpfCutoffHz,
      masterGain: sim.cfg.masterGain,
    });
  }

  // Cockpit & Analog bars
  el("gearText").textContent = sim.gearLabel();
  el("modeLabel").textContent = sim.manualMode ? "MANUAL GEARBOX" : "AUTOMATIC MODE";
  el("modeLabel").className = `badge ${sim.manualMode ? "live" : "warn"}`;
  el("rpmText").textContent = `${Math.round(sim.rpm)} RPM`;
  el("pwmText").textContent = `Motor PWM: ${sim.outMotorPct}% | Boost: ${Math.round(sim.boost * 100)}%`;
  el("eventBadge").textContent = sim.lastEvent;

  el("chipRun").textContent = sim.cranking ? "CRANKING" : sim.running ? "RUNNING" : "OFF / STALLED";
  el("chipRun").className = `badge ${sim.cranking ? "warn" : sim.running ? "live" : "danger"}`;
  el("chipCut").className = `badge ${sim.revLimiterCut ? "danger" : ""}`;
  el("chipMist").className = `badge ${sim.mistActive ? "live" : ""}`;

  el("boostBar").style.width = `${Math.round(sim.boost * 100)}%`;
  el("boostVal").textContent = `${Math.round(sim.boost * 100)}%`;

  // Steering bar & deadzone
  el("steerUsLabel").textContent = `${sim.steerUs} µs`;
  el("steerPctVal").textContent = `${Math.round(sim.steerOut * 100)}% (Raw ${Math.round(lastRawInputs.steerRaw * 100)}%)`;
  const dzHalfPct = sim.cfg.steerDeadzone * 50;
  el("steerDzBand").style.left = `${50 - dzHalfPct}%`;
  el("steerDzBand").style.width = `${dzHalfPct * 2}%`;
  el("steerRawDot").style.left = `${(lastRawInputs.steerRaw + 1) * 50}%`;
  el("steerOutDot").style.left = `${(sim.steerOut + 1) * 50}%`;

  // Throttle / Clutch / Brake bars
  el("thrBar").style.width = `${Math.round(sim.throttle * 100)}%`;
  el("thrRawTick").style.left = `${Math.round(lastRawInputs.throttleRaw * 100)}%`;
  el("thrVal").textContent = `${Math.round(sim.throttle * 100)}% (Raw ${Math.round(lastRawInputs.throttleRaw * 100)}%)`;

  el("cltBar").style.width = `${Math.round(sim.clutch * 100)}%`;
  el("cltRawTick").style.left = `${Math.round(lastRawInputs.clutchRaw * 100)}%`;
  el("cltVal").textContent = `${Math.round(sim.clutch * 100)}%`;
  el("engageVal").textContent = `${Math.round(sim.clutchEngage * 100)}%`;
  el("cltBiteZone").style.left = `${Math.round(sim.cfg.clutchBiteStart * 100)}%`;
  el("cltBiteZone").style.width = `${Math.round((sim.cfg.clutchBiteEnd - sim.cfg.clutchBiteStart) * 100)}%`;

  el("brkBar").style.width = `${Math.round(sim.brake * 100)}%`;
  el("brkVal").textContent = `${Math.round(sim.brake * 100)}%`;

  drawTachometer();
  drawCurveCanvas();
  drawScope();

  // ESP32 USB Seri canli akis (~25 Hz) ve log guncelleme
  if (espConnected && !liveCmdInFlight && nowMs - lastSerialSendMs >= 40) {
    lastSerialSendMs = nowMs;
    liveCmdInFlight = true;
    const drv = el("chkLiveDrive")?.checked ? 1 : 0;
    const line = `LIVE ${drv} ${lastRawInputs.steerRaw.toFixed(3)} ${lastRawInputs.throttleRaw.toFixed(3)} ${lastRawInputs.clutchRaw.toFixed(3)} ${lastRawInputs.brakeRaw.toFixed(3)} ${lastRawInputs.emergStop ? 1 : 0} ${lastRawInputs.manualMist ? 1 : 0}`;
    fetch("/api/serial/cmd", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ lines: [line] }),
    })
      .then((r) => { if (!r.ok) updateEspUi(false, ""); })
      .catch(() => {})
      .finally(() => { liveCmdInFlight = false; });
  }
  if (espConnected && nowMs - lastStatusPollMs >= 900) {
    lastStatusPollMs = nowMs;
    fetch("/api/serial/status")
      .then((r) => r.json())
      .then((st) => {
        if (!st.connected) updateEspUi(false, "");
        else el("espLogBox").textContent = "ESP32 Log: " + (st.logs.slice(-4).join(" | ") || "-");
      })
      .catch(() => {});
  }

  requestAnimationFrame(loop);
}

fetch("/api/serial/status")
  .then((r) => r.json())
  .then((st) => { if (st.connected) updateEspUi(true, st.port); })
  .catch(() => {});

buildSliders("audioTab", AUDIO_SLIDERS);
buildSliders("controlTab", CONTROL_SLIDERS);
buildSliders("gearTab", GEAR_SLIDERS);
buildExtraControls();
buildButtonMapUI();
drawCurveCanvas();
requestAnimationFrame(loop);
