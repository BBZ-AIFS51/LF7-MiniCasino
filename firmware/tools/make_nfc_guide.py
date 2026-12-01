"""Zeichnet die Anschluss-Anleitung fuer den NFC-Leser: firmware/docs/nfc_anschluss.png

    python firmware/tools/make_nfc_guide.py

Pinfolge der I2C-Buchse laut Aufdruck auf der Display-Rueckseite (lcdwiki ES3C28P): 3.3V, GND, IO15 (SCL), IO16 (SDA).
"""
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).resolve().parent
OUT = HERE.parent / "docs" / "nfc_anschluss.png"
F = HERE / "fonts"

W, H = 1600, 1130
BG, PANEL, LINE = (11, 11, 22), (23, 23, 46), (42, 42, 80)
TEXT, MUTED = (237, 235, 255), (142, 139, 184)
PINK, CYAN, GOLD, GREEN = (255, 79, 163), (54, 226, 255), (255, 216, 77), (61, 255, 160)
RED_W, BLACK_W, BLUE_W, YELLOW_W = (255, 70, 70), (150, 150, 165), (70, 150, 255), (255, 214, 0)


def font(weight, size):
    return ImageFont.truetype(str(F / f"Outfit-{weight}.ttf"), size)


img = Image.new("RGB", (W, H), BG)
d = ImageDraw.Draw(img)

d.text((60, 40), "NFC-Leser anschließen", font=font(700, 54), fill=TEXT)
d.text((60, 108), "PN532 V3  →  I2C-Buchse des Displays (1,25 mm, 4 Pins).  Vorher USB abziehen.", font=font(500, 28),
       fill=MUTED)

# ---------- PN532 (links) ----------
px, py, pw, ph = 70, 190, 520, 400
d.rounded_rectangle([px, py, px + pw, py + ph], radius=22, fill=(150, 20, 40), outline=(220, 60, 80), width=3)
d.text((px + 24, py + 18), "PN532 V3", font=font(700, 30), fill=(255, 220, 225))
for k in range(4):  # Antennenspule
    m = 40 + k * 16
    d.rounded_rectangle([px + 180 + m * 0.6, py + 70 + m * 0.6, px + pw - 140 - m * 0.2, py + ph - 40 - m * 0.6],
                        radius=18, outline=(230, 170, 90), width=4)
d.text((px + 280, py + 200), "Antenne", font=font(500, 22), fill=(255, 210, 200), anchor="mm")

# DIP-Schalter, gross herausgezeichnet
sx, sy = px + 30, py + 90
d.rounded_rectangle([sx, sy, sx + 130, sy + 150], radius=10, fill=(30, 90, 200), outline=(180, 210, 255), width=3)
d.text((sx + 65, sy + 16), "ON", font=font(700, 22), fill=TEXT, anchor="mm")
for i, on in enumerate([True, False]):
    cx = sx + 40 + i * 50
    d.rounded_rectangle([cx - 15, sy + 32, cx + 15, sy + 120], radius=6, fill=(15, 40, 100))
    ky = sy + 38 if on else sy + 80
    d.rounded_rectangle([cx - 12, ky, cx + 12, ky + 36], radius=5, fill=(250, 250, 250))
    d.text((cx, sy + 136), str(i + 1), font=font(700, 22), fill=TEXT, anchor="mm")
d.text((sx + 65, sy + 180), "1 oben (an)\n2 unten (aus)", font=font(700, 24), fill=GOLD, anchor="ma", align="center")

# Stiftleiste rechts unten am PN532
pins_pn = [("GND", BLACK_W), ("VCC", RED_W), ("SDA", BLUE_W), ("SCL", YELLOW_W)]
hx, hy0 = px + pw - 20, py + ph - 175
pn_pos = {}
for i, (name, colr) in enumerate(pins_pn):
    y = hy0 + i * 40
    d.rectangle([hx - 14, y - 14, hx + 14, y + 14], fill=(30, 30, 30), outline=(200, 200, 200), width=2)
    d.ellipse([hx - 6, y - 6, hx + 6, y + 6], fill=(230, 200, 120))
    d.text((hx - 26, y), name, font=font(700, 26), fill=TEXT, anchor="rm")
    pn_pos[name] = (hx + 14, y)

