#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>

// Donanım Pinleri (ESP32 DevKit V4)
static constexpr uint8_t PIN_SERVO = 18;   // MG90S Turuncu (Sinyal PWM)
static constexpr uint8_t PIN_IN1   = 26;   // DRV8833 IN1
static constexpr uint8_t PIN_IN2   = 27;   // DRV8833 IN2
static constexpr uint8_t PIN_LED   = 2;    // Dahili mavi durum LED'i
static constexpr uint8_t PIN_BOOT  = 0;    // Fiziksel BOOT tuşu (opsiyonel merkez testi)

// LEDC Kanalları: Kanal 0 -> Timer 0 (50Hz), Kanal 2 & 3 -> Timer 1 (20kHz)
static constexpr uint8_t CH_SERVO  = 0;
static constexpr uint8_t CH_IN1    = 2;
static constexpr uint8_t CH_IN2    = 3;

static constexpr uint32_t SERVO_FREQ_HZ = 50;
static constexpr uint8_t  SERVO_RES_BIT = 16;
static constexpr uint16_t SERVO_MIN_US  = 900;
static constexpr uint16_t SERVO_MAX_US  = 2100;

static constexpr uint32_t MOTOR_FREQ_HZ = 20000;
static constexpr uint8_t  MOTOR_RES_BIT = 10;
static constexpr uint16_t MOTOR_MAX_DUTY = (1u << MOTOR_RES_BIT) - 1u;
static constexpr int      MOTOR_CAP_PCT  = 75;  // 8.4V 2S üzerinde 130 motor koruması
static constexpr uint32_t MOTOR_DEADMAN_MS = 1800;

static WebServer server(80);

static bool     servoEnabled   = false;
static uint16_t servoTargetUs  = 1500;
static int      motorPct       = 0;      // -75 .. +75
static uint32_t lastMotorCmdMs = 0;
static bool     lastBootState  = true;

static void applyServo() {
    if (!servoEnabled) {
        ledcWrite(CH_SERVO, 0);
        return;
    }
    uint16_t us = constrain(servoTargetUs, SERVO_MIN_US, SERVO_MAX_US);
    // 50 Hz periyot = 20000 us, 16-bit = 65536
    uint32_t duty = (static_cast<uint32_t>(us) * 65536UL) / 20000UL;
    ledcWrite(CH_SERVO, duty);
}

static void applyMotor(int pct) {
    motorPct = constrain(pct, -MOTOR_CAP_PCT, MOTOR_CAP_PCT);
    lastMotorCmdMs = millis();
    if (motorPct == 0) {
        // Coast (serbest bırak — dişli ve geri EMK dostu)
        ledcWrite(CH_IN1, 0);
        ledcWrite(CH_IN2, 0);
        return;
    }
    uint32_t duty = (static_cast<uint32_t>(abs(motorPct)) * MOTOR_MAX_DUTY) / 100UL;
    if (motorPct > 0) {
        ledcWrite(CH_IN1, duty);
        ledcWrite(CH_IN2, 0);
    } else {
        ledcWrite(CH_IN1, 0);
        ledcWrite(CH_IN2, duty);
    }
}

static String buildStatusJson() {
    String s = "{";
    s += "\"servoEnabled\":" + String(servoEnabled ? "true" : "false") + ",";
    s += "\"us\":" + String(servoTargetUs) + ",";
    s += "\"motor\":" + String(motorPct);
    s += "}";
    return s;
}

