# ESP32 Diesel RC Car

[![GitHub Pages Studio](https://img.shields.io/badge/Live%20Demo-Engine%20Sound%20Studio-0284c7?logo=githubpages)](https://g210101021.github.io/ESP32-rc-car/)
[![Platform](https://img.shields.io/badge/MCU-ESP32%20DevKit%20V4-e7352c?logo=espressif)](firmware/rc_araba/)
[![Framework](https://img.shields.io/badge/Build-PlatformIO%20%2B%20Bluepad32-ff7f00?logo=platformio)](firmware/rc_araba/platformio.ini)
[![License: MIT](https://img.shields.io/badge/License-MIT-22c55e.svg)](LICENSE)

A toy SUV RC chassis rebuilt from the ground up into a **2S Li-Ion, ESP32-powered proportional RC vehicle** featuring a **real-time 7-band PSOLA diesel engine synthesizer**, **sensorless Back-EMF closed-loop 1st-gear torque PID**, **ultrasonic piezo exhaust smoke**, **custom raw Bluetooth HID gamepad decoding**, **3D-printable steering & electronics CAD**, and an **interactive Web AudioWorklet tuning studio**.

> **Try the Engine Sound Studio live in your browser (no hardware needed):**
> **[https://g210101021.github.io/ESP32-rc-car/](https://g210101021.github.io/ESP32-rc-car/)**
> *(Supports keyboard, on-screen sliders, and plugged-in USB/Bluetooth gamepads via the Web Gamepad API.)*

---

## Highlights

- **Real-Time Diesel Engine Audio (`78.125 kHz` PWM + `16 kHz` ISR):**
  - Custom **Mini-NFS `v9` PSOLA** 7-band multi-RPM diesel engine sample bank (`148.85 KB` stored in ESP32 internal Flash — no external DAC required).
  - Drives a `PAM8610` Class-D amplifier through a simple RC low-pass filter (`330 Ω + 0.1 µF`) and `10 kΩ` trimpot.
  - Fully table-driven inner audio loop (zero `sinf`/`cosf`/`powf`/`fmodf` calls per sample, ~12% CPU load) plus wavetable horn and simulated clutch/multi-gear physics.
  - Optional secondary `DFPlayer Mini` (`UART2`) channel for independent MP3 radio / auxiliary effects.
- **Sensorless Back-EMF Closed-Loop Speed/Torque PID:**
  - 6-resistor differential offset divider (`33k / 33k(3V3) / 15k` × 2) feeding `GPIO 35` & `GPIO 39 (VN)`.
  - Samples rear brushed DC motor back-EMF during a `1.15 ms` `Coast` window at `50 Hz`, delivering smooth **low-speed, high-torque 1st-gear crawling** (`12%–85%` dynamic duty) without an optical/magnetic wheel encoder.
- **Proportional Piezo Ultrasonic Exhaust Smoke:**
  - Drives a salvaged 3-pin step-up autotransformer + piezo mist disk on `DRV8833` Channel B using **180° inverted dual-phase push-pull PWM (`100–120 kHz`, `0V DC` offset, ~460 ns dead-time)**.
  - `25 Hz` proportional burst modulation (`22% → 100%` density coupled to throttle/load) with a cumulative `45 s` dry-run safety lockout.
- **Bluetooth Gamepad + Custom Raw HID Parser + Wi-Fi Fallback:**
  - Powered by `Bluepad32` with a custom raw BLE HID report decoder (`BIGBIG WON Rainbow 2 SE`: full `0..1023` analog `RT`/`LT` triggers, dual sticks, D-Pad, and 17 NVS-mappable buttons).
  - Hold `BOOT` (`GPIO 0`) on startup for a built-in Wi-Fi AP driving fallback (`SSID: RC-Araba`).
- **Interactive Web Tuning Studio (`studio/`):**
  - Browser-based `AudioWorklet` engine simulator matching the ESP32 physics (`engine-physics.js`).
  - Optional local Python USB-Serial bridge (`studio/server.py`) for real-time parameter tuning, live drive telemetry, NVS persistence, and interactive gamepad button/axis learning (`gamepad_map.html`).
- **3D-Printable Mechanical Conversion (`cad/`):**
  - Complete 4-part `MG90S` horizontal proportional steering conversion (v6, `±27°` servo / `±33.6°` wheel sweep, zero clash) and zero-support 2-tier electronics tray in both `.stl` and Bambu Studio BrickLayers `.3mf`.

---

## System Architecture

```text
┌─────────────────────────────┐         USB Serial (optional live tuning)
│  Bluetooth Gamepad (BLE/BT) │        ┌────────────────────────────────┐
│   or Wi-Fi AP Fallback      │        │  Web Studio (AudioWorklet +    │
└──────────────┬──────────────┘        │  Gamepad Mapper + server.py)   │
               │ Bluepad32             └───────────────┬────────────────┘
               ▼                                       │
┌──────────────────────────────────────────────────────▼────────────────┐
│                         ESP32 DevKit V4                               │
│  • Engine Physics & Gear/Clutch Sim   • 17-Key NVS Config Store       │
│  • Mini-NFS v9 PSOLA Audio (16kHz ISR)• Back-EMF PID (50Hz Coast)     │
│  • Dual-Phase Piezo Smoke Controller  • Raw BLE HID Decoder           │
└───┬───────────────┬──────────────────┬──────────────────┬─────────────┘
    │ GPIO 18       │ GPIO 26/27       │ GPIO 25/32       │ GPIO 23
    │ (50Hz PWM)    │ (20kHz SlowDec)  │ (110kHz PushPull)│ (78.125kHz PWM)
    ▼               ▼                  ▼                  ▼
┌────────┐   ┌──────────────┐   ┌──────────────┐   ┌──────────────┐
│ MG90S  │   │ DRV8833 Ch A │   │ DRV8833 Ch B │   │ RC Filter +  │
│ Servo  │   │ Rear 130 DC  │   │ Autotransf.  │   │ PAM8610 Amp  │
└────────┘   └──────┬───────┘   │ + Piezo Disk │   │ + 4Ω Speaker │
                    │           └──────────────┘   └──────────────┘
                    ▼ (6-resistor differential divider)
               GPIO 35 / GPIO 39 (Back-EMF Feedback)
```

---

## Repository Layout

| Directory | Contents |
| :--- | :--- |
| [`firmware/rc_araba/`](firmware/rc_araba/) | Main ESP32 PlatformIO firmware (Bluepad32, PSOLA diesel audio, Back-EMF PID, piezo exhaust, NVS config) |
| [`firmware/rc_araba_test/`](firmware/rc_araba_test/) | Standalone hardware bench-test firmware for verifying servo, motor, and power stages |
| [`studio/`](studio/) | Web AudioWorklet Engine & Control Studio (`index.html`), live Gamepad NVS learner (`gamepad_map.html`), PSOLA audio banks (`assets/`), and USB serial bridge (`server.py`) |
| [`cad/`](cad/) | 3D-printable steering assembly (v6) and zero-support electronics platform (`.stl` & `.3mf`), plus [print guide](cad/README.md) |
| [`docs/`](docs/) | [Wiring, Power & Pinout Guide](docs/wiring_and_power.md), perfboard bus map, and audio architecture research |

---

## Hardware Bill of Materials (BOM)

- **MCU:** ESP32 DevKit V4
- **Battery & Power:** 2× 18650 Li-Ion (`2S`, 7.4V nominal / 8.4V full), 2S 5A Balanced BMS, 2S 8.4V 2A Type-C charger, `MP1584` fixed 5V 3A buck converter (`+220 µF 25V` decoupling)
- **Motor & Smoke Driver:** `DRV8833` dual H-bridge (`+470 µF 16V` bulk cap), salvaged 3-pin step-up autotransformer + `2 × 4.7 Ω` series resistors + ultrasonic piezo mist disk
- **Steering:** `TowerPro MG90S` metal-gear micro servo + 4-part PLA steering bracket (`cad/stl/`)
- **Audio:** `PAM8610` Class-D amplifier, `4 Ω 2W` speaker, `330 Ω` + `0.1 µF` + `10 kΩ` trimpot (`W103`) + `15 kΩ` input stage, optional `DFPlayer Mini`
- **Back-EMF Sensing:** `4 × 33 kΩ` + `2 × 15 kΩ` resistors (`GPIO 35` & `GPIO 39`)

Full pin assignments and schematics are documented in [`docs/wiring_and_power.md`](docs/wiring_and_power.md).

---

## Quick Start

### 1. Build & Flash ESP32 Firmware (PlatformIO)

```bash
cd firmware/rc_araba
pio run -t upload
pio device monitor -b 115200
```

> **Note on Bluepad32:** `platformio.ini` references the Bluepad32 Arduino-ESP32 package. If you maintain a local Bluepad32 core checkout, you can switch `framework-arduinoespressif32` to `symlink:///path/to/bluepad32-core`.

### 2. Run the Live Tuning Studio Locally (with USB Serial Bridge)

```bash
pip install pyserial
python3 studio/server.py
```

Then open `http://127.0.0.1:8765` in Chromium/Firefox to synthesize engine audio, map gamepad buttons/axes to NVS, and push live tuning parameters over USB serial.

### 3. Try Without Hardware

Open the hosted **[Engine Sound Studio](https://g210101021.github.io/ESP32-rc-car/)** directly in any modern browser.

---

## License

Released under the [MIT License](LICENSE).
