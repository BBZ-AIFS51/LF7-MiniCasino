"""Erzeugt Schriften und Neon-Grafiken fuer die Firmware (Stil "Neon-Nacht").

    pip install pillow fonttools numpy        (einmal)
    python firmware/tools/make_assets.py

Schreibt nach firmware/src/assets/:
    font_*.c    Outfit (SIL OFL, tools/fonts) in mehreren Groessen, mit Umlauten, ueber lv_font_conv (npx)
    img_*.c     Icons und Logo als LVGL-Bilder (ARGB8888), Glow schon eingerechnet
    assets.h    Deklarationen fuer beides

Die Grafiken werden in vierfacher Groesse gezeichnet und dann verkleinert, das gibt saubere Kanten.
"""
from pathlib import Path
import subprocess
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = Path(__file__).resolve().parent
FONTS = HERE / "fonts"
OUT = HERE.parent / "src" / "assets"
SS = 4  # Supersampling

PINK = (255, 79, 163)
CYAN = (54, 226, 255)
VIOLET = (155, 107, 255)
WHITE = (237, 235, 255)

# Schriften: Name, Datei, Pixelgroesse
FONT_SET = [
    ("font_text10", "Outfit-500.ttf", 10),
    ("font_text12", "Outfit-500.ttf", 12),
    ("font_text14", "Outfit-500.ttf", 14),
    ("font_text16", "Outfit-500.ttf", 16),
    ("font_bold16", "Outfit-700.ttf", 16),
    ("font_bold20", "Outfit-700.ttf", 20),
    ("font_bold28", "Outfit-700.ttf", 28),
    ("font_bold40", "Outfit-700.ttf", 40),
]
# ASCII, Latin-1 (Umlaute, ß, ×, ·), €, Gedankenstrich, Auslassung, Pfeile
FONT_RANGE = "0x20-0x7E,0xA0-0xFF,0x20AC,0x2013,0x2026,0x2190-0x2193"


def make_fonts():
    for name, file, size in FONT_SET:
        out = OUT / f"{name}.c"
        cmd = ["npx", "--yes", "lv_font_conv@1.5.3", "--font", str(FONTS / file), "-r", FONT_RANGE,
               "--size", str(size), "--bpp", "4", "--format", "lvgl", "--no-compress",
               "--lv-include", "lvgl.h", "--lv-font-name", name, "-o", str(out)]
        subprocess.run(cmd, check=True, shell=sys.platform == "win32")
        print("font", name)


# ---------- Zeichnen ----------

def canvas(size):
    return Image.new("L", (size * SS, size * SS), 0)


def neon(mask, color, glow=1.0, core_white=0.35):
    """Weisse Maske (L) -> farbiges RGBA mit Leuchtschein, auf 1/SS verkleinert."""
    blur = mask.filter(ImageFilter.GaussianBlur(3.2 * SS))
    wide = mask.filter(ImageFilter.GaussianBlur(7 * SS))
    a_glow = np.clip(np.asarray(blur, np.float32) / 255 * 0.95 * glow + np.asarray(wide, np.float32) / 255 * 0.45 * glow, 0, 1)
    a_core = np.asarray(mask, np.float32) / 255
    col = np.array(color, np.float32)
    core_col = col + (255 - col) * core_white
    alpha = a_core + a_glow * (1 - a_core)
    # Fast unsichtbare Reste weg: in 16-Bit-Farbe dunkeln sie den Hintergrund sonst um eine Stufe ab
    alpha = np.where(alpha < 0.03, 0, alpha)
    rgb = (core_col * a_core[..., None] + col * (a_glow * (1 - a_core))[..., None]) / np.maximum(alpha, 1e-6)[..., None]
    img = np.dstack([np.clip(rgb, 0, 255), np.clip(alpha * 255, 0, 255)]).astype(np.uint8)
    big = Image.fromarray(img, "RGBA")
    w, h = big.size
    return big.resize((w // SS, h // SS), Image.LANCZOS)


def S(v):
    return int(round(v * SS))


def icon_roulette(n):
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2)
    d.ellipse([c - S(17), c - S(17), c + S(17), c + S(17)], outline=255, width=S(3))
    d.ellipse([c - S(6), c - S(6), c + S(6), c + S(6)], fill=255)
    for i in range(8):
        a = np.pi / 4 * i
        d.line([c + np.cos(a) * S(6), c + np.sin(a) * S(6), c + np.cos(a) * S(14), c + np.sin(a) * S(14)], fill=255, width=S(2))
    d.ellipse([c + S(9), c - S(16), c + S(15), c - S(10)], fill=255)  # Kugel
    return m


def icon_slots(n):
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2)
    f = ImageFont.truetype(str(FONTS / "Outfit-700.ttf"), S(36))
    d.text((c, c + S(1)), "7", font=f, fill=255, anchor="mm")
    d.rounded_rectangle([c - S(18), c - S(19), c + S(18), c + S(19)], radius=S(6), outline=255, width=S(2))
    return m


