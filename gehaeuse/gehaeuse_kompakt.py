"""Kompaktes Gehaeuse fuer das MiniCasino: nur das Display, der Kartenleser sitzt in einer eigenen Box.
Parametrisch (manifold3d), baut auf gehaeuse.py auf (gleiche Front, Nut, USB-C-Oeffnung, Schiebe-Ruecken).

    python gehaeuse/gehaeuse_kompakt.py      gehaeuse/druck/kompakt.3mf, STL je Teil, kompakt.json

Was anders ist als in gehaeuse.py:
  - Das Gehaeuse ist nur so gross wie die Platine. Der rechte Teil (NFC-Leser, Lautsprecherfach) faellt weg.
  - Der Lautsprecher klebt mit doppelseitigem Klebeband hinten auf der Platine. So reicht sein Kabel bis zur
    SPEAKER-Buchse. Die Membran zeigt zum Schallgitter im Ruecken. Platz hinter der Platine: Bauteile 4,7,
    Klebeband 1, Lautsprecher bis 13,3 mm.
  - Keine Stifte und keine Saeulen mehr. Rippen an den langen Waenden richten die Platine oben und unten aus,
    links haelt die Nut. Rechts drueckt ein Buegel mit zwei flachen Fuessen auf die Ringe um die beiden
    Platinenloecher (dort sind keine Bauteile, nichts muss ins Loch). Der Buegel steht auf dem Ruecken und
    stoesst links an die Rippen, so schiebt ihn der Ruecken beim Einschieben nicht mit.
  - Schrift "Mini Casino" senkrecht links neben dem Fenster, weiss.
"""
from pathlib import Path
import json

import numpy as np
from manifold3d import CrossSection, JoinType, Manifold

import gehaeuse as g

OUT = g.OUT
SPACE_BACK = 19.0      # Platz hinter der Platine bis zum Ruecken
RGAP = 0.25            # Luft rechts zwischen Platine und Wand
EM = 8.0               # Schriftgroesse (Geviert) fuer "Mini Casino"

# Filamente in Bambu Studio (Reihenfolge nach "AMS synchronisieren"): 1 PETG schwarz, 2 PLA weiss, 3 PLA schwarz
F_BODY, F_TEXT = 3, 2


def setup():
    """Masse setzen, in gehaeuse.py (dessen Hilfen lesen sie dort) und hier."""
    W = g.SKIN_USB + g.CLR + g.PCB_W + RGAP + g.WALL_R
    H = 2 * g.WALL_S + 2 * g.GAP_Y + g.PCB_H
    Z_PCB_BACK = g.LID_T + SPACE_BACK
    Z_PCB_FRONT = Z_PCB_BACK + g.PCB_T
    D = Z_PCB_FRONT + g.STACK + g.LIP + g.FRONT
    X0, X1 = -W / 2, W / 2
    YI = H / 2 - g.WALL_S
    Z_IN = D - g.FRONT
    PCB_X0 = X0 + g.SKIN_USB + g.CLR
    PCB_X1 = PCB_X0 + g.PCB_W
    PCB_CX = (PCB_X0 + PCB_X1) / 2
    VA_X0 = PCB_X0 + 16.99
    WIN_W, WIN_H, WIN_CX = g.VA_W + 0.8, g.VA_H + 0.8, VA_X0 + g.VA_W / 2
    USB_Y = g.PCB_H / 2 - 26.87
    USB_Z = Z_PCB_BACK - 3.26 / 2
    USB_FACE = PCB_X0 - 0.4
    PLUG_X0, PLUG_X1 = PCB_X1 - 56.0, PCB_X1 - 12.0
    SEAM_X = X1 - 5.0
    GROOVE_X0 = X0 + 7.0
    DETENT_X = SEAM_X - 4.0
    NFC = False
    SPK_CX, SPK_CY = PCB_CX, 0.0
    # Schrift: Mitte des Streifens zwischen Kantenbruch links und der Fase am Fenster
    TEXT_CX = ((X0 + g.EDGE) + (WIN_CX - (WIN_W + 2.2) / 2)) / 2
    vals = {k: v for k, v in locals().items() if k.isupper()}
    g.__dict__.update(vals)
    globals().update(vals)


setup()


# ---------- Teile ----------

