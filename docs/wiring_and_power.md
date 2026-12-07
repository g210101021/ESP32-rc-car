# Wiring, Power & Analog Front-End Guide

## 1. Power Distribution (2S Li-Ion)

```text
[2× 18650 Li-Ion (2S, 7.4V nom / 8.4V full)] ──► [2S 5A Balanced BMS] ──► [Main Power Switch]
        ▲                                                                        │
[2S 8.4V 2A Type-C Charger]                                                      ├──► [DRV8833 VCC] (+ 470 µF 16V cap)
                                                                                 │       ├── Ch A (OUT1/OUT2) ──► Rear 130 Brushed DC Motor
                                                                                 │       └── Ch B (OUT3/OUT4) ──► 3-Pin Autotransformer ──► Piezo Mist Disk
                                                                                 │
                                                                                 ├──► [PAM8610 Class-D Amp (8.4V)] ──► 4 Ω 2W Speaker
                                                                                 │
                                                                                 └──► [MP1584 Fixed 5V 3A Buck] (+ 220 µF 25V cap)
                                                                                         ├──► ESP32 DevKit V4 (5V / VIN)
                                                                                         ├──► MG90S Steering Servo (+5V)
                                                                                         └──► DFPlayer Mini (+5V, optional)
```

> **Grounding:** Use a star/common ground reference across `DRV8833`, `MP1584`, `ESP32`, `PAM8610`, and `MG90S` to prevent motor/servo switching spikes from browning out the MCU or injecting hum into the amplifier.

---

## 2. ESP32 DevKit V4 GPIO Map

| ESP32 Pin | Direction | Subsystem | Connection / Notes |
| :--- | :--- | :--- | :--- |
| `GPIO 18` | Out (LEDC Ch 0, 50 Hz 16-bit) | Steering Servo | `MG90S` PWM (`1280–1870 µs`, default center `1600 µs`, NVS-trimmable) |
| `GPIO 26` | Out (LEDC Ch 2, 20 kHz 10-bit) | Rear Drive | `DRV8833 IN1` (Slow Decay PWM, hard-capped at 85%) |
| `GPIO 27` | Out (LEDC Ch 3, 20 kHz 10-bit) | Rear Drive | `DRV8833 IN2` (Slow Decay PWM) |
| `GPIO 25` | Out (LEDC Ch 4, 100–120 kHz 8-bit) | Piezo Exhaust | `DRV8833 IN3` (Push-pull Phase A) |
| `GPIO 32` | Out (LEDC Ch 5, 100–120 kHz 8-bit) | Piezo Exhaust | `DRV8833 IN4` (180° inverted Phase B → `0V DC` offset, ~460 ns Coast dead-time) |
| `GPIO 23` | Out (LEDC Ch 6, 78.125 kHz 10-bit) | Engine Audio | RC filter (`330 Ω` + `0.1 µF`) → `10 kΩ` trimpot (`W103`) → `15 kΩ` → `PAM8610 L_IN` (`R_IN → GND`) |
| `GPIO 35` | In (`ADC1_CH7`) | Back-EMF PID | Differential offset divider from `DRV8833 OUT1` (`33k / 33k(3V3) / 15k`) |
| `GPIO 39 (VN)` | In (`ADC1_CH3`) | Back-EMF PID | Differential offset divider from `DRV8833 OUT2` (`33k / 33k(3V3) / 15k`) |
| `GPIO 16` | In (`UART2 RX`) | DFPlayer Mini | `DFPlayer Pin 3 (TX)` (optional radio/effects layer) |
| `GPIO 17` | Out (`UART2 TX`) | DFPlayer Mini | `1 kΩ` series resistor → `DFPlayer Pin 2 (RX)` |
| `GPIO 34` | In (Input-only) | DFPlayer Mini | `DFPlayer Pin 16 (BUSY, active LOW)` |
| `GPIO 0` | In | Mode / Boot | Hold at boot for Wi-Fi AP fallback (`SSID: RC-Araba`) |
| `GPIO 2` | Out | Status LED | Built-in status indicator |

---

## 3. Differential Back-EMF Sensor (`GPIO 35` & `GPIO 39`)

To achieve **high-torque, low-speed 1st-gear crawling** without a physical wheel encoder, the firmware pauses the rear motor in `Coast` mode for `1.15 ms` at `50 Hz` and samples the motor's back-EMF voltage differentially across `OUT1` and `OUT2`.

Each motor terminal (`OUT1` and `OUT2`) feeds an identical 3-resistor offset divider into `ADC1` (`BEMF_DIV_SCALE = 4.20`):
- `OUTx` ── `33 kΩ` ──┬── `GPIO 35` (or `GPIO 39`)
- `3.3V` ── `33 kΩ` ──┤
- `GND`  ── `15 kΩ` ──┘

With the motor stopped (`OUT1 = OUT2 = 0V`), both ADC pins sit cleanly near `~1.01 V` (`< 5 mV` differential offset), giving headroom for both forward and reverse polarity back-EMF without clamping below `0 V` or above `3.3 V`.

---

## 4. Dual-Phase Piezo Ultrasonic Exhaust Atomizer

The salvaged 3-pin step-up autotransformer drives the ultrasonic piezo mist disk from `DRV8833` Channel B (`OUT3` / `OUT4`) at `100–120 kHz` (default `110 kHz`):
- `OUT3` → `2 × 4.7 Ω` in series (`9.4 Ω` current limiter) → Autotransformer **Primary** pin
- `OUT4` → Autotransformer **Common** pin + **Piezo Wire 1**
- Autotransformer **High-Voltage** pin → **Piezo Wire 2**

The firmware runs `25 Hz` (`40 ms` period) proportional burst modulation (`22% → 100%` density scaled with engine throttle/RPM) and enforces a cumulative `45 s` dry-run protection lockout.

---

## 5. Additional Reference Notes (Turkish)

- [Perfboard Power Bus Map](perfboard_bus_map_tr.md)
- [Hybrid Engine Audio Architecture Research](audio_architecture_tr.md)
