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
    ("font_text12", "Outfit-500.ttf", 12),
    ("font_text14", "Outfit-500.ttf", 14),
    ("font_text16", "Outfit-500.ttf", 16),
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
    icons = [("img_roulette", icon_roulette, PINK), ("img_slots", icon_slots, CYAN), ("img_blackjack", icon_blackjack, PINK),
             ("img_mines", icon_mines, CYAN), ("img_crash", icon_crash, PINK), ("img_hilo", icon_hilo, CYAN)]
    for name, fn, color in icons:
        images.append(write_image(name, neon(fn(56), color)))
    images.append(write_image("img_chip", neon(icon_chip(28), CYAN, glow=0.6)))
    images.append(write_image("img_back", neon(icon_back(28), WHITE, glow=0.35, core_white=0.2)))
    images.append(write_image("img_logo", logo()))
    images.append(write_rgb565("img_bg", background()))
    if "--no-fonts" not in sys.argv:
        make_fonts()
    decl = ["// Erzeugt von tools/make_assets.py, nicht von Hand aendern.", "#pragma once", '#include "lvgl.h"', ""]
    decl += [f"LV_IMAGE_DECLARE({n});" for n in images]
    decl += [f"LV_FONT_DECLARE({n});" for n, _, _ in FONT_SET]
    (OUT / "assets.h").write_text("\n".join(decl) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
