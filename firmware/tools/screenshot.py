"""Holt ein Bildschirmfoto vom Board ueber USB und speichert es als PNG.

    pip install pyserial pillow
    python firmware/tools/screenshot.py COM3 bild.png              Bild vom aktuellen Bildschirm
    python firmware/tools/screenshot.py COM3 bild.png --tap 60,100  vorher an x 60, y 100 tippen

Das Board versteht ueber USB: "s" (Bild schicken) und "t x y" (kurz an x,y tippen).
"""
import argparse
import sys
import time

import serial
from PIL import Image


def read_line(ser, deadline):
    buf = b""
    while time.time() < deadline:
        c = ser.read(1)
        if not c:
            continue
        if c == b"\n":
            return buf.decode("ascii", "replace").strip()
        buf += c
    raise TimeoutError("keine Antwort vom Board")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("port")
    ap.add_argument("out")
    ap.add_argument("--tap", action="append", default=[], help="x,y vor dem Bild antippen, mehrfach moeglich")
    ap.add_argument("--wait", type=float, default=0.6, help="Sekunden nach jedem Tippen")
    ap.add_argument("--scale", type=int, default=2)
    ap.add_argument("--panel", action="store_true", help="Bildspeicher des Displays zuruecklesen statt LVGL-Bild")
    a = ap.parse_args()

    # DTR/RTS vor dem Oeffnen aus, sonst startet der ESP32-S3 beim Verbinden neu
    ser = serial.Serial(None, 115200, timeout=0.2)
    ser.port = a.port
    ser.dtr = False
    ser.rts = False
    ser.open()
    time.sleep(0.2)
    ser.reset_input_buffer()
    for t in a.tap:
        x, y = t.split(",")
        ser.write(f"t {x} {y}\n".encode())
        time.sleep(a.wait)
        log = ser.read(4096).decode("utf-8", "replace").strip()
        print(f"tippe {t}" + (f"  ->  {log}" if log else ""))
    ser.reset_input_buffer()
    ser.write(b"p" if a.panel else b"s")
    deadline = time.time() + 20
    while True:
        line = read_line(ser, deadline)
        if line.startswith("SHOT"):
            break
    _, w, h, stride = line.split()
    w, h, stride = int(w), int(h), int(stride)
    data = b""
    while len(data) < stride * h and time.time() < deadline:
        data += ser.read(stride * h - len(data))
    ser.close()
    if len(data) < stride * h:
        sys.exit("Bild unvollstaendig")
    img = Image.new("RGB", (w, h))
    px = img.load()
    for y in range(h):
        row = data[y * stride:(y + 1) * stride]
        for x in range(w):
            v = row[2 * x] | (row[2 * x + 1] << 8)
            px[x, y] = (((v >> 11) & 31) * 255 // 31, ((v >> 5) & 63) * 255 // 63, (v & 31) * 255 // 31)
    if a.scale > 1:
        img = img.resize((w * a.scale, h * a.scale), Image.NEAREST)
    img.save(a.out)
    print("gespeichert:", a.out, f"{w}x{h}")


if __name__ == "__main__":
    main()
