"""Zeichnet die Anleitung fuer den Funk-Kartenleser: firmware/docs/kartenleser.png

    python firmware/tools/make_reader_guide.py
"""
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).resolve().parent
OUT = HERE.parent / "docs" / "kartenleser.png"
F = HERE / "fonts"
W, H = 1600, 1250
BG, PANEL, LINE = (11, 11, 22), (23, 23, 46), (42, 42, 80)
TEXT, MUTED, GOLD, PINK, CYAN, GREEN = (237, 235, 255), (150, 147, 190), (255, 216, 77), (255, 79, 163), (54, 226, 255), (61, 255, 160)
RED_W, BLACK_W, BLUE_W, YELLOW_W = (255, 70, 70), (150, 150, 165), (70, 150, 255), (255, 214, 0)


def font(w, s):
    return ImageFont.truetype(str(F / f"Outfit-{w}.ttf"), s)


img = Image.new("RGB", (W, H), BG)
d = ImageDraw.Draw(img)
d.text((60, 36), "Kartenleser per Funk", font=font(700, 52), fill=TEXT)
d.text((60, 102), "PN532 an einen zweiten ESP32-S3 (Freenove-Kit). Nur stecken, nicht löten.", font=font(500, 28), fill=MUTED)

# ---------- PN532 links ----------
px, py, pw, ph = 70, 300, 430, 380
d.rounded_rectangle([px, py, px + pw, py + ph], radius=20, fill=(160, 22, 42), outline=(230, 80, 100), width=3)
d.text((px + 24, py + ph - 52), "PN532 V3", font=font(700, 28), fill=(255, 220, 225))
# DIP
sx, sy = px + 40, py + 90
d.rounded_rectangle([sx, sy, sx + 110, sy + 130], radius=10, fill=(30, 30, 30), outline=GOLD, width=3)
# wie auf deiner Platine: Hebel 2 links, Hebel 1 rechts, "ON" unten
for i, (num, on) in enumerate([("2", False), ("1", True)]):
    cx = sx + 33 + i * 44
    d.rounded_rectangle([cx - 13, sy + 18, cx + 13, sy + 112], radius=6, fill=(60, 50, 20))
    ky = sy + 66 if on else sy + 24
    d.rounded_rectangle([cx - 11, ky, cx + 11, ky + 40], radius=5, fill=(250, 250, 250))
    d.text((cx, sy + 4), num, font=font(700, 18), fill=TEXT, anchor="mm")
d.text((sx + 55, sy + 124), "ON", font=font(700, 18), fill=TEXT, anchor="mm")
d.text((sx + 55, sy + 150), "1 nach ON, 2 weg", font=font(700, 24), fill=GOLD, anchor="mt")
# Stifte oben (so wie auf deiner Platine): SCL, SDA, VCC, GND
pins_pn = [("SCL", YELLOW_W), ("SDA", BLUE_W), ("VCC", RED_W), ("GND", BLACK_W)]
pn = {}
for i, (n, c) in enumerate(pins_pn):
    x = px + 200 + i * 52
    d.rectangle([x - 8, py - 50, x + 8, py + 6], fill=(205, 205, 210))
    d.text((x, py + 40), n, font=font(700, 22), fill=TEXT, anchor="mm")
    pn[n] = (x, py - 50)

# ---------- ESP32-S3 rechts ----------
bx, by, bw, bh = 1000, 300, 300, 560
d.rounded_rectangle([bx, by, bx + bw, by + bh], radius=16, fill=(25, 25, 32), outline=(110, 110, 130), width=3)
d.rounded_rectangle([bx + 70, by + 40, bx + 230, by + 200], radius=8, fill=(190, 190, 200))
d.text((bx + 150, by + 120), "ESP32-S3", font=font(700, 26), fill=(40, 40, 50), anchor="mm")
d.rounded_rectangle([bx + 115, by + bh - 40, bx + 185, by + bh + 8], radius=8, fill=(160, 160, 170))
d.text((bx + 150, by + bh + 34), "USB-C", font=font(500, 22), fill=MUTED, anchor="mm")
# linke Stiftreihe: nur die vier, die wir brauchen, beschriftet
left = [("3V3", RED_W), ("GND", BLACK_W), ("4", BLUE_W), ("5", YELLOW_W)]
esp = {}
for i in range(14):
    y = by + 240 + i * 24
    d.ellipse([bx + 14, y - 7, bx + 28, y + 7], fill=(90, 90, 100))
for i, (n, c) in enumerate(left):
    y = by + 240 + [0, 3, 6, 7][i] * 24
    d.ellipse([bx + 11, y - 10, bx + 31, y + 10], fill=c)
    d.text((bx + 44, y), n, font=font(700, 26), fill=TEXT, anchor="lm")
    esp[n] = (bx + 11, y)

# ---------- Kabel ----------
pairs = [("VCC", "3V3", RED_W), ("GND", "GND", BLACK_W), ("SDA", "4", BLUE_W), ("SCL", "5", YELLOW_W)]
for k, (a, b, c) in enumerate(pairs):
    x1, y1 = pn[a]
    x2, y2 = esp[b]
    up = 236 - k * 18
    mx = 650 + k * 55
    d.line([(x1, y1), (x1, up), (mx, up), (mx, y2), (x2, y2)], fill=c, width=9, joint="curve")
legend = ["VCC  →  3V3", "GND  →  GND", "SDA  →  GPIO 4", "SCL  →  GPIO 5"]
for i, (t, (_, _, c)) in enumerate(zip(legend, pairs)):
    y = 740 + i * 40
    d.line([(90, y), (150, y)], fill=c, width=9)
    d.text((166, y), t, font=font(700, 28), fill=TEXT, anchor="lm")
d.text((90, 905), "Die Nummern stehen auf der Platine neben den Stiften.", font=font(500, 22), fill=MUTED)

# ---------- Schritte ----------
y0 = 960
d.rounded_rectangle([60, y0, W - 60, H - 30], radius=18, fill=PANEL)
steps = [
    "Leser-Firmware auf den zweiten ESP32-S3:  pio run -e leser -t upload  (im Ordner firmware)",
    "Casino-Firmware neu aufspielen:  pio run -t upload  (ohne Leser am Board hört es dann auf Funk)",
    "Beide mit Strom versorgen (zwei USB-Anschlüsse). Die LED am Leser blinkt kurz beim Start.",
    "Karte auflegen: LED blinkt, leuchtet 1 s, wenn das Casino sie hat. Am Display: „Neue Karte: Spieler 1“.",
]
for i, t in enumerate(steps):
    y = y0 + 30 + i * 56
    d.ellipse([90, y, 128, y + 38], fill=PINK)
    d.text((109, y + 19), str(i + 1), font=font(700, 24), fill=BG, anchor="mm")
    d.text((148, y + 19), t, font=font(500, 25), fill=TEXT, anchor="lm")

OUT.parent.mkdir(exist_ok=True)
img.save(OUT)
print(OUT)