static const char INDEX_HTML[] PROGMEM = R"HTML(<!doctype html>
<html lang="tr">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
<title>RC Araba Faz 2 Testi</title>
<style>
  body{font-family:system-ui,sans-serif;background:#111827;color:#f3f4f6;margin:0;padding:16px}
  .card{background:#1f2937;border-radius:12px;padding:14px;margin-bottom:14px}
  h2{margin:0 0 10px;font-size:18px;color:#60a5fa}
  .row{display:flex;gap:8px;flex-wrap:wrap;margin:10px 0}
  button{flex:1;min-width:72px;padding:12px 8px;border:0;border-radius:10px;font-size:15px;font-weight:600;color:#fff;background:#374151;touch-action:manipulation}
  button:active{opacity:.75}
  .pri{background:#2563eb}.ok{background:#059669}.warn{background:#d97706}.stop{background:#dc2626}
  input[type=range]{width:100%;height:34px}
  .val{font-size:20px;font-weight:700;color:#34d399}
  small{color:#9ca3af;display:block;line-height:1.4}
</style>
</head>
<body>
<div class="card">
  <h2>1. Direksiyon Servosu (GPIO 18)</h2>
  <div class="row">
    <button id="srvBtn" class="pri" onclick="toggleServo()">Servoyu Ac (1500 us)</button>
  </div>
  <div>Aci Sinyali: <span id="usVal" class="val">1500</span> us <small id="srvStat">(Durum: KAPALI — once tekerleri havaya alip acin)</small></div>
  <input id="srvRng" type="range" min="1100" max="1900" step="10" value="1500" oninput="setUs(this.value)">
  <div class="row">
    <button onclick="setUs(1230)">Sol (-24&deg;)</button>
    <button class="ok" onclick="setUs(1500)">Orta</button>
    <button onclick="setUs(1770)">Sag (+24&deg;)</button>
  </div>
  <div class="row">
    <button onclick="stepUs(-50)">-50 us</button>
    <button onclick="stepUs(-10)">-10 us</button>
    <button onclick="stepUs(10)">+10 us</button>
    <button onclick="stepUs(50)">+50 us</button>
  </div>
</div>

<div class="card">
  <h2>2. Arka Motor DRV8833 (GPIO 26 / 27)</h2>
  <div>Test Gucu: <span id="pwrVal" class="val">40</span>% <small>(Emniyet: parmagini cekince aninda durur, maks %75)</small></div>
  <input id="pwrRng" type="range" min="20" max="75" step="5" value="40" oninput="document.getElementById('pwrVal').textContent=this.value">
  <div class="row">
    <button class="ok"
      onpointerdown="holdMotor(1)" onpointerup="stopMotor()" onpointercancel="stopMotor()" onpointerleave="stopMotor()">
      ILERI (Basili Tut)
    </button>
    <button class="warn"
      onpointerdown="holdMotor(-1)" onpointerup="stopMotor()" onpointercancel="stopMotor()" onpointerleave="stopMotor()">
      GERI (Basili Tut)
    </button>
  </div>
  <div class="row">
    <button class="stop" onclick="stopMotor()">ACIL DUR</button>
  </div>
  <small>Not: Ileri basinca geri giderse sorun degil, Faz 3 kodunda yonu tek satirda ceviririz.</small>
</div>

<script>
let srvOn = false;
let curUs = 1500;
let mTimer = null;

function refreshUi(d){
  srvOn = d.servoEnabled;
  curUs = d.us;
  document.getElementById('usVal').textContent = curUs;
  document.getElementById('srvRng').value = curUs;
  const b = document.getElementById('srvBtn');
  const st = document.getElementById('srvStat');
  if(srvOn){
    b.textContent = 'Servoyu Kapat (Bosa Al)';
    b.className = 'stop';
    st.textContent = '(Durum: AKTIF)';
  } else {
    b.textContent = 'Servoyu Ac (1500 us)';
    b.className = 'pri';
    st.textContent = '(Durum: KAPALI)';
  }
}

async function api(url){
  try {
    const r = await fetch(url);
    const d = await r.json();
    refreshUi(d);
  } catch(e){}
}

function toggleServo(){
  api('/servo?enable=' + (srvOn ? 0 : 1) + '&us=' + curUs);
}
function setUs(v){
  curUs = parseInt(v, 10);
  document.getElementById('usVal').textContent = curUs;
  api('/servo?enable=1&us=' + curUs);
}
function stepUs(dv){
  setUs(Math.max(900, Math.min(2100, curUs + dv)));
}
function sendMotor(val){
  fetch('/motor?pct=' + val).catch(()=>{});
}
function holdMotor(dir){
  stopMotor();
  const p = dir * parseInt(document.getElementById('pwrRng').value, 10);
  sendMotor(p);
  mTimer = setInterval(()=>sendMotor(p), 500);
}
function stopMotor(){
  if(mTimer){ clearInterval(mTimer); mTimer = null; }
  sendMotor(0);
}
api('/status');
</script>
</body>
</html>
)HTML";

static void handleRoot() {
    server.send_P(200, "text/html; charset=utf-8", INDEX_HTML);
}

static void handleStatus() {
    server.send(200, "application/json", buildStatusJson());
}

static void handleServo() {
    if (server.hasArg("us")) {
        servoTargetUs = constrain(server.arg("us").toInt(), SERVO_MIN_US, SERVO_MAX_US);
    }
    if (server.hasArg("enable")) {
        servoEnabled = (server.arg("enable").toInt() != 0);
    }
    applyServo();
    Serial.printf("[SERVO] en=%d us=%u\n", servoEnabled, servoTargetUs);
    server.send(200, "application/json", buildStatusJson());
}

static void handleMotor() {
    int pct = server.hasArg("pct") ? server.arg("pct").toInt() : 0;
    applyMotor(pct);
    Serial.printf("[MOTOR] pct=%d\n", motorPct);
    server.send(200, "application/json", buildStatusJson());
}

static void processSerial() {
    if (!Serial.available()) return;
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    if (cmd.startsWith("s ")) {
        servoEnabled = true;
        servoTargetUs = constrain(cmd.substring(2).toInt(), SERVO_MIN_US, SERVO_MAX_US);
        applyServo();
        Serial.printf("OK servo=%u\n", servoTargetUs);
    } else if (cmd == "soff") {
        servoEnabled = false;
        applyServo();
        Serial.println("OK servo OFF");
    } else if (cmd.startsWith("m ")) {
        applyMotor(cmd.substring(2).toInt());
        Serial.printf("OK motor=%d%%\n", motorPct);
    } else if (cmd == "stop") {
        applyMotor(0);
        Serial.println("OK motor STOP");
    }
}

void setup() {
    pinMode(PIN_LED, OUTPUT);
    pinMode(PIN_BOOT, INPUT_PULLUP);
    digitalWrite(PIN_LED, LOW);

    Serial.begin(115200);
    delay(200);
    Serial.println("\n=== RC Araba Faz 2 Donanim Testi ===");

    // Motor güvenli duruşta başlar
    ledcSetup(CH_IN1, MOTOR_FREQ_HZ, MOTOR_RES_BIT);
    ledcAttachPin(PIN_IN1, CH_IN1);
    ledcSetup(CH_IN2, MOTOR_FREQ_HZ, MOTOR_RES_BIT);
    ledcAttachPin(PIN_IN2, CH_IN2);
    applyMotor(0);

    // Servo başlangıçta darbe üretmez (güvenlik)
    ledcSetup(CH_SERVO, SERVO_FREQ_HZ, SERVO_RES_BIT);
    ledcAttachPin(PIN_SERVO, CH_SERVO);
    servoEnabled = false;
    applyServo();

    WiFi.mode(WIFI_AP);
    WiFi.softAP("RC-Araba-Test", "12345678");
    IPAddress ip = WiFi.softAPIP();
    Serial.printf("WiFi AP hazir -> SSID: RC-Araba-Test | Sifre: 12345678 | IP: %s\n", ip.toString().c_str());

    server.on("/", HTTP_GET, handleRoot);
    server.on("/status", HTTP_GET, handleStatus);
    server.on("/servo", HTTP_GET, handleServo);
    server.on("/motor", HTTP_GET, handleMotor);
    server.begin();
}

void loop() {
    server.handleClient();
    processSerial();

    // Dead-man motor koruma (1.8 sn yeni komut gelmezse kes)
    if (motorPct != 0 && (millis() - lastMotorCmdMs) > MOTOR_DEADMAN_MS) {
        applyMotor(0);
        Serial.println("[SAFE] Deadman timeout -> motor DUR");
    }

    // Fiziksel BOOT tusu ile kolay 1500 us merkezleme ac/kapa
    bool bootNow = digitalRead(PIN_BOOT);
    if (lastBootState && !bootNow) {
        delay(25);
        if (!digitalRead(PIN_BOOT)) {
            servoEnabled = !servoEnabled;
            servoTargetUs = 1500;
            applyServo();
            Serial.printf("[BOOT] Servo %s (1500 us)\n", servoEnabled ? "AKTIF" : "KAPALI");
        }
    }
    lastBootState = bootNow;

    // LED kalp atışı (servo aktifse hızlı, kapalıysa yavaş yanıp söner)
    static uint32_t lastBlink = 0;
    uint32_t period = (motorPct != 0) ? 100 : (servoEnabled ? 250 : 900);
    if (millis() - lastBlink >= period) {
        lastBlink = millis();
        digitalWrite(PIN_LED, !digitalRead(PIN_LED));
    }
}