def icon_blackjack(n):
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2)
    back = Image.new("L", m.size, 0)
    ImageDraw.Draw(back).rounded_rectangle([c - S(17), c - S(14), c + S(1), c + S(12)], radius=S(3), outline=255, width=S(2))
    m.paste(back.rotate(14, center=(c, c), resample=Image.BICUBIC), (0, 0), back.rotate(14, center=(c, c)))
    d = ImageDraw.Draw(m)
    d.rounded_rectangle([c - S(4), c - S(13), c + S(16), c + S(15)], radius=S(3), fill=0)
    d.rounded_rectangle([c - S(4), c - S(13), c + S(16), c + S(15)], radius=S(3), outline=255, width=S(2))
    f = ImageFont.truetype(str(FONTS / "Outfit-700.ttf"), S(17))
    d.text((c + S(6), c + S(1)), "A", font=f, fill=255, anchor="mm")
    return m


def icon_mines(n):
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2)
    top, mid, bot = c - S(13), c - S(4), c + S(16)
    pts = [(c - S(10), top), (c + S(10), top), (c + S(17), mid), (c, bot), (c - S(17), mid)]
    d.polygon(pts, outline=255, width=S(2))
    d.line([(c - S(17), mid), (c + S(17), mid)], fill=255, width=S(2))
    d.line([(c - S(10), top), (c - S(5), mid), (c, bot), (c + S(5), mid), (c + S(10), top)], fill=255, width=S(2), joint="curve")
    return m


def icon_crash(n):
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2)
    pts = []
    for i in range(25):
        t = i / 24
        x = c - S(17) + t * S(30)
        y = c + S(14) - (t ** 2.2) * S(26)
        pts.append((x, y))
    d.line(pts, fill=255, width=S(3), joint="curve")
    x, y = pts[-1]
    d.ellipse([x - S(4), y - S(4), x + S(4), y + S(4)], fill=255)
    d.line([(c - S(18), c + S(17)), (c + S(17), c + S(17))], fill=255, width=S(1))
    return m


def icon_hilo(n):
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2)
    w = S(3)
    d.line([(c - S(11), c - S(4)), (c, c - S(15)), (c + S(11), c - S(4))], fill=255, width=w, joint="curve")
    d.line([(c - S(11), c + S(4)), (c, c + S(15)), (c + S(11), c + S(4))], fill=255, width=w, joint="curve")
    return m


def icon_plinko(n):
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2)
    for r in range(4):  # Stifte als Dreieck
        y = c - S(9) + r * S(7.5)
        for j in range(r + 1):
            x = c + (j - r / 2) * S(9)
            d.ellipse([x - S(2.2), y - S(2.2), x + S(2.2), y + S(2.2)], fill=255)
    d.ellipse([c + S(2.5), c - S(19), c + S(10.5), c - S(11)], fill=255)  # Kugel
    d.line([(c - S(18), c + S(17)), (c + S(18), c + S(17))], fill=255, width=S(2))
    for k in range(5):  # Faecher
        x = c - S(18) + k * S(9)
        d.line([(x, c + S(12)), (x, c + S(17))], fill=255, width=S(2))
    return m


def icon_dice(n):
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2)
    d.rounded_rectangle([c - S(16), c - S(16), c + S(16), c + S(16)], radius=S(7), outline=255, width=S(2.5))
    for dx, dy in [(-8, -8), (8, -8), (0, 0), (-8, 8), (8, 8)]:
        d.ellipse([c + S(dx - 3), c + S(dy - 3), c + S(dx + 3), c + S(dy + 3)], fill=255)
    return m


def tile_icon(img, size=46):
    """Icons fuer die 4 x 2 Kacheln der Startseite: in 56 gezeichnet, auf 46 verkleinert."""
    return img.convert("RGBa").resize((size, size), Image.LANCZOS).convert("RGBA")


def font(size):
    return ImageFont.truetype(str(FONTS / "Outfit-700.ttf"), S(size))


def die(d, x, y, r, pips, w=2):
    d.rounded_rectangle([x - S(r), y - S(r), x + S(r), y + S(r)], radius=S(r * 0.35), outline=255, width=S(w))
    k = r * 0.48
    spots = {1: [(0, 0)], 2: [(-1, -1), (1, 1)], 3: [(-1, -1), (0, 0), (1, 1)], 4: [(-1, -1), (1, -1), (-1, 1), (1, 1)],
             5: [(-1, -1), (1, -1), (0, 0), (-1, 1), (1, 1)], 6: [(-1, -1), (1, -1), (-1, 0), (1, 0), (-1, 1), (1, 1)]}[pips]
    pr = max(1.3, r * 0.17)
    for sx, sy in spots:
        cx, cy = x + S(sx * k), y + S(sy * k)
        d.ellipse([cx - S(pr), cy - S(pr), cx + S(pr), cy + S(pr)], fill=255)


def icon_coin(n):
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2)
    d.ellipse([c - S(17), c - S(17), c + S(17), c + S(17)], outline=255, width=S(2.5))
    d.ellipse([c - S(12.5), c - S(12.5), c + S(12.5), c + S(12.5)], outline=255, width=S(1.2))
    d.text((c, c + S(1)), "K", font=font(17), fill=255, anchor="mm")
    return m


def icon_limbo(n):
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2)
    d.line([(c - S(18), c + S(3)), (c + S(18), c + S(3))], fill=255, width=S(2))
    d.line([(c - S(13), c + S(16)), (c + S(11), c - S(13))], fill=255, width=S(3))
    d.polygon([(c + S(16), c - S(18)), (c + S(4), c - S(14)), (c + S(13), c - S(6))], fill=255)
    return m