def rib(x0, x1, side, z_lo):
    """Rippe an einer langen Wand. Vorn (ab kurz vor der Platinenrueckseite) liegt sie mit 0,15 Luft an der
    Platinenkante, weiter hinten steht sie 0,45 zurueck, damit die Platine beim Einlegen nicht klemmt."""
    d_face = YI - (g.PCB_H / 2 + g.CLR)
    d_back = YI - (g.PCB_H / 2 + 0.6)
    zf = Z_PCB_BACK - 0.5
    pts = [(-d_back, z_lo), (0.5, z_lo), (0.5, Z_IN + 0.01), (-d_face, Z_IN + 0.01),
           (-d_face, zf), (-d_back, zf - (d_face - d_back))]
    return g.along_x(g.side_profile(g.poly(pts), side), x0, x1)


RIB_R = (PCB_X1 - 11.0, PCB_X1 - 7.2)    # rechts: richtet aus und ist Anschlag fuer den Buegel
RIB_L = (PCB_X0 + 7.0, PCB_X0 + 11.0)    # links: richtet nur aus


def front_shell():
    shell = g.outer_body() - g.ext(g.cavity_cs(), -1, Z_IN)

    # Fenster mit Fase nach aussen, Auflage fuer das Touchglas (wie gehaeuse.py)
    shell = shell - g.slab(WIN_W, WIN_H, 1.0, Z_IN - 1, D + 1, WIN_CX, 0)
    shell = shell - Manifold.batch_hull([g.slab(WIN_W, WIN_H, 1.0, D - 0.9, D - 0.89, WIN_CX, 0),
                                         g.slab(WIN_W + 2.2, WIN_H + 2.2, 2.1, D + 0.2, D + 0.21, WIN_CX, 0)])
    ring = g.rrect(WIN_W + 3.6, WIN_H + 3.6, 2.6, WIN_CX, 0) - g.rrect(WIN_W + 2.4, WIN_H + 2.4, 2.0, WIN_CX, 0)
    shell = shell + g.ext(ring, Z_IN - g.LIP, Z_IN + 0.01)

    # Rippen oben und unten: rechts von der Rueckenauflage bis zur Front, links nur um die Platine herum
    for s in (-1, 1):
        shell = shell + rib(*RIB_R, s, g.LID_T + 0.3)
        shell = shell + rib(*RIB_L, s, Z_PCB_BACK - 1.6)

    # Nut links fuer die Platinenkante (wie gehaeuse.py)
    zb, zf = Z_PCB_BACK - g.CLR, Z_PCB_FRONT + 0.1
    xs, xm, lead = X0 + g.SKIN_USB, X0 + g.WALL_L - 0.3, 1.0
    strip = g.rect_xy(xs - 0.1, X0 + 7.0, -H, H)
    edge2d = CrossSection.batch_hull([g.pcb_cs(g.CLR) ^ strip, g.cavity_cs() ^ strip])
    slot = g.ext(edge2d, zb, zf)
    wedge = g.along_y(g.poly([(xm, zb), (xm + lead, zb - lead), (xm + lead, zb)]), -H, H)
    shell = shell - slot - (g.ext(edge2d, zb - lead, zb + 0.01) ^ wedge)

    # USB-C (wie gehaeuse.py)
    hole = g.rrect(g.USB_HOLE_W, g.USB_HOLE_H, g.USB_HOLE_H / 2, USB_Y, USB_Z)
    shell = shell - g.along_x(hole, X0 - 1, X0 + g.WALL_L + 0.5)
    shell = shell - Manifold.batch_hull([g.along_x(hole, X0 + 0.3, X0 + 0.31),
                                         g.along_x(g.rrect(g.USB_HOLE_W + 0.8, g.USB_HOLE_H + 0.8, g.USB_HOLE_H / 2 + 0.4,
                                                           USB_Y, USB_Z), X0 - 0.1, X0 - 0.09)])

    # Tasche in der unteren Wand fuer die seitlichen Stecker (SPEAKER), Decke 45 Grad
    z0, z1 = max(g.LID_T + 0.6, Z_PCB_BACK - 6.5), Z_PCB_BACK
    pocket = g.poly([(-1.0, z0), (0.0, z0), (g.PLUG_D, z0 + g.PLUG_D), (g.PLUG_D, z1), (-1.0, z1)])
    shell = shell - g.along_x(g.side_profile(pocket, -1), PLUG_X0, PLUG_X1)

    # Nut fuer die Feder des Rueckens, Mulden fuer die Rastnoppen, Platz fuer das Endstueck (wie gehaeuse.py)
    for s in (-1, 1):
        shell = shell - g.along_x(g.side_profile(g.groove_profile(), s), GROOVE_X0, X1 + 1)
        yb = s * (YI + g.GD - g.CLR - 0.3)
        shell = shell - g.cyl(0.75, g.GZ0 + g.GD + 0.05, g.GZ1 - 0.05, DETENT_X, yb, 32)
    shell = shell - g.box(SEAM_X, X1 + 1, -H, H, -1, g.LID_T + 0.1)
    return shell


