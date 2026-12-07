# Connecting & Mapping Different Gamepads

This project uses **[Bluepad32](https://github.com/ricardoquesada/bluepad32)** on the ESP32, which supports a wide range of Bluetooth Classic and BLE gamepads out of the box—plus a built-in **Web Gamepad Mapper** (`studio/gamepad_map.html`) and a **raw HID capture mode** for non-standard controllers.

---

## 1. Supported Controllers (Out of the Box via Bluepad32)

Most mainstream controllers pair directly with zero code changes:
- **PlayStation:** DualShock 4 (PS4), DualSense (PS5), DualShock 3
- **Xbox:** Xbox One S / Series X|S (BLE firmware)
- **Nintendo:** Switch Pro Controller, Joy-Con, Wii / Wii U Pro
- **8BitDo & Generic HID:** 8BitDo SN30/Pro/Ultimate (in D-Input, Switch, or X-Input BT modes), Android/iOS Bluetooth gamepads, Stadia controller (BT mode)

### How to Pair a New Controller
1. Power on the ESP32 (leave `BOOT` unpressed so it boots in **Bluetooth Gamepad mode**).
2. If another controller was previously paired, hold the ESP32 **`BOOT` (`GPIO 0`) button for 3 seconds** to clear stored Bluetooth pairing keys (`BP32.forgetBluetoothKeys()`).
3. Put your controller into **Bluetooth Pairing Mode**:
   - **DualShock 4 / DualSense:** Hold `Share/Create` + `PS` until the lightbar blinks rapidly.
   - **Xbox One / Series:** Turn on, then hold the small **Pair** button on top until the Xbox logo flashes fast.
   - **Switch Pro / 8BitDo:** Hold the small sync/pair button until LEDs cycle.
4. Wait 2–5 seconds. Once paired, the controller vibrates briefly (`playDualRumble`) and the diesel starter cranks automatically!

---

## 2. Remapping Any Controller Live (No Firmware Recompile!)

Different controllers often put triggers (`RT`/`LT`) on different axis IDs or swap `A/B` and `X/Y`. You don't need to edit C++ to fix this:

1. Connect the ESP32 to your PC over USB.
2. Start the local Studio bridge:
   ```bash
   pip install pyserial
   python3 studio/server.py
   ```
3. Open `http://127.0.0.1:8765/gamepad_map.html` in your browser and click **Connect ESP32**.
4. Pair your Bluetooth controller to the ESP32.
5. Click **Learn** next to any axis (`Steer`, `Throttle`, `Clutch`) or function (`Ignition`, `Gear Up`, `Gear Down`, `Horn`, `Brake`, `Smoke`, `Mode`, `Radio`, `Next Track`, `Extra 1..4`) and press the desired control on your gamepad.
6. Click **Save to NVS** — all **17 mapping keys** are stored permanently in ESP32 flash memory (`Preferences` / NVS) and survive power cycles.

---

## 3. Handling Non-Standard / Quirky BLE Controllers (Raw HID Mode)

Some third-party multi-mode controllers (such as our **BIGBIG WON Rainbow 2 SE** in Green X-Input BLE mode) expose non-standard HID usages where Bluepad32's default generic parser may drop analog triggers or collide buttons.

The firmware includes a built-in **Raw HID Inspector**:
1. Open the ESP32 Serial Monitor at `115200` baud and send:
   ```text
   BT_DUMP1
   ```
2. Move each stick, pull `RT`/`LT`, and press each button — the ESP32 prints the exact hex bytes (`[HID len=17] 01 ...`) whenever the report changes.
3. Send `BT_DUMP0` to stop logging.
4. Use `parseRainbow2SeReport` in [`firmware/rc_araba/src/main.cpp`](../firmware/rc_araba/src/main.cpp) as a template to decode your controller's exact byte layout by VID/PID (`dev->report_parser.parse_raw_report`).

---

## 4. Driving Without a Bluetooth Controller (Wi-Fi AP Fallback)

If you don't have a Bluetooth gamepad handy:
1. **Hold the `BOOT` (`GPIO 0`) button** while powering on / resetting the ESP32.
2. The ESP32 starts a standalone Wi-Fi access point:
   - **SSID:** `RC-Araba`
   - **Password:** `12345678`
3. Connect from any phone or laptop and open `http://192.168.4.1` in your browser to drive with a dead-man safety timeout (`1.5 s`).