def icon_tower(n):
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2)
    for r in range(4):
        y = c + S(12) - r * S(9)
        for k in range(3):
            x = c - S(12) + k * S(12)
            box = [x - S(4.5), y - S(3.5), x + S(4.5), y + S(3.5)]
            if r == 3 and k == 1:
                d.rounded_rectangle(box, radius=S(1.5), fill=255)
            else:
                d.rounded_rectangle(box, radius=S(1.5), outline=255, width=S(1.6))
    return m


def icon_balloon(n):
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2)
    d.ellipse([c - S(12), c - S(19), c + S(12), c + S(9)], outline=255, width=S(2.5))
    d.polygon([(c, c + S(9)), (c - S(3), c + S(13)), (c + S(3), c + S(13))], fill=255)
    pts = [(c + np.sin(t * 2.5) * S(3), c + S(13) + t * S(2.6)) for t in np.linspace(0, 2.2, 12)]
    d.line(pts, fill=255, width=S(1.5), joint="curve")
    d.arc([c - S(7), c - S(14), c + S(1), c - S(4)], 190, 260, fill=255, width=S(2))  # Glanz
    return m


def icon_keno(n):
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2)
    on = {(0, 0), (1, 1), (2, 0), (1, 2)}
    for r in range(3):
        for k in range(3):
            x, y = c + (k - 1) * S(12), c + (r - 1) * S(12)
            box = [x - S(4.5), y - S(4.5), x + S(4.5), y + S(4.5)]
            if (k, r) in on:
                d.ellipse(box, fill=255)
            else:
                d.ellipse(box, outline=255, width=S(1.5))
    return m


def icon_scratch(n):
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2)
    d.rounded_rectangle([c - S(18), c - S(13), c + S(18), c + S(13)], radius=S(4), outline=255, width=S(2))
    pts = [(c - S(13) + i * S(3.2), c - S(5) + (S(5) if i % 2 else 0)) for i in range(9)]
    d.line(pts, fill=255, width=S(2), joint="curve")
    d.text((c + S(10), c + S(5)), "?", font=font(13), fill=255, anchor="mm")
    return m


def icon_wheel_icon(n):
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2)
    d.ellipse([c - S(16), c - S(13), c + S(16), c + S(19)], outline=255, width=S(2.5))
    cy = c + S(3)
    for i in range(8):
        a = np.pi / 4 * i
        d.line([c, cy, c + np.cos(a) * S(14), cy + np.sin(a) * S(14)], fill=255, width=S(1.4))
    d.ellipse([c - S(3), cy - S(3), c + S(3), cy + S(3)], fill=255)
    d.polygon([(c, c - S(11)), (c - S(5), c - S(19)), (c + S(5), c - S(19))], fill=255)  # Zeiger
    return m


def icon_race(n):
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2)
    d.line([(c - S(12), c - S(17)), (c - S(12), c + S(18))], fill=255, width=S(2.5))  # Stange
    for r in range(3):
        for k in range(4):
            x, y = c - S(11) + k * S(6.5), c - S(17) + r * S(6.5)
            box = [x, y, x + S(6.5), y + S(6.5)]
            if (r + k) % 2 == 0:
                d.rectangle(box, fill=255)
    d.rectangle([c - S(11), c - S(17), c + S(15), c + S(2.5)], outline=255, width=S(1.2))
    for k in range(3):  # Tempostriche
        y = c + S(8) + k * S(4)
        d.line([(c - S(4) + k * S(3), y), (c + S(16), y)], fill=255, width=S(1.5))
    return m


def icon_poker(n):
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2)
    d.rounded_rectangle([c - S(13), c - S(18), c + S(13), c + S(18)], radius=S(4), outline=255, width=S(2))
    crown = [(c - S(8), c + S(4)), (c - S(9), c - S(7)), (c - S(4), c - S(2)), (c, c - S(10)), (c + S(4), c - S(2)),
             (c + S(9), c - S(7)), (c + S(8), c + S(4))]
    d.line(crown + [crown[0]], fill=255, width=S(2), joint="curve")
    d.line([(c - S(8), c + S(8)), (c + S(8), c + S(8))], fill=255, width=S(2))
    return m


def icon_baccarat(n):
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2)
    d.rounded_rectangle([c - S(17), c - S(14), c + S(1), c + S(12)], radius=S(3), outline=255, width=S(2))
    d.rounded_rectangle([c - S(4), c - S(11), c + S(17), c + S(16)], radius=S(3), fill=0)
    d.rounded_rectangle([c - S(4), c - S(11), c + S(17), c + S(16)], radius=S(3), outline=255, width=S(2))
    d.text((c + S(6.5), c + S(3)), "9", font=font(17), fill=255, anchor="mm")
    return m


def icon_war(n):
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2)
    for sgn in (1, -1):  # zwei gekreuzte Schwerter
        d.line([(c - sgn * S(15), c - S(15)), (c + sgn * S(10), c + S(10))], fill=255, width=S(2.5))
        hx, hy = c + sgn * S(8), c + S(8)
        d.line([(hx - S(4), hy + sgn * S(4) * 0 + S(4)), (hx + S(4), hy - S(4))] if sgn > 0 else
               [(hx - S(4), hy - S(4)), (hx + S(4), hy + S(4))], fill=255, width=S(2.5))
        d.line([(c + sgn * S(10), c + S(10)), (c + sgn * S(15), c + S(15))], fill=255, width=S(3.5))
    return m