def lid():
    """Ruecken wie in gehaeuse.py, das Schallgitter liegt mittig hinter der Platine und ist groesser,
    damit es den Lautsprecher auch trifft, wenn er nicht genau in der Mitte klebt."""
    plate2d = g.cavity_cs(g.CLR) ^ g.rect_xy(X0, SEAM_X + 0.5, -H, H)
    plate = g.ext(plate2d, 0, g.LID_T)
    tongue = Manifold()
    for s in (-1, 1):
        prof = g.groove_profile(-g.CLR) ^ g.poly([(-0.5, -1), (g.GD - g.CLR, -1), (g.GD - g.CLR, 5), (-0.5, 5)])
        tongue = tongue + g.along_x(g.side_profile(prof, s), GROOVE_X0 + 0.3, SEAM_X + 0.5)
        yb = s * (YI + g.GD - g.CLR - 0.3)
        tongue = tongue + (g.cyl(0.6, g.GZ0 + g.GD + 0.15, g.GZ1 - g.CLR, DETENT_X, yb, 32)
                           ^ g.box(DETENT_X - 1, DETENT_X + 1, -H, H, 0, g.LID_T))
    end = g.outer_body() ^ g.box(SEAM_X + 0.05, X1 + 1, -H, H, -1, g.LID_T)
    lid_m = ((plate + tongue) ^ g.ext(g.outer_cs(0.01), -1, D)) + end
    grille = CrossSection()
    for k in range(-4, 5):
        x = SPK_CX + k * 3.0
        length = 2 * 15.0 * np.sqrt(max(0.0, 1 - (k * 3.0 / 13.6) ** 2))
        grille = grille + g.rrect(1.4, max(length, 4.0), 0.7, x, SPK_CY)
    return lid_m - g.ext(grille, -1, g.LID_T + 1)


POST_X = (PCB_X1 - 6.5, PCB_X1 - 1.0)   # Fuesse auf den Ringen um die Loecher (Loch 4 mm vom Rand)
POST_Y = (18.5, 23.5)


def holder():
    """Buegel: Steg auf dem Ruecken, ganze Breite, rechts an der Wand, links an den Rippen.
    Darauf zwei Pfosten, deren flache Fuesse die Platine an die Front druecken."""
    z0 = g.LID_T + 0.1
    zb = z0 + 2.4
    xl, xr = RIB_R[1] + 0.2, X1 - g.WALL_R - 0.25
    part = g.ext(g.rect_xy(xl, xr + 1, -H, H), z0, zb)
    for s in (-1, 1):
        y0, y1 = sorted((s * POST_Y[0], s * POST_Y[1]))
        cs = g.rrect(POST_X[1] - POST_X[0], y1 - y0, 1.0, (POST_X[0] + POST_X[1]) / 2, (y0 + y1) / 2)
        part = part + g.ext(cs, zb - 0.01, Z_PCB_BACK)
    return part ^ g.ext(g.cavity_cs(0.25), 0, D)


def inlay_shapes():
    """Ein Schriftzug, senkrecht von unten nach oben gelesen, Oberkanten der Buchstaben zur Aussenkante."""
    cs = g.text_cs("Mini Casino", EM, 0.0, 0.0, 0.6)
    return [("Weiss", cs.rotate(90).translate((TEXT_CX, 0.0)), F_TEXT)]


def build_parts():
    inlays = [(n, g.inlay_solid(cs), f) for n, cs, f in inlay_shapes()]
    shell = front_shell()
    for _, m, _ in inlays:
        shell = shell - m
    return {"front": shell, "inlays": inlays, "ruecken": lid(), "halter": holder()}


# ---------- Pruefung ----------