# ---------- Display (rechts) ----------
bx, by, bw, bh = 1010, 170, 520, 470
d.rounded_rectangle([bx, by, bx + bw, by + bh], radius=26, fill=(18, 18, 18), outline=(90, 90, 90), width=3)
d.text((bx + bw - 30, by + 26), "Display, Rückseite", font=font(700, 28), fill=(220, 220, 220), anchor="ra")
d.rounded_rectangle([bx + 260, by + 120, bx + 470, by + 300], radius=8, outline=(90, 90, 90), width=2)
d.text((bx + 365, by + 210), "ESP32-S3", font=font(500, 24), fill=(130, 130, 130), anchor="mm")
# I2C-Buchse am linken Rand, Pin 1 oben
sock = [("3.3V", RED_W), ("GND", BLACK_W), ("IO15 (SCL)", YELLOW_W), ("IO16 (SDA)", BLUE_W)]
cx0, cy0 = bx + 18, by + 170
d.rectangle([cx0 - 4, cy0 - 30, cx0 + 50, cy0 + 4 * 34 + 2], fill=(235, 235, 235), outline=(150, 150, 150), width=2)
d.text((cx0 + 70, cy0 - 66), "I2C", font=font(700, 26), fill=CYAN)
d.polygon([(cx0 + 56, cy0 - 26), (cx0 + 68, cy0 - 19), (cx0 + 56, cy0 - 12)], fill=GOLD)
d.text((cx0 + 74, cy0 - 30), "Pin 1 (Markierung)", font=font(500, 20), fill=GOLD)
disp_pos = {}
for i, (name, colr) in enumerate(sock):
    y = cy0 + 14 + i * 34
    d.rectangle([cx0 + 8, y - 9, cx0 + 36, y + 9], fill=(60, 60, 60))
    d.text((cx0 + 80, y), name, font=font(700, 26), fill=TEXT, anchor="lm")
    disp_pos[name] = (cx0 - 4, y)

# ---------- Kabel ----------
pairs = [("VCC", "3.3V", RED_W), ("GND", "GND", BLACK_W), ("SCL", "IO15 (SCL)", YELLOW_W), ("SDA", "IO16 (SDA)", BLUE_W)]
for k, (a, b, colr) in enumerate(pairs):
    x1, y1 = pn_pos[a]
    x2, y2 = disp_pos[b]
    mx = 700 + k * 60  # jedes Kabel knickt an einer eigenen Stelle, so kreuzen sie sauber
    pts = [(x1, y1), (mx, y1), (mx, y2), (x2, y2)]
    d.line(pts, fill=colr, width=9, joint="curve")
    d.ellipse([x2 - 8, y2 - 8, x2 + 8, y2 + 8], fill=colr)

legend = [("VCC  →  3.3V", RED_W), ("GND  →  GND", BLACK_W), ("SDA  →  IO16 (SDA)", BLUE_W), ("SCL  →  IO15 (SCL)", YELLOW_W)]
for i, (t, colr) in enumerate(legend):
    y = 610 + i * 40
    d.line([(620, y), (680, y)], fill=colr, width=9)
    d.text((696, y), t, font=font(700, 28), fill=TEXT, anchor="lm")

# ---------- Schritte und was man sehen soll ----------
y0 = 790
d.rounded_rectangle([60, y0, W - 60, H - 40], radius=18, fill=PANEL, outline=LINE, width=2)
steps = [
    ("1", "DIP-Schalter am PN532: 1 nach oben (an), 2 nach unten (aus). Das ist I2C."),
    ("2", "USB ab, dann die 4 Kabel stecken. Nach der Beschriftung gehen, nicht nach der Farbe am Kabel."),
    ("3", "USB dran. Das solltest du sehen: am PN532 leuchtet die rote LED. Im Profil (auf den Namen tippen)"),
    ("", "steht „Gast. Karte auflegen zum Anmelden“. Karte auflegen: „Neue Karte: Spieler 1 mit 1.000 Chips“."),
]
for i, (n, t) in enumerate(steps):
    y = y0 + 30 + i * 52
    if n:
        d.ellipse([90, y - 2, 130, y + 38], fill=PINK)
        d.text((110, y + 18), n, font=font(700, 26), fill=BG, anchor="mm")
    d.text((150, y + 18), t, font=font(500, 27), fill=TEXT, anchor="lm")
d.text((150, H - 70), "Kein Leser erkannt? SDA und SCL tauschen schadet nichts. VCC nie an GND.", font=font(500, 24),
       fill=GOLD, anchor="lm")

OUT.parent.mkdir(exist_ok=True)
img.save(OUT)
print("gespeichert:", OUT)