def icon_cups(n):
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2)
    for k in (-1, 0, 1):
        x = c + k * S(13)
        top = c - S(9) if k else c - S(15)  # mittlerer Becher angehoben
        d.polygon([(x - S(3.5), top), (x + S(3.5), top), (x + S(6), top + S(15)), (x - S(6), top + S(15))],
                  outline=255, width=S(2))
    d.ellipse([c - S(3.5), c + S(4), c + S(3.5), c + S(11)], fill=255)  # Kugel unter dem mittleren
    d.line([(c - S(19), c + S(14)), (c + S(19), c + S(14))], fill=255, width=S(1.5))
    return m


def icon_sicbo(n):
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2)
    die(d, c, c - S(9), 8, 3)
    die(d, c - S(9.5), c + S(8.5), 8, 5)
    die(d, c + S(9.5), c + S(8.5), 8, 2)
    return m


def icon_seven(n):
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2)
    die(d, c - S(8), c - S(6), 10, 3, 2.2)
    die(d, c + S(8), c + S(7), 10, 4, 2.2)
    return m


def icon_rps(n):
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2)
    for sgn in (1, -1):  # Schere: zwei Griffe, zwei Klingen
        x = c + sgn * S(8)
        d.ellipse([x - S(5), c + S(6), x + S(5), c + S(16)], outline=255, width=S(2))
        d.line([(x - sgn * S(2), c + S(7)), (c - sgn * S(10), c - S(17))], fill=255, width=S(2.5))
    d.ellipse([c - S(2), c - S(4), c + S(2), c], fill=255)
    return m


def icon_penalty(n):
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2)
    d.line([(c - S(18), c + S(4)), (c - S(18), c - S(14)), (c + S(18), c - S(14)), (c + S(18), c + S(4))],
           fill=255, width=S(2.5), joint="curve")
    for k in range(1, 6):  # Netz
        x = c - S(18) + k * S(6)
        d.line([(x, c - S(14)), (x, c + S(4))], fill=255, width=S(0.8))
    for k in range(1, 3):
        y = c - S(14) + k * S(6)
        d.line([(c - S(18), y), (c + S(18), y)], fill=255, width=S(0.8))
    d.ellipse([c - S(5), c + S(8), c + S(5), c + S(18)], fill=255)
    return m


def icon_chip(n):
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2); r = S(n / 2 - 7)
    d.ellipse([c - r, c - r, c + r, c + r], outline=255, width=S(2))
    d.ellipse([c - r * 0.45, c - r * 0.45, c + r * 0.45, c + r * 0.45], fill=255)
    for i in range(4):
        a = np.pi / 2 * i + np.pi / 4
        d.line([c + np.cos(a) * r * 0.62, c + np.sin(a) * r * 0.62, c + np.cos(a) * r, c + np.sin(a) * r], fill=255, width=S(2))
    return m


def icon_back(n):
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2)
    d.line([(c + S(4), c - S(8)), (c - S(4), c), (c + S(4), c + S(8))], fill=255, width=S(2.5), joint="curve")
    return m


def icon_gear(n):
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2); u = n / 28
    for k in range(8):  # Zaehne
        a = np.pi / 4 * k
        pts = []
        for da, rr in ((-0.22, 7.2), (-0.16, 9.6), (0.16, 9.6), (0.22, 7.2)):
            pts.append((c + np.cos(a + da) * S(rr * u), c + np.sin(a + da) * S(rr * u)))
        d.polygon(pts, fill=255)
    d.ellipse([c - S(7.6 * u), c - S(7.6 * u), c + S(7.6 * u), c + S(7.6 * u)], fill=255)
    d.ellipse([c - S(3.2 * u), c - S(3.2 * u), c + S(3.2 * u), c + S(3.2 * u)], fill=0)
    return m


def logo():
    f = ImageFont.truetype(str(FONTS / "Outfit-700.ttf"), S(38))
    pad = S(14)
    w1 = f.getlength("Mini"); w2 = f.getlength("Casino")
    w, h = int(w1 + w2 + S(6) + 2 * pad), S(46) + 2 * pad
    w -= w % SS; h -= h % SS
    layers = []
    for text, x, color in [("Mini", pad, CYAN), ("Casino", pad + w1 + S(6), PINK)]:
        m = Image.new("L", (w, h), 0)
        ImageDraw.Draw(m).text((x, h / 2), text, font=f, fill=255, anchor="lm")
        layers.append(neon(m, color, glow=1.0, core_white=0.3))
    out = layers[0]
    out.alpha_composite(layers[1])
    return out


# ---------- Slots-Symbole, Kartenfarben, Mines ----------
GOLD = (255, 216, 77)
RED_C = (255, 77, 109)
GREEN = (61, 255, 160)


def sym_seven(n):
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2)
    f = ImageFont.truetype(str(FONTS / "Outfit-700.ttf"), S(n * 0.78))
    d.text((c, c + S(n * 0.02)), "7", font=f, fill=255, anchor="mm")
    return m


def sym_gem(n):
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2); u = n / 56
    top, mid, bot = c - S(13 * u), c - S(4 * u), c + S(16 * u)
    w = max(S(2 * u), SS * 2)
    d.polygon([(c - S(10 * u), top), (c + S(10 * u), top), (c + S(17 * u), mid), (c, bot), (c - S(17 * u), mid)], outline=255, width=w)
    d.line([(c - S(17 * u), mid), (c + S(17 * u), mid)], fill=255, width=w)
    d.line([(c - S(10 * u), top), (c - S(5 * u), mid), (c, bot), (c + S(5 * u), mid), (c + S(10 * u), top)], fill=255, width=w, joint="curve")
    return m


