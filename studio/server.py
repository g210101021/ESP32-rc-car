#!/usr/bin/env python3
"""Lokal RC Araba Ses & Kontrol Studyosu sunucusu + /dev/ttyUSB0 canli ESP32 seri koprusu."""
import argparse
import glob
import json
import threading
import time
from collections import deque
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

try:
    import serial
except ImportError:
    serial = None

STUDIO_DIR = Path(__file__).resolve().parent


class SerialBridge:
    def __init__(self):
        self._lock = threading.Lock()
        self._ser = None
        self._port = ""
        self._stop = False
        self._rx_thread = None
        self._logs = deque(maxlen=40)
        self._latest_raw = None
        self._latest_raw_ts = 0.0
        self._latest_map = {}

    def available_ports(self):
        ports = sorted(glob.glob("/dev/ttyUSB*") + glob.glob("/dev/ttyACM*"))
        return ports

    def status(self):
        with self._lock:
            connected = self._ser is not None and self._ser.is_open
            return {
                "hasPySerial": serial is not None,
                "connected": connected,
                "port": self._port if connected else "",
                "ports": self.available_ports(),
                "logs": list(self._logs)[-12:],
                "raw": self._latest_raw,
                "rawAgeMs": int((time.time() - self._latest_raw_ts) * 1000) if self._latest_raw_ts else None,
                "map": dict(self._latest_map),
            }

    def connect(self, port="/dev/ttyUSB0", baud=115200):
        if serial is None:
            return False, "pyserial yuklu degil"
        if not port:
            ports = self.available_ports()
            if not ports:
                return False, "USB seri port (/dev/ttyUSB*) bulunamadi"
            port = ports[0]
        self.disconnect()
        with self._lock:
            try:
                ser = serial.Serial()
                ser.port = port
                ser.baudrate = baud
                ser.timeout = 0.05
                ser.dtr = False
                ser.rts = False
                ser.open()
                ser.dtr = False
                ser.rts = False
                self._ser = ser
                self._port = port
                self._stop = False
                self._logs.append(f"[BRIDGE] Baglandi: {port} @ {baud}")
            except Exception as exc:
                self._ser = None
                self._port = ""
                return False, str(exc)

        self._rx_thread = threading.Thread(target=self._reader_loop, daemon=True)
        self._rx_thread.start()
        return True, port

    def disconnect(self):
        self._stop = True
        with self._lock:
            if self._ser is not None:
                try:
                    self._ser.close()
                except Exception:
                    pass
                self._ser = None
                self._port = ""
                self._logs.append("[BRIDGE] Baglanti kapatildi")

    def send_lines(self, lines):
        payload = "".join((ln.strip() + "\n") for ln in lines if ln and ln.strip()).encode("utf-8")
        if not payload:
            return True, ""
        with self._lock:
            if self._ser is None or not self._ser.is_open:
                return False, "ESP32 bagli degil"
            try:
                self._ser.write(payload)
                return True, ""
            except Exception as exc:
                try:
                    self._ser.close()
                except Exception:
                    pass
                self._ser = None
                self._port = ""
                return False, str(exc)

    def _reader_loop(self):
        buf = bytearray()
        while not self._stop:
            ser = None
            with self._lock:
                ser = self._ser
            if ser is None or not ser.is_open:
                break
            try:
                chunk = ser.read(256)
                if chunk:
                    buf.extend(chunk)
                    while b"\n" in buf:
                        line, _, rest = buf.partition(b"\n")
                        buf = bytearray(rest)
                        txt = line.decode("utf-8", errors="replace").strip()
                        if txt:
                            with self._lock:
                                if txt.startswith("[RAW] "):
                                    parsed = {}
                                    for tok in txt[6:].split():
                                        if "=" in tok:
                                            k, v = tok.split("=", 1)
                                            try:
                                                parsed[k] = int(v, 0)
                                            except ValueError:
                                                pass
                                    if parsed:
                                        self._latest_raw = parsed
                                        self._latest_raw_ts = time.time()
                                elif txt.startswith("[MAP] "):
                                    for tok in txt[6:].split():
                                        if "=" in tok:
                                            k, v = tok.split("=", 1)
                                            try:
                                                self._latest_map[k] = int(v, 0)
                                            except ValueError:
                                                pass
                                    self._logs.append(txt)
                                else:
                                    self._logs.append(txt)
                else:
                    time.sleep(0.02)
            except Exception:
                with self._lock:
                    if self._ser is ser:
                        try:
                            self._ser.close()
                        except Exception:
                            pass
                        self._ser = None
                        self._port = ""
                        self._logs.append("[BRIDGE] Baglanti kapatildi")
                break


BRIDGE = SerialBridge()


class StudioHandler(SimpleHTTPRequestHandler):
    extensions_map = {
        **SimpleHTTPRequestHandler.extensions_map,
        ".js": "application/javascript; charset=utf-8",
        ".mjs": "application/javascript; charset=utf-8",
        ".html": "text/html; charset=utf-8",
        ".json": "application/json; charset=utf-8",
    }

    def end_headers(self):
        self.send_header("Cache-Control", "no-store")
        super().end_headers()

    def log_message(self, format, *args):
        # 25Hz /api/serial/cmd trafiginin konsolu sisirmesini onle
        if len(args) >= 1 and "/api/serial/" in str(args[0]):
            return
        super().log_message(format, *args)

    def _send_json(self, code, obj):
        body = json.dumps(obj, ensure_ascii=False).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        if self.path.split("?")[0] == "/api/serial/status":
            self._send_json(200, BRIDGE.status())
            return
        super().do_GET()

    def do_POST(self):
        path = self.path.split("?")[0]
        length = int(self.headers.get("Content-Length", "0") or "0")
        raw = self.rfile.read(min(length, 65536)) if length > 0 else b"{}"
        try:
            data = json.loads(raw.decode("utf-8"))
        except Exception:
            data = {}

        if path == "/api/serial/connect":
            ok, msg = BRIDGE.connect(data.get("port", ""))
            self._send_json(200 if ok else 400, {"ok": ok, "detail": msg, **BRIDGE.status()})
            return
        if path == "/api/serial/disconnect":
            BRIDGE.disconnect()
            self._send_json(200, {"ok": True, **BRIDGE.status()})
            return
        if path == "/api/serial/cmd":
            lines = data.get("lines", [])
            ok, err = BRIDGE.send_lines(lines)
            self._send_json(200 if ok else 400, {"ok": ok, "error": err})
            return
        self._send_json(404, {"error": "not found"})


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=8765)
    args = parser.parse_args()

    handler = partial(StudioHandler, directory=str(STUDIO_DIR))
    server = ThreadingHTTPServer((args.host, args.port), handler)
    print(f"RC Araba Studyosu + USB Koprusu aktif: http://{args.host}:{args.port} (pyserial={'OK' if serial else 'YOK'})")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        BRIDGE.disconnect()
        server.server_close()


if __name__ == "__main__":
    main()