def proxies():
    """Ersatzkoerper fuer Platine, Touchglas, USB-C-Buchse und Lautsprecher (gross angenommen: 34 x 46 x 13,3)."""
    pcb = g.ext(g.pcb_cs(), Z_PCB_BACK, Z_PCB_FRONT)
    glass = g.box(PCB_X0 + 11.4, PCB_X0 + 80.6, -25.0, 25.0, Z_PCB_FRONT, Z_IN - g.LIP)
    usb = g.box(USB_FACE, USB_FACE + 7.5, USB_Y - 4.47, USB_Y + 4.47, Z_PCB_BACK - 3.26, Z_PCB_BACK)
    spk_top = Z_PCB_BACK - 4.7 - 1.0
    spk = g.box(PCB_CX - 17.0, PCB_CX + 17.0, -23.0, 23.0, spk_top - 13.3, spk_top)
    return {"platine": pcb, "glas": glass, "usb": usb, "lautsprecher": spk}


def check(p):
    print(f"aussen {W:.1f} x {H:.1f} x {D:.1f} mm, Platine hinten bei z = {Z_PCB_BACK:.2f}")
    for name in ("front", "ruecken", "halter"):
        m = p[name]
        bodies = m.decompose()
        print(f"  {name:8s} {m.volume() / 1000:5.2f} cm3, {len(bodies)} Koerper")
    for _, m, _ in p["inlays"]:
        print(f"  inlay    {m.volume():6.1f} mm3, {len(m.decompose())} Koerper")
    parts = {"front": p["front"], "ruecken": p["ruecken"], "halter": p["halter"]}
    names = list(parts)
    for i in range(len(names)):
        for j in range(i + 1, len(names)):
            v = (parts[names[i]] ^ parts[names[j]]).volume()
            print(f"  Ueberschneidung {names[i]}/{names[j]}: {v:.3f} mm3")
    for pn, pm in proxies().items():
        for name, m in parts.items():
            v = (pm ^ m).volume()
            if v > 0.001:
                print(f"  !! {pn} stoesst an {name}: {v:.3f} mm3")
    zs = [0.3, 1.0, 2.0, 2.8, 4.5, 8.0, 15.0, Z_PCB_BACK - 0.3, Z_PCB_BACK + 0.5, Z_PCB_FRONT + 0.05, Z_IN - 0.5, D - 1.0]
    print("  duenne Stellen Front:", g.thin_spots(p["front"], zs)[:12])
    print("  duenne Stellen Ruecken:", g.thin_spots(p["ruecken"], [0.3, 1.5, 2.5, 3.2])[:12])
    print("  duenne Stellen Halter:", g.thin_spots(p["halter"], [g.LID_T + 0.4, g.LID_T + 2.0, 10.0, Z_PCB_BACK - 0.3])[:12])


def print_pose(p):
    fr = g.front_down(p["front"])
    bb = fr.bounding_box()
    c = (-(bb[0] + bb[3]) / 2, -(bb[1] + bb[4]) / 2, -bb[2])
    front = [("Gehaeuse", fr.translate(c), F_BODY)] + [(n, g.front_down(m).translate(c), f) for n, m, f in p["inlays"]]
    return front, g.settle(p["ruecken"]), g.settle(p["halter"])


def main():
    OUT.mkdir(exist_ok=True)
    p = build_parts()
    check(p)
    front, lid_m, hold_m = print_pose(p)
    g.write_stl(OUT / "kompakt_front.stl", front[0][1])
    g.write_stl(OUT / "kompakt_inlay.stl", front[1][1])
    g.write_stl(OUT / "kompakt_ruecken.stl", lid_m)
    g.write_stl(OUT / "kompakt_buegel.stl", hold_m)
    items = [("Front", front, 130.0, 170.0),
             ("Ruecken", [("Ruecken", lid_m, F_BODY)], 230.0, 170.0),
             ("Buegel", [("Buegel", hold_m, F_BODY)], 180.0, 85.0)]
    g.write_3mf(OUT / "kompakt.3mf", "MiniCasino kompakt", items)
    json.dump({"aussen_mm": [round(W, 1), round(H, 1), round(D, 1)],
               "teile": [{"name": n, "x": x, "y": y} for n, _, x, y in items]},
              open(OUT / "kompakt.json", "w", encoding="utf-8"), indent=1, ensure_ascii=False)
    print("geschrieben:", OUT / "kompakt.3mf")
    return p


if __name__ == "__main__":
    main()