def sym_bell(n):
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2); u = n / 44; w = S(2.2 * u)
    d.arc([c - S(11 * u), c - S(15 * u), c + S(11 * u), c + S(7 * u)], 180, 360, fill=255, width=w)
    d.line([(c - S(11 * u), c - S(4 * u)), (c - S(13 * u), c + S(9 * u)), (c + S(13 * u), c + S(9 * u)), (c + S(11 * u), c - S(4 * u))], fill=255, width=w, joint="curve")
    d.ellipse([c - S(3.5 * u), c + S(10 * u), c + S(3.5 * u), c + S(16 * u)], fill=255)
    d.line([(c, c - S(15 * u)), (c, c - S(18 * u))], fill=255, width=w)
    return m


def sym_star(n):
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2); u = n / 44
    pts = []
    for i in range(10):
        r = S(17 * u) if i % 2 == 0 else S(7.5 * u)
        a = np.pi / 5 * i - np.pi / 2
        pts.append((c + np.cos(a) * r, c + S(1.5 * u) + np.sin(a) * r))
    d.polygon(pts, outline=255, width=S(2.2 * u))
    return m


def sym_cherry(n):
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2); u = n / 44; w = S(2.2 * u)
    for cx, cy in [(c - S(8 * u), c + S(8 * u)), (c + S(7 * u), c + S(10 * u))]:
        d.ellipse([cx - S(6.5 * u), cy - S(6.5 * u), cx + S(6.5 * u), cy + S(6.5 * u)], outline=255, width=w)
    top = (c + S(4 * u), c - S(15 * u))
    d.line([(c - S(8 * u), c + S(2 * u)), (c - S(3 * u), c - S(8 * u)), top], fill=255, width=w, joint="curve")
    d.line([(c + S(7 * u), c + S(4 * u)), (c + S(6 * u), c - S(6 * u)), top], fill=255, width=w, joint="curve")
    d.ellipse([top[0] - S(1 * u), top[1] - S(4 * u), top[0] + S(11 * u), top[1] + S(3 * u)], outline=255, width=w)
    return m


def sym_clover(n):
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2); u = n / 44; w = S(2.2 * u); r = S(6.5 * u)
    for dx, dy in [(0, -8), (0, 8), (-8, 0), (8, 0)]:
        x, y = c + S(dx * u * 0.9), c - S(2 * u) + S(dy * u * 0.9)
        d.ellipse([x - r, y - r, x + r, y + r], outline=255, width=w)
    d.line([(c, c + S(10 * u)), (c + S(4 * u), c + S(18 * u))], fill=255, width=w)
    return m


def sym_bomb(n):
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2); u = n / 24
    d.ellipse([c - S(8 * u), c - S(5 * u), c + S(8 * u), c + S(11 * u)], fill=255)
    d.line([(c + S(4 * u), c - S(4 * u)), (c + S(7 * u), c - S(9 * u))], fill=255, width=S(1.6 * u))
    d.ellipse([c + S(6 * u), c - S(12 * u), c + S(10 * u), c - S(8 * u)], fill=255)
    return m


def suit_shape(kind, n):
    """Kartenfarben als gefuellte Flaechen: 0 Pik, 1 Herz, 2 Karo, 3 Kreuz."""
    m = canvas(n); d = ImageDraw.Draw(m); c = S(n / 2); u = n / 24
    if kind == 1:  # Herz
        r = S(5.6 * u)
        d.ellipse([c - S(11 * u), c - S(9 * u), c - S(11 * u) + 2 * r, c - S(9 * u) + 2 * r], fill=255)
        d.ellipse([c + S(11 * u) - 2 * r, c - S(9 * u), c + S(11 * u), c - S(9 * u) + 2 * r], fill=255)
        d.polygon([(c - S(10.6 * u), c - S(2 * u)), (c + S(10.6 * u), c - S(2 * u)), (c, c + S(10 * u))], fill=255)
    elif kind == 2:  # Karo
        d.polygon([(c, c - S(11 * u)), (c + S(8 * u), c), (c, c + S(11 * u)), (c - S(8 * u), c)], fill=255)
    elif kind == 0:  # Pik
        r = S(5.4 * u)
        d.polygon([(c, c - S(11 * u)), (c + S(10.4 * u), c + S(1 * u)), (c - S(10.4 * u), c + S(1 * u))], fill=255)
        d.ellipse([c - S(10.6 * u), c - S(3 * u), c - S(10.6 * u) + 2 * r, c - S(3 * u) + 2 * r], fill=255)
        d.ellipse([c + S(10.6 * u) - 2 * r, c - S(3 * u), c + S(10.6 * u), c - S(3 * u) + 2 * r], fill=255)
        d.polygon([(c, c + S(2 * u)), (c + S(4 * u), c + S(11 * u)), (c - S(4 * u), c + S(11 * u))], fill=255)
    else:  # Kreuz
        r = S(5 * u)
        for x, y in [(c, c - S(5.5 * u)), (c - S(5.8 * u), c + S(2 * u)), (c + S(5.8 * u), c + S(2 * u))]:
            d.ellipse([x - r, y - r, x + r, y + r], fill=255)
        d.polygon([(c, c), (c + S(4 * u), c + S(11 * u)), (c - S(4 * u), c + S(11 * u))], fill=255)
    return m


