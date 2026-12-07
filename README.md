# ESP32 Diesel RC Car

[![GitHub Pages Studio](https://img.shields.io/badge/Live%20Demo-Engine%20Sound%20Studio-0284c7?logo=githubpages)](https://g210101021.github.io/ESP32-rc-car/)
[![Platform](https://img.shields.io/badge/MCU-ESP32%20DevKit%20V4-e7352c?logo=espressif)](firmware/rc_araba/)
[![Framework](https://img.shields.io/badge/Build-PlatformIO%20%2B%20Bluepad32-ff7f00?logo=platformio)](firmware/rc_araba/platformio.ini)
[![License: MIT](https://img.shields.io/badge/License-MIT-22c55e.svg)](LICENSE)

> **Vibe-Coded Hobby & Fun Project Disclaimer:**
> This is a **vibe-coded experimental weekend & fun project**, not a polished commercial product. There *will* be quirks, rough edges, and bugs here and there! The whole point of publishing it is to **share fun embedded/mechanics ideas and spark inspiration** for your own RC builds—feel free to borrow parts, remix them, or improve on them.

An inexpensive toy SUV RC car rebuilt from the ground up into a **2S Li-Ion, ESP32-powered proportional RC diesel truck/van** featuring **real-time 7-band PSOLA diesel engine audio**, **sensorless Back-EMF closed-loop 1st-gear torque PID**, **manual gearbox + clutch stall physics**, **ultrasonic piezo exhaust smoke**, **3D-printable steering & electronics CAD**, and an **interactive Web AudioWorklet tuning studio**.

**Try the Engine Sound Studio live in your browser (no hardware needed):**
**[https://g210101021.github.io/ESP32-rc-car/](https://g210101021.github.io/ESP32-rc-car/)**
*(Works with keyboard, on-screen controls, or any USB/Bluetooth gamepad via the Web Gamepad API.)*

---

## Gallery & Driving Demo

| Driving Test (First 7.5 s) | Exterior Shell (Minibus) |
| :---: | :---: |
| <img src="docs/images/driving_demo.gif" alt="ESP32 Diesel RC Car driving test" width="270" /> | <img src="docs/images/minibus_exterior.jpg" alt="Minibus body shell with underglow" width="460" /> |

| Open Chassis (3/4 View) | 2-Tier 3D-Printed Electronics Platform |
| :---: | :---: |
| <img src="docs/images/chassis_3quarter.jpg" alt="Open chassis showing MG90S servo, 2S 18650 pack, BMS, speaker, and 3D-printed steering" width="460" /> | <img src="docs/images/electronics_top.jpg" alt="Top view of 2-tier perforated PLA electronics tray, ESP32, PAM8610 amp, and wiring" width="460" /> |

---

## Table of Contents

1. [System Architecture](#1-system-architecture)
2. [Mechanical Conversion & 3D-Printable CAD](#2-mechanical-conversion--3d-printable-cad)
3. [Power, Drive & Sensorless Back-EMF PID](#3-power-drive--sensorless-back-emf-pid)
4. [Real-Time Diesel Engine Sound Synthesis](#4-real-time-diesel-engine-sound-synthesis)
5. [Manual Gearbox, Clutch, Stall Lurch & Rev Limiter](#5-manual-gearbox-clutch-stall-lurch--rev-limiter)
6. [Dual-Phase Piezo Ultrasonic Exhaust Smoke](#6-dual-phase-piezo-ultrasonic-exhaust-smoke)
7. [Connecting Different Gamepads & Wi-Fi Fallback](#7-connecting-different-gamepads--wi-fi-fallback)
8. [Interactive Web Tuning Studio & NVS Calibration](#8-interactive-web-tuning-studio--nvs-calibration)
9. [Hardware BOM & Quick Start](#9-hardware-bom--quick-start)
10. [Planned / Future Improvements (Roadmap)](#10-planned--future-improvements-roadmap)

---

## 1. System Architecture

```text
┌─────────────────────────────┐         USB Serial (optional live tuning)
│  Bluetooth Gamepad (BLE/BT) │        ┌────────────────────────────────┐
│   or Wi-Fi AP Fallback      │        │  Web Studio (AudioWorklet +    │
└──────────────┬──────────────┘        │  Gamepad Mapper + server.py)   │
               │ Bluepad32             └───────────────┬────────────────┘
               ▼                                       │
┌──────────────────────────────────────────────────────▼────────────────┐
│                         ESP32 DevKit V4                               │
│  • Manual Gearbox / Clutch / Stall Sim • 17-Key NVS Config Store      │
│  • Mini-NFS v9 PSOLA Audio (16kHz ISR) • Back-EMF PID (50Hz Coast)    │
│  • Dual-Phase Piezo Smoke Controller   • Raw BLE HID Decoder          │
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

## 2. Mechanical Conversion & 3D-Printable CAD

The original toy steering used a bang-bang `130` brushed motor, sector gear, and wire centering spring. It was replaced with a **1:1 Blender-modeled, 4-part PLA steering assembly (v6)** driven by a horizontally mounted **TowerPro MG90S** metal-gear micro servo:

- **Zero-Clash Sweep:** `±27°` servo / `±33.6°` front wheel angle with `+5.17 mm` ground clearance under outer kingpin lugs.
- **BrickLayers-Tuned Clearances:** Rounded stadium-capsule tie-rod slots (`4.50 × 6.25 mm`), `Ø5.00 mm` kingpin bearings, `Ø7.40 mm` chassis boss pockets, and `3.0 mm` minimum wall thickness.
- **Zero-Support 2-Tier Electronics Platform:** Single-piece `67.0 × 85.0 × 26.0 mm` tray (`94` mounting grid holes + `2` cable slots, ~19.7 g PLA) that sits cleanly over the 2S 18650 battery bay and prints upside-down with **0 supports**.

All `.stl` and Bambu Studio `.3mf` files are in [`cad/`](cad/) (see [`cad/README.md`](cad/README.md)).

---

## 3. Power, Drive & Sensorless Back-EMF PID

- **2S Li-Ion Powertrain:** 2× 18650 cells (`7.4 V` nominal / `8.4 V` full) → Balanced `2S 5A BMS` + `2S 8.4V Type-C` charger → `DRV8833` (`+470 µF 16V` bulk cap) and `MP1584` fixed `5V 3A` buck (`+220 µF 25V` decoupling) feeding ESP32, `MG90S`, and optional `DFPlayer Mini`.
- **Slow-Decay 20 kHz Rear Drive:** `DRV8833` Channel A (`GPIO 26`/`27`) drives the stock rear `130` brushed motor smoothly with an `85%` hard cap.
- **Sensorless Back-EMF Closed-Loop 1st-Gear Torque PID:**
  - Instead of adding a physical wheel encoder, a **6-resistor differential offset divider** (`33 kΩ / 33 kΩ(3V3) / 15 kΩ` × 2 → `GPIO 35` & `GPIO 39`) measures the motor's back-EMF during a `1.15 ms` `Coast` window at `50 Hz`.
  - Dynamically boosts duty (`12%–85%`) under load so the car crawls slowly with high torque in 1st gear even over carpet/obstacles.

Full pinout and wiring diagrams are in [`docs/wiring_and_power.md`](docs/wiring_and_power.md).

---

## 4. Real-Time Diesel Engine Sound Synthesis

- **No External DAC Required (`78.125 kHz` 10-bit LEDC PWM + `16 kHz` IRAM ISR):**
  - `GPIO 23` outputs a clean `78.125 kHz` carrier (eliminating I2S PDM hiss) filtered through `330 Ω + 0.1 µF` → `10 kΩ` trimpot (`W103`) → `15 kΩ` → `PAM8610` Class-D amp (`8.4 V`) → `4 Ω 2W` speaker.
  - The IRAM timer interrupt reads exclusively from an SRAM ring buffer (`512` samples), preventing flash-cache crashes during NVS writes.
- **Mini-NFS `v9` PSOLA 7-Band Diesel Bank (`148.85 KB` PROGMEM):**
  - Crossfades 7 RPM-matched Ford Transit 2.5D bands + open-hood mechanical diesel clatter + cold-start cranking sample.
  - **Zero heavy math in the 16 kHz inner loop** (`0` `sinf`/`cosf`/`powf`/`fmodf` per sample via 256-entry lookup tables → ~12% CPU load).
- **Diesel Key-Off Shutdown Sound:** Turning off the ignition plays a `680 ms` pitch-dropping idle spin-down with decelerating compression chug pulses instead of cutting abruptly to silence.
- **Instant Wavetable Brass Horn & Optional DFPlayer Layer:** Dual-tone (`375 Hz + 472 Hz`) wavetable horn with `0 ms` latency, plus optional `DFPlayer Mini` (`UART2`, `GPIO 16/17/34`) for independent MP3 radio/effects.

---

## 5. Manual Gearbox, Clutch, Stall Lurch & Rev Limiter

- **Switchable Manual / Auto Modes:** Toggle between full manual clutch + 4/5-speed + Reverse gearbox (`R, N, 1..5`) and easy automatic drive.
- **Clutch Bite Window & Realistic Stall Hop:** Releasing the clutch poorly at low RPM triggers a realistic **diesel stall**—complete with a sharp `150 ms` forward/reverse **lurch impulse** (bypassing PID/slew-rate) followed by an abrupt compression lock brake and a puff of exhaust smoke.
- **Working Rev Limiter Under Load:** Hitting redline (`revCutRpm`) in gear cuts fuel rhythmically (*rat-tat-tat* RPM bounce) while **maintaining top-of-gear wheel speed** instead of slamming the brakes or stopping the car.
- **Engine Braking & Downshift Compression:** Lifting off throttle in lower gears applies gear-weighted electromagnetic motor braking via `DRV8833`.

---

## 6. Dual-Phase Piezo Ultrasonic Exhaust Smoke

- **Zero-DC-Offset Push-Pull Drive (`100–120 kHz`):** `DRV8833` Channel B (`GPIO 25`/`32`) drives a salvaged 3-pin step-up autotransformer + ultrasonic piezo mist disk with `180°` inverted phases (`~460 ns` Coast dead-time) and `2 × 4.7 Ω` series current limiting.
- **Proportional `25 Hz` Burst Smoke:** Modulates mist density from `22%` at idle up to `100%` under throttle, gear shifts, overrun, and rev-limiter hits.
- **Safety:** Cumulative `45 s` dry-run protection timer automatically locks out the atomizer to prevent burning the piezo disk.

---

## 7. Connecting Different Gamepads & Wi-Fi Fallback

This firmware uses **Bluepad32**, supporting **PlayStation (DS4/DualSense), Xbox (One/Series BLE), Nintendo Switch Pro, 8BitDo**, and generic Bluetooth gamepads:

- **Pairing a new controller:** Hold the ESP32 `BOOT` (`GPIO 0`) button for **3 seconds** to clear old pairing keys, then put your gamepad in Bluetooth pairing mode.
- **Remapping any controller without coding:** Connect ESP32 via USB, run `python3 studio/server.py`, open `gamepad_map.html`, and click **Learn** for each axis/button to save all **17 mapping keys** permanently into NVS.
- **Non-standard BLE gamepads:** Send `BT_DUMP1` over USB Serial to inspect raw HID packets (the repo includes a full custom BLE HID decoder example for the **BIGBIG WON Rainbow 2 SE**).
- **No gamepad? Use Wi-Fi Fallback:** Hold `BOOT` while powering on to launch a built-in Wi-Fi AP (`SSID: RC-Araba`, pass `12345678`) and drive from any phone browser.

See the complete step-by-step guide in **[`docs/gamepad_guide.md`](docs/gamepad_guide.md)**.

---

## 8. Interactive Web Tuning Studio & NVS Calibration

The [`studio/`](studio/) app runs both **standalone in the browser** ([Live Demo](https://g210101021.github.io/ESP32-rc-car/)) and **connected live to the ESP32 over USB Serial** (`python3 studio/server.py` at `http://127.0.0.1:8765`):

- Real-time `AudioWorklet` synthesizer mirrored 1-to-1 with the ESP32 physics (`engine-physics.js`).
- Live sliders for engine presets, RPM/redline/limiter, diesel clatter, bass, exhaust rasp, HPF/LPF filters, steering trim/deadzone/expo, clutch bite window, and Back-EMF PID tuning.
- One-click save to ESP32 NVS + interactive `gamepad_map.html` button/axis learner.

---

## 9. Hardware BOM & Quick Start

### Key Components
- **MCU:** ESP32 DevKit V4
- **Battery & Power:** 2× 18650 Li-Ion (`2S`), 2S 5A Balanced BMS, 2S 8.4V Type-C charger, `MP1584` fixed 5V 3A buck (`+220 µF 25V`)
- **Drive & Smoke:** `DRV8833` dual H-bridge (`+470 µF 16V`), stock `130` rear motor, salvaged 3-pin autotransformer + `2 × 4.7 Ω` + piezo mist disk
- **Steering:** `TowerPro MG90S` servo + 4-part PLA steering bracket (`cad/stl/`)
- **Audio:** `PAM8610` amp, `4 Ω 2W` speaker, `330 Ω` + `0.1 µF` + `10 kΩ` trimpot + `15 kΩ`, optional `DFPlayer Mini`
- **Back-EMF Divider:** `4 × 33 kΩ` + `2 × 15 kΩ` resistors

### Build & Flash Firmware (PlatformIO)
```bash
cd firmware/rc_araba
pio run -t upload
pio device monitor -b 115200
```
*(If you use a local Bluepad32 core checkout, switch `framework-arduinoespressif32` in `platformio.ini` to `symlink:///path/to/bluepad32-core`.)*

### Run Local Tuning Studio (USB Serial Bridge)
```bash
pip install pyserial
python3 studio/server.py
# Open http://127.0.0.1:8765
```

---

## 10. Planned / Future Improvements (Roadmap)

Things we'd like to add next (contributions & ideas welcome!):

- [ ] **Rolling Momentum / Coasting Between Gear Shifts:** Right now the car slows down too quickly while shifting gears; add simulated chassis momentum / coasting inertia so the vehicle keeps rolling smoothly until the next gear engages.
- [ ] **Richer Engine Audio & Extra Sound Effects:** More realistic multi-layer diesel/exhaust acoustics plus additional SFX (air-brake hiss, turbo flutter, turn-signal clicks, sirens/announcements via `DFPlayer Mini` or Flash).
- [ ] **Lighting System:** Headlights, brake lights, reverse lights, turn signals, and `5V ARGB` / blue underglow LED integration tied directly to throttle, brake, reverse gear, and steering.

---

## Repository Layout

| Path | Description |
| :--- | :--- |
| [`firmware/rc_araba/`](firmware/rc_araba/) | Main ESP32 firmware (Bluepad32, PSOLA audio, Back-EMF PID, piezo smoke, NVS config) |
| [`firmware/rc_araba_test/`](firmware/rc_araba_test/) | Standalone bench-test firmware for servo, motor, and power checks |
| [`studio/`](studio/) | Web AudioWorklet Studio (`index.html`), Gamepad NVS Mapper (`gamepad_map.html`), PSOLA banks, `server.py` |
| [`cad/`](cad/) | 3D-printable steering assembly (v6) & zero-support electronics tray (`.stl` & `.3mf`) |
| [`docs/`](docs/) | [`wiring_and_power.md`](docs/wiring_and_power.md), [`gamepad_guide.md`](docs/gamepad_guide.md), and Turkish technical notes |

## License

Released under the [MIT License](LICENSE).