# Reihenfolge wie in src/games/roulette_rules.h (WHEEL), im Uhrzeigersinn ab oben
WHEEL = [0, 32, 15, 19, 4, 21, 2, 25, 17, 34, 6, 27, 13, 36, 11, 30, 8, 23, 10, 5, 24, 16, 33, 1, 20, 14, 31, 9,
         22, 18, 29, 7, 28, 12, 35, 3, 26]
RED = {1, 3, 5, 7, 9, 12, 14, 16, 18, 19, 21, 23, 25, 27, 30, 32, 34, 36}


def roulette_wheel(d=180):
    """Rad von oben: Rand, Zahlenring, Faecher, Kegel, Mitte. Fach i liegt bei i * 360/37 Grad ab oben."""
    n = d * SS
    c = n / 2
    R = n / 2
    img = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    dr = ImageDraw.Draw(img)
    step = 360 / 37

    def ring_box(f):
        return [c - R * f, c - R * f, c + R * f, c + R * f]

    num_col = {"r": (214, 36, 92), "b": (24, 24, 44), "g": (10, 170, 112)}
    pocket_col = {"r": (110, 18, 52), "b": (13, 13, 28), "g": (6, 94, 64)}

    def kind(num):
        return "g" if num == 0 else ("r" if num in RED else "b")

    dr.ellipse(ring_box(1.0), fill=(30, 26, 60, 255))           # Rand
    for i, num in enumerate(WHEEL):                               # Zahlenring
        a = i * step - 90
        dr.pieslice(ring_box(0.93), a - step / 2, a + step / 2, fill=num_col[kind(num)] + (255,))
    for i, num in enumerate(WHEEL):                               # Faecher fuer die Kugel
        a = i * step - 90
        dr.pieslice(ring_box(0.77), a - step / 2, a + step / 2, fill=pocket_col[kind(num)] + (255,))
    for i in range(37):                                           # Trennstege
        a = np.radians(i * step - step / 2)
        x0, y0 = c + np.sin(a) * R * 0.62, c - np.cos(a) * R * 0.62
        x1, y1 = c + np.sin(a) * R * 0.93, c - np.cos(a) * R * 0.93
        dr.line([(x0, y0), (x1, y1)], fill=(200, 196, 240, 150), width=S(0.8))
    dr.ellipse(ring_box(0.77), outline=(200, 196, 240, 110), width=S(0.8))

    # Kegel mit weichem Verlauf und vier Speichen
    cone = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    yy, xx = np.mgrid[0:n, 0:n].astype(np.float32)
    dist = np.sqrt((xx - c) ** 2 + (yy - c) ** 2) / R
    t = np.clip((dist - 0.2) / 0.42, 0, 1)
    col = np.stack([16 + 18 * t, 14 + 12 * t, 36 + 30 * t, np.where(dist <= 0.62, 255, 0)], -1).astype(np.uint8)
    cone = Image.fromarray(col, "RGBA")
    img.alpha_composite(cone)
    dr = ImageDraw.Draw(img)
    spokes = Image.new("L", (n, n), 0)
    sd = ImageDraw.Draw(spokes)
    for k in range(4):
        a = np.radians(45 + k * 90)
        sd.line([(c + np.sin(a) * R * 0.2, c - np.cos(a) * R * 0.2), (c + np.sin(a) * R * 0.58, c - np.cos(a) * R * 0.58)],
                fill=255, width=S(1.6))
    img.alpha_composite(neon_big(spokes, CYAN, 0.7))
    # Mitte
    hub = Image.new("L", (n, n), 0)
    ImageDraw.Draw(hub).ellipse(ring_box(0.2), outline=255, width=S(1.6))
    img.alpha_composite(neon_big(hub, PINK, 0.8))
    dr = ImageDraw.Draw(img)
    dr.ellipse(ring_box(0.07), fill=(255, 216, 77, 255))
    # Neonlinie am Rand
    rim = Image.new("L", (n, n), 0)
    ImageDraw.Draw(rim).ellipse(ring_box(0.965), outline=255, width=S(1.4))
    img.alpha_composite(neon_big(rim, PINK, 0.9))

    # Zahlen, nach aussen gedreht
    f = ImageFont.truetype(str(FONTS / "Outfit-700.ttf"), S(9.5))
    for i, num in enumerate(WHEEL):
        txt = Image.new("RGBA", (S(18), S(14)), (0, 0, 0, 0))
        ImageDraw.Draw(txt).text((S(9), S(7)), str(num), font=f, fill=(245, 243, 255, 255), anchor="mm")
        rot = txt.rotate(-i * step, resample=Image.BICUBIC, expand=True)
        a = np.radians(i * step)
        r = R * 0.85
        x, y = c + np.sin(a) * r, c - np.cos(a) * r
        img.alpha_composite(rot, (int(x - rot.width / 2), int(y - rot.height / 2)))

    # ausserhalb des Kreises durchsichtig
    mask = Image.new("L", (n, n), 0)
    ImageDraw.Draw(mask).ellipse(ring_box(1.0), fill=255)
    a = np.minimum(np.asarray(img)[..., 3], np.asarray(mask))
    arr = np.asarray(img).copy()
    arr[..., 3] = a
    return Image.fromarray(arr, "RGBA").resize((d, d), Image.LANCZOS)


def neon_big(mask, color, strength):
    """Wie neon(), aber ohne Verkleinern, fuer Teile, die in ein grosses Bild kommen."""
    blur = np.asarray(mask.filter(ImageFilter.GaussianBlur(2.5 * SS)), np.float32) / 255
    core = np.asarray(mask, np.float32) / 255
    g = np.clip(blur * 1.4 * strength, 0, 1)
    colf = np.array(color, np.float32)
    corec = colf + (255 - colf) * 0.35
    alpha = core + g * (1 - core)
    rgb = (corec * core[..., None] + colf * (g * (1 - core))[..., None]) / np.maximum(alpha, 1e-6)[..., None]
    return Image.fromarray(np.dstack([np.clip(rgb, 0, 255), alpha * 255]).astype(np.uint8), "RGBA")


EDITION_TEXT = "Sunset Edition"  # Schriftzug unter dem Logo, hier aendern


def edition(text=EDITION_TEXT):
    """Neon-Schreibschrift mit Sonnenuntergang-Verlauf von Pink nach Orange."""
    f = ImageFont.truetype(str(FONTS / "Pacifico-Regular.ttf"), S(21))
    pad = S(12)
    l, t, r, b = f.getbbox(text)
    w, h = (r - l) + 2 * pad, (b - t) + 2 * pad
    w += (-w) % SS
    h += (-h) % SS
    m = Image.new("L", (w, h), 0)
    ImageDraw.Draw(m).text((pad - l, pad - t), text, font=f, fill=255)
    core = np.asarray(m, np.float32) / 255
    blur = np.asarray(m.filter(ImageFilter.GaussianBlur(3 * SS)), np.float32) / 255
    wide = np.asarray(m.filter(ImageFilter.GaussianBlur(7 * SS)), np.float32) / 255
    glow = np.clip(blur * 1.1 + wide * 0.5, 0, 1)
    x = np.linspace(0, 1, w)[None, :, None]
    c0, c1 = np.array([255, 79, 163], np.float32), np.array([255, 160, 60], np.float32)
    col = c0 * (1 - x) + c1 * x
    core_col = col + (255 - col) * 0.3
    alpha = core + glow * (1 - core)
    alpha = np.where(alpha < 0.03, 0, alpha)
    rgb = (core_col * core[..., None] + col * (glow * (1 - core))[..., None]) / np.maximum(alpha, 1e-6)[..., None]
    img = Image.fromarray(np.dstack([np.clip(rgb, 0, 255), alpha * 255]).astype(np.uint8), "RGBA")
    return img.resize((w // SS, h // SS), Image.LANCZOS)


def background(w=320, h=240):
    """Dunkler Hintergrund mit violettem Schimmer oben und einem Hauch Cyan unten rechts."""
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    base = np.array([11, 11, 22], np.float32)
    img = np.ones((h, w, 3), np.float32) * base
    d1 = np.sqrt(((x - w * 0.5) / 1.3) ** 2 + (y + 60) ** 2)
    img += np.clip(1 - d1 / 300, 0, 1)[..., None] ** 1.6 * np.array([34, 12, 58], np.float32)
    d2 = np.sqrt((x - w * 1.05) ** 2 + (y - h * 1.1) ** 2)
    img += np.clip(1 - d2 / 220, 0, 1)[..., None] ** 2 * np.array([0, 22, 30], np.float32)
    return img


def write_rgb565(name, rgb):
    """Float-RGB -> RGB565 mit Fehlerstreuung (Floyd-Steinberg), damit keine Stufen sichtbar sind."""
    h, w, _ = rgb.shape
    img = rgb.copy()
    out = np.zeros((h, w), np.uint16)
    levels = np.array([31, 63, 31], np.float32)
    for yy in range(h):
        for xx in range(w):
            old = img[yy, xx]
            q = np.round(np.clip(old, 0, 255) / 255 * levels)
            new = q / levels * 255
            err = old - new
            out[yy, xx] = (int(q[0]) << 11) | (int(q[1]) << 5) | int(q[2])
            if xx + 1 < w: img[yy, xx + 1] += err * 7 / 16
            if yy + 1 < h:
                if xx > 0: img[yy + 1, xx - 1] += err * 3 / 16
                img[yy + 1, xx] += err * 5 / 16
                if xx + 1 < w: img[yy + 1, xx + 1] += err * 1 / 16
    data = out.astype("<u2").tobytes()
    lines = ["  " + ", ".join(f"0x{b:02X}" for b in data[i:i + 32]) + "," for i in range(0, len(data), 32)]
    src = f"""// Erzeugt von tools/make_assets.py, nicht von Hand aendern.
#include "lvgl.h"

static const LV_ATTRIBUTE_MEM_ALIGN uint8_t {name}_map[] = {{
{chr(10).join(lines)}
}};

const lv_image_dsc_t {name} = {{
  .header = {{
    .magic = LV_IMAGE_HEADER_MAGIC,
    .cf = LV_COLOR_FORMAT_RGB565,
    .flags = 0,
    .w = {w},
    .h = {h},
    .stride = {w * 2},
  }},
  .data_size = sizeof({name}_map),
  .data = {name}_map,
}};
"""
    (OUT / f"{name}.c").write_text(src, encoding="utf-8")
    prev = np.zeros((h, w, 3), np.uint8)
    prev[..., 0] = ((out >> 11) & 31) * 255 // 31
    prev[..., 1] = ((out >> 5) & 63) * 255 // 63
    prev[..., 2] = (out & 31) * 255 // 31
    Image.fromarray(prev).save(HERE / "preview" / f"{name}.png")
    print("img", name, w, h)
    return name


# ---------- Ausgabe als LVGL-Bild ----------

def write_image(name, img):
    img = img.convert("RGBA")
    w, h = img.size
    a = np.asarray(img, np.uint8)
    bgra = a[..., [2, 1, 0, 3]].reshape(-1)
    lines = []
    for i in range(0, len(bgra), 24):
        lines.append("  " + ", ".join(f"0x{b:02X}" for b in bgra[i:i + 24]) + ",")
    body = "\n".join(lines)
    src = f"""// Erzeugt von tools/make_assets.py, nicht von Hand aendern.
#include "lvgl.h"

static const LV_ATTRIBUTE_MEM_ALIGN uint8_t {name}_map[] = {{
{body}
}};

const lv_image_dsc_t {name} = {{
  .header = {{
    .magic = LV_IMAGE_HEADER_MAGIC,
    .cf = LV_COLOR_FORMAT_ARGB8888,
    .flags = 0,
    .w = {w},
    .h = {h},
    .stride = {w * 4},
  }},
  .data_size = sizeof({name}_map),
  .data = {name}_map,
}};
"""
    (OUT / f"{name}.c").write_text(src, encoding="utf-8")
    preview = Image.new("RGBA", img.size, (11, 11, 22, 255))
    preview.alpha_composite(img)
    preview.save(HERE / "preview" / f"{name}.png")
    print("img", name, w, h)
    return name


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    (HERE / "preview").mkdir(exist_ok=True)
    images = []
    # Reihenfolge wie ui::GAMES; Farbe im Schachbrett der 4 Spalten (muss zu den Kacheln passen)
    icons = [("img_roulette", icon_roulette), ("img_slots", icon_slots), ("img_blackjack", icon_blackjack),
             ("img_mines", icon_mines), ("img_crash", icon_crash), ("img_hilo", icon_hilo),
             ("img_plinko", icon_plinko), ("img_dice", icon_dice), ("img_coin", icon_coin),
             ("img_limbo", icon_limbo), ("img_tower", icon_tower), ("img_balloon", icon_balloon),
             ("img_keno", icon_keno), ("img_scratch", icon_scratch), ("img_wheel_icon", icon_wheel_icon),
             ("img_race", icon_race), ("img_poker", icon_poker), ("img_baccarat", icon_baccarat),
             ("img_war", icon_war), ("img_cups", icon_cups), ("img_sicbo", icon_sicbo),
             ("img_seven", icon_seven), ("img_rps", icon_rps), ("img_penalty", icon_penalty)]
    for i, (name, fn) in enumerate(icons):
        color = PINK if (i // 4 + i % 4) % 2 == 0 else CYAN
        images.append(write_image(name, tile_icon(neon(fn(56), color))))
    images.append(write_image("img_chip", neon(icon_chip(28), CYAN, glow=0.6)))
    images.append(write_image("img_back", neon(icon_back(28), WHITE, glow=0.35, core_white=0.2)))
    images.append(write_image("img_gear", neon(icon_gear(28), WHITE, glow=0.3, core_white=0.15)))
    images.append(write_image("img_logo", logo()))
    images.append(write_image("img_edition", edition()))
    images.append(write_rgb565("img_bg", background()))
    images.append(write_image("img_wheel", roulette_wheel(180)))
    # Slots: Reihenfolge wie Symbol-Nummern in src/games/slots_rules.h
    slot_syms = [("img_sym_seven", sym_seven, PINK), ("img_sym_gem", sym_gem, CYAN), ("img_sym_bell", sym_bell, GOLD),
                 ("img_sym_star", sym_star, VIOLET), ("img_sym_clover", sym_clover, GREEN), ("img_sym_cherry", sym_cherry, RED_C)]
    for name, fn, color in slot_syms:
        images.append(write_image(name, neon(fn(44), color, glow=0.8)))
    for k, sname in enumerate(["spade", "heart", "diamond", "club"]):
        color = PINK if k in (1, 2) else CYAN
        images.append(write_image(f"img_suit_{sname}_s", neon(suit_shape(k, 14), color, glow=0.0, core_white=0.15)))
        images.append(write_image(f"img_suit_{sname}_l", neon(suit_shape(k, 30), color, glow=0.12, core_white=0.15)))
    images.append(write_image("img_gem_s", neon(sym_gem(26), CYAN, glow=0.8)))
    images.append(write_image("img_bomb_s", neon(sym_bomb(26), RED_C, glow=0.4)))
    if "--no-fonts" not in sys.argv:
        make_fonts()
    decl = ["// Erzeugt von tools/make_assets.py, nicht von Hand aendern.", "#pragma once", '#include "lvgl.h"', ""]
    decl += [f"LV_IMAGE_DECLARE({n});" for n in images]
    decl += [f"LV_FONT_DECLARE({n});" for n, _, _ in FONT_SET]
    (OUT / "assets.h").write_text("\n".join(decl) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
