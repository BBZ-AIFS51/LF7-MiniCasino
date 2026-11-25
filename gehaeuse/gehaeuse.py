"""Schraubenloses Gehaeuse fuer das MiniCasino v12, parametrisch (manifold3d), fuer den X2D mit 0,4-mm-Duese.

    pip install manifold3d numpy matplotlib trimesh
    python gehaeuse/gehaeuse.py              alle Teile auf einer Platte: gehaeuse/druck/gehaeuse.3mf (+ STL, GLB)

Koordinaten im Zusammenbau: x nach rechts, y nach oben, z aus der Vorderseite heraus.
Rueckseite bei z = 0, Vorderseite bei z = D. Alle Masse in mm.

Masse der Bauteile:
  Display ES3C28P (lcdwiki, Zeichnung "ES3C28P_Size"): Platine 86 x 50 x 1,6 mit Ecken R3,5, Loecher 3,2 im Raster
  78 x 42, 4 mm vom Rand; Touchglas 69,2 x 50, Sichtbereich 58,05 x 43,6; Glas vorne bis Platine vorne 4,3;
  Bauteile hinten bis 4,7. microSD-Schlitz an der oberen langen Kante, 1,25-mm-Buchsen (IO, I2C, SPEAKER) seitlich
  an der unteren langen Kante, Stecker kommen von der Kante her. USB-C hinten an der kurzen Kante, Mitte 26,87 mm von der Kante (Vorderansicht),
  Buchse 8,94 x 3,26, ihre Stirn steht 0,4 mm ueber die Platinenkante.
  NFC-Leser PN532 V3: 42,7 x 40,4 x 1,6, Bauteile auf der Rueckseite unter 3 mm.
  Lautsprecher 2030: 30 x 20 x 4,5.

Aufbau (drei Teile, alles gesteckt):
  Front: Wanne aus PETG mit Fenster, Inlays aus PLA (hinterschnitten verankert), zwei Stiften rechts fuer die
    Platine, Nut links fuer die Platinenkante (so sitzt die USB-C-Buchse vorn in der Wand, die Oeffnung ist nur so
    gross wie die Buchse), Rippen fuer den NFC-Leser, Schallschlitze unten.
  Ruecken: schiebt sich von rechts ein (Feder in Nut, untere Flanke 45 Grad, damit alles ohne Stuetzen druckt),
    rastet am Ende ein und bildet mit seinem Endstueck das rechte untere Ende.
  Halter: drueckt den NFC-Leser an die Front und nimmt den Lautsprecher auf, liegt hinten am Ruecken an.
"""
from pathlib import Path
import argparse
import io
import json
import uuid
import zipfile

import numpy as np
from manifold3d import CrossSection, FillRule, JoinType, Manifold
from matplotlib.font_manager import FontProperties
from matplotlib.textpath import TextPath

HERE = Path(__file__).resolve().parent
OUT = HERE / "druck"
FONT = HERE.parent / "firmware" / "tools" / "fonts" / "Outfit-700.ttf"

# ---------- Grundmasse ----------
WALL_S = 2.6         # lange Waende oben und unten, in ihnen laeuft die Nut fuer den Ruecken
WALL_L = 2.0         # linkes Ende (USB-C)
WALL_R = 2.2         # rechtes Ende
FRONT = 1.6          # Frontwand
LIP = 0.3            # Auflage innen am Fensterrand, auf ihr liegt das Touchglas
GAP_Y = 2.5          # Luft ueber und unter der Platine: oben steht die microSD-Karte ueber, unten stecken die 1,25-mm-Stecker seitlich
CLR = 0.15           # Luft in Nut, Feder und Fuehrungen
LID_T = 3.4          # Ruecken
POST = 7.0           # Platz hinter der Platine fuer Bauteile und 1,25-mm-Stecker
PCB_W, PCB_H, PCB_T, PCB_R = 86.0, 50.0, 1.6, 3.5
STACK = 4.3          # Touchglas vorne bis Platine vorne
SKIN_USB = 0.7       # Wand vor der Platinenkante links
NFC_W, NFC_H, NFC_T = 42.7, 40.4, 1.6
NFC_PARTS = 2.95     # Bauteile hinten auf dem NFC-Leser
NFC_GAP_L = 0.9      # Platinenkante bis NFC-Leser
SPK_W, SPK_H, SPK_T = 30.0, 20.0, 4.5

D = LID_T + 0.2 + POST + PCB_T + STACK + LIP + FRONT
W = SKIN_USB + CLR + PCB_W + NFC_GAP_L + NFC_W + 0.35 + WALL_R
H = 2 * WALL_S + 2 * GAP_Y + PCB_H
X0, X1 = -W / 2, W / 2
YI = H / 2 - WALL_S              # Innenseite der langen Waende
R_XY = 6.0                       # Ecken von vorne gesehen
R_IN = PCB_R + 0.25              # Innenecken
EDGE = 1.4                       # Kantenbruch vorne
EDGE_BACK = 0.6                  # Kantenbruch hinten
Z_IN = D - FRONT                 # Innenseite der Front

PCB_X0 = X0 + SKIN_USB + CLR     # USB-Ende der Platine, steckt in der Nut der linken Wand
PCB_X1 = PCB_X0 + PCB_W
PCB_CX = (PCB_X0 + PCB_X1) / 2
Z_PCB_FRONT = D - FRONT - LIP - STACK
Z_PCB_BACK = Z_PCB_FRONT - PCB_T
PINS = [(PCB_X1 - 4, -21.0), (PCB_X1 - 4, 21.0)]   # links haelt die Nut, rechts zwei Stifte

# Sichtbereich, 16,99 mm vom USB-Ende; Fenster 0,4 mm groesser
VA_X0, VA_W, VA_H = PCB_X0 + 16.99, 58.05, 43.6
WIN_W, WIN_H, WIN_CX = VA_W + 0.8, VA_H + 0.8, VA_X0 + VA_W / 2

# USB-C: Mitte 26,87 mm von der Kante, die im Querformat oben liegt; Buchse sitzt hinten auf der Platine
USB_Y = PCB_H / 2 - 26.87
USB_Z = Z_PCB_BACK - 3.26 / 2
USB_FACE = PCB_X0 - 0.4          # Stirn der Buchse
USB_HOLE_W, USB_HOLE_H = 9.4, 3.7  # Buchse 8,94 x 3,26 plus gut 0,2 rundherum

# Stecker unten an der Platine (seitlich, Mitte von rechts gemessen): IO 18,25, I2C 36,1, SPEAKER 49,65.
# Dort hat die untere Wand innen eine Tasche, damit Stecker und Kabelknick Platz haben.
PLUG_X0, PLUG_X1 = PCB_X1 - 56.0, PCB_X1 - 12.0
PLUG_D = 1.6

# Nut fuer den Ruecken: Profil (Tiefe in die Wand, z). Untere Flanke 45 Grad, oben waagerecht.
GZ0, GZ1, GD = 0.7, 3.0, 1.3
SEAM_X = X1 - 5.0                # bis hier reicht die Front unten, rechts davon das Endstueck des Rueckens
GROOVE_X0 = X0 + 7.0             # Nut beginnt hinter der linken Ecke
DETENT_X = SEAM_X - 4.0          # Rastnoppe: nur die letzten 4 mm schleift sie

# NFC-Leser und Halter
NFC_X0 = PCB_X1 + NFC_GAP_L
NFC_CX = NFC_X0 + NFC_W / 2
Z_NFC_BACK = Z_IN - NFC_T
Z_HP1 = Z_NFC_BACK - NFC_PARTS   # Halterplatte vorne
Z_HP0 = Z_HP1 - 1.6              # Halterplatte hinten
Z_LEG = LID_T + 0.2              # Fuesse des Halters, kurz vor dem Ruecken
SPK_CX, SPK_CY = NFC_CX, -YI + 0.85 + 1.2 + (SPK_H + 0.6) / 2
Z_SPK_FACE = Z_HP0 - SPK_T       # Membranseite zeigt zum Ruecken, Schall geht nach unten raus
SLOT_Z0, SLOT_Z1 = Z_LEG + 0.2, Z_SPK_FACE - 0.2


# ---------- Hilfen ----------

def rrect(w, h, r, x=0.0, y=0.0):
    r = max(0.05, min(r, w / 2 - 0.01, h / 2 - 0.01))
    cs = CrossSection.square((w - 2 * r, h - 2 * r), center=True).offset(r, JoinType.Round, circular_segments=64)
    return cs.translate((x, y))


def rect_xy(x0, x1, y0, y1):
    return CrossSection.square((x1 - x0, y1 - y0)).translate((x0, y0))


def ext(cs, z0, z1):
    return Manifold.extrude(cs, z1 - z0).translate((0, 0, z0))


def slab(w, h, r, z0, z1, x=0.0, y=0.0):
    return ext(rrect(w, h, r, x, y), z0, z1)


def box(x0, x1, y0, y1, z0, z1):
    return Manifold.cube((x1 - x0, y1 - y0, z1 - z0)).translate((x0, y0, z0))


def cyl(r, z0, z1, x, y, seg=48):
    return Manifold.cylinder(z1 - z0, r, r, seg).translate((x, y, z0))


def along_x(cs, x0, x1):
    """Profil cs in (y, z) entlang x von x0 bis x1 ziehen."""
    m = Manifold.extrude(cs, x1 - x0)          # Profil in xy, Laenge in z
    t = np.array([[0, 0, 1, x0], [1, 0, 0, 0], [0, 1, 0, 0]], dtype=float)  # (x, y, z) <- (z', x', y')
    return m.transform(t)


def along_y(cs, y0, y1):
    """Profil cs in (x, z) entlang y von y0 bis y1 ziehen."""
    m = Manifold.extrude(cs, y1 - y0)
    t = np.array([[1, 0, 0, 0], [0, 0, -1, y1], [0, 1, 0, 0]], dtype=float)  # (x, y, z) <- (x', y1 - z', y')
    return m.transform(t)


def poly(pts):
    return CrossSection([np.asarray(pts, float)])


def outer_cs(inset=0.0):
    return rrect(W - 2 * inset, H - 2 * inset, R_XY - inset)


def outer_body():
    """Aussenform mit gebrochenen Kanten vorne und hinten."""
    body = ext(outer_cs(), EDGE_BACK, D - EDGE)
    front = ext(outer_cs(EDGE), D - 0.01, D)
    back = ext(outer_cs(EDGE_BACK), 0, 0.01)
    return Manifold.batch_hull([body, front]) + Manifold.batch_hull([body, back])


def cavity_cs(clear=0.0):
    """Innenraum von vorne gesehen, Ecken laufen mit den runden Platinenecken."""
    x0, x1 = X0 + WALL_L + clear, X1 - WALL_R - clear
    return rrect(x1 - x0, 2 * (YI - clear), R_IN - clear, (x0 + x1) / 2, 0)


def pcb_cs(grow=0.0):
    return rrect(PCB_W + 2 * grow, PCB_H + 2 * grow, PCB_R + grow, PCB_CX, 0)


def text_cs(text, height, x, y, tracking=0.6):
    """Schriftzug als Umriss; tracking = zusaetzlicher Abstand zwischen den Buchstaben (sonst druckt die Luecke nicht)."""
    prop = FontProperties(fname=str(FONT))
    cs, prev = CrossSection(), 0
    for i in range(len(text)):
        polys = [np.asarray(p, float) for p in TextPath((0, 0), text[:i + 1], size=height, prop=prop).to_polygons() if len(p) >= 3]
        glyph = polys[prev:]  # die Konturen des neuen Buchstabens kommen hinten dazu
        prev = len(polys)
        if glyph:
            cs = cs + CrossSection(glyph, FillRule.NonZero).translate((i * tracking, 0))
    b = cs.bounds()
    return cs.translate((x - (b[0] + b[2]) / 2, y - (b[1] + b[3]) / 2))


def nfc_icon(cx, cy):
    """Karte mit drei Funkwellen, eigene Zeichnung; Linien mindestens 1,2 breit (drei Duesenbahnen)."""
    card = rrect(12.4, 16.4, 1.8, cx - 6.4, cy) - rrect(9.6, 13.6, 0.8, cx - 6.4, cy)
    shape = card + rrect(4.0, 3.0, 0.6, cx - 8.0, cy + 3.4)
    wedge = poly([(0, 0), (30, -15), (30, 15)])
    for rad in (4.4, 7.2, 10.0):
        ring = CrossSection.circle(rad + 0.7, 96) - CrossSection.circle(rad - 0.7, 96)
        shape = shape + (ring ^ wedge).translate((cx + 1.6, cy))
    return shape


# ---------- Inlays ----------

ICON_Y, MINI_Y, CASINO_Y, TEXT_H = 9.5, -8.6, -18.2, 7.0
ANCHOR = 0.3          # so viel breiter ist das Inlay hinter der sichtbaren Schicht (Hinterschnitt)
INLAY_D, ANCHOR_D = 0.6, 0.4


def inlay_shapes():
    """(Name, Umriss, Filament): Mini weiss, Casino und NFC-Zeichen pink."""
    return [("Mini", text_cs("Mini", TEXT_H, NFC_CX, MINI_Y), 2),
            ("Casino", text_cs("Casino", TEXT_H, NFC_CX, CASINO_Y) + nfc_icon(NFC_CX, ICON_Y), 3)]


def holes(cs):
    """Innenflaechen der Buchstaben (das Loch im o), damit der Anker sie nicht zudeckt."""
    outer = CrossSection()
    for pts in cs.to_polygons():
        pts = np.asarray(pts, float)
        area = 0.5 * np.sum(pts[:, 0] * np.roll(pts[:, 1], -1) - np.roll(pts[:, 0], -1) * pts[:, 1])
        if area > 0:
            outer = outer + CrossSection([pts])
    return outer - cs


def inlay_solid(cs):
    face = ext(cs, D - INLAY_D, D)
    # Anker: 0,3 breiter, enge Luecken zwischen den Buchstaben zu (sonst bleiben duenne PETG-Stege), Innenflaechen frei
    a = cs.offset(ANCHOR + 0.4, JoinType.Round, circular_segments=24).offset(-0.4, JoinType.Round, circular_segments=24)
    anchor = ext(a - holes(cs), D - INLAY_D - ANCHOR_D, D - INLAY_D + 0.01)
    return face + anchor


# ---------- Teile ----------

def groove_profile(grow=0.0):
    """Nutprofil in (Tiefe, z); Tiefe 0 = Innenseite der Wand. grow < 0 ergibt die Feder."""
    pts = [(-3.0, GZ0), (0.0, GZ0), (GD, GZ0 + GD), (GD, GZ1), (-3.0, GZ1)]
    return poly(pts).offset(grow, JoinType.Miter)


def side_profile(cs, side):
    """Profil von (Tiefe, z) auf die Wand oben (side = +1) oder unten (-1) setzen, als (y, z)."""
    return cs.scale((side, 1)).translate((side * YI, 0))


def pin(x, y, interference=0.15):
    """Stift durch das Platinenloch: Schulter als Anschlag, Kern mit drei Quetschrippen, Spitze mit Fase."""
    shoulder = cyl(2.5, Z_PCB_FRONT, Z_IN + 0.01, x, y)
    z_tip = Z_PCB_BACK - 1.2
    core = cyl(1.35, z_tip, Z_PCB_FRONT + 0.1, x, y)
    rib_r = 1.6 + interference / 2
    ribs = Manifold()
    for k in range(3):
        rib = box(-0.4, 0.4, 0, rib_r, Z_PCB_BACK - 0.2, Z_PCB_FRONT)
        ribs = ribs + rib.rotate((0, 0, 120 * k)).translate((x, y, 0))
    ribs = ribs ^ cyl(rib_r, Z_PCB_BACK - 0.2, Z_PCB_FRONT, x, y, 64)
    tip = Manifold.batch_hull([cyl(1.35, z_tip, z_tip + 0.01, x, y), cyl(0.8, z_tip - 0.6, z_tip - 0.59, x, y)])
    return shoulder + core + ribs + tip


def front_shell():
    shell = outer_body() - ext(cavity_cs(), -1, Z_IN)

    # Fenster mit Fase nach aussen
    shell = shell - slab(WIN_W, WIN_H, 1.0, Z_IN - 1, D + 1, WIN_CX, 0)
    shell = shell - Manifold.batch_hull([slab(WIN_W, WIN_H, 1.0, D - 0.9, D - 0.89, WIN_CX, 0),
                                         slab(WIN_W + 2.2, WIN_H + 2.2, 2.1, D + 0.2, D + 0.21, WIN_CX, 0)])
    # Auflage fuer das Touchglas
    ring = rrect(WIN_W + 3.6, WIN_H + 3.6, 2.6, WIN_CX, 0) - rrect(WIN_W + 2.4, WIN_H + 2.4, 2.0, WIN_CX, 0)
    shell = shell + ext(ring, Z_IN - LIP, Z_IN + 0.01)

    # Stifte rechts
    for x, y in PINS:
        shell = shell + pin(x, y)

    # Nut links fuer die Platinenkante. Die Decke der Nut (beim Druck oben) faellt mit 45 Grad ab, dann druckt sie ohne Stuetzen.
    zb, zf = Z_PCB_BACK - CLR, Z_PCB_FRONT + CLR
    xs, xi = X0 + SKIN_USB, X0 + WALL_L + 0.5
    strip = rect_xy(xs - 0.1, X0 + 7.0, -H, H)
    edge2d = CrossSection.batch_hull([pcb_cs(CLR) ^ strip, cavity_cs() ^ strip])  # Huelle: keine Grate in den Ecken
    slot = ext(edge2d, zb, zf)
    wedge = along_y(poly([(xs, zb), (xi, zb - (xi - xs)), (xi, zb)]), -H, H)
    shell = shell - slot - (ext(edge2d, zb - (xi - xs), zb + 0.01) ^ wedge)

    # USB-C: Oeffnung genau um die Buchse, aussen 0,3 mm angefast
    hole = rrect(USB_HOLE_W, USB_HOLE_H, USB_HOLE_H / 2, USB_Y, USB_Z)
    shell = shell - along_x(hole, X0 - 1, X0 + WALL_L + 0.5)
    shell = shell - Manifold.batch_hull([along_x(hole, X0 + 0.3, X0 + 0.31),
                                         along_x(rrect(USB_HOLE_W + 0.8, USB_HOLE_H + 0.8, USB_HOLE_H / 2 + 0.4, USB_Y, USB_Z),
                                                 X0 - 0.1, X0 - 0.09)])

    # Rippen um den NFC-Leser (Ecken), 1,2 hoch auf der Innenseite der Front
    frame = rrect(NFC_W + 0.5 + 1.6, NFC_H + 0.5 + 1.6, 0.6, NFC_CX, 0) - rrect(NFC_W + 0.5, NFC_H + 0.5, 0.1, NFC_CX, 0)
    corners = CrossSection()
    for sx in (-1, 1):
        for sy in (-1, 1):
            corners = corners + rect_xy(-3.5, 3.5, -3.5, 3.5).translate((NFC_CX + sx * NFC_W / 2, sy * NFC_H / 2))
    shell = shell + (ext(frame ^ corners, Z_IN - 1.2, Z_IN + 0.01) ^ ext(cavity_cs(-0.5), 0, D))

    # Tasche in der unteren Wand fuer die seitlichen Stecker, Decke mit 45 Grad (druckt ohne Stuetzen)
    z0, z1 = LID_T + 0.6, Z_PCB_BACK
    pocket = poly([(-1.0, z0), (0.0, z0), (PLUG_D, z0 + PLUG_D), (PLUG_D, z1), (-1.0, z1)])
    shell = shell - along_x(side_profile(pocket, -1), PLUG_X0, PLUG_X1)

    # Schallschlitze unten unter dem Lautsprecher
    for k in range(7):
        x = SPK_CX + (k - 3) * 3.4
        shell = shell - box(x - 0.7, x + 0.7, -H / 2 - 1, -YI + 0.5, SLOT_Z0, SLOT_Z1)

    # Nut fuer die Feder des Rueckens, oben und unten, offen nach rechts
    for s in (-1, 1):
        shell = shell - along_x(side_profile(groove_profile(), s), GROOVE_X0, X1 + 1)
        # Mulde fuer die Rastnoppe in der Nutsohle
        yb = s * (YI + GD - CLR - 0.3)
        shell = shell - cyl(0.75, GZ0 + GD + 0.05, GZ1 - 0.05, DETENT_X, yb, 32)

    # Rechts unten: Platz fuer das Endstueck des Rueckens
    shell = shell - box(SEAM_X, X1 + 1, -H, H, -1, LID_T + 0.1)
    return shell


def lid():
    """Ruecken: Platte mit Feder oben und unten, Rastnoppen und Endstueck, das das rechte untere Ende schliesst."""
    plate2d = cavity_cs(CLR) ^ rect_xy(X0, SEAM_X + 0.5, -H, H)
    plate = ext(plate2d, 0, LID_T)
    tongue = Manifold()
    for s in (-1, 1):
        prof = groove_profile(-CLR) ^ poly([(-0.5, -1), (GD - CLR, -1), (GD - CLR, 5), (-0.5, 5)])
        tongue = tongue + along_x(side_profile(prof, s), GROOVE_X0 + 0.3, SEAM_X + 0.5)
        # Rastnoppe vorn an der Feder: steht 0,3 ueber, rastet in die Mulde
        yb = s * (YI + GD - CLR - 0.3)
        tongue = tongue + (cyl(0.6, GZ0 + GD + 0.15, GZ1 - CLR, DETENT_X, yb, 32)
                           ^ box(DETENT_X - 1, DETENT_X + 1, -H, H, 0, LID_T))
    end = outer_body() ^ box(SEAM_X + 0.05, X1 + 1, -H, H, -1, LID_T)
    return ((plate + tongue) ^ ext(outer_cs(0.01), -1, D)) + end


def holder():
    """Halter fuer NFC-Leser und Lautsprecher: Platte mit Stuetzen nach vorn, Lautsprecherkasten und Fuessen nach hinten."""
    x0, x1 = PCB_X1 + 0.4, X1 - WALL_R - 0.25
    yi = YI - 0.25
    plate2d = rrect(x1 - x0, 2 * yi, R_IN - 0.25, (x0 + x1) / 2, 0)
    for yc in (-yi + 8.5, 0.0):  # Kabeldurchlass links: unten kommen die Kabel von den Steckern
        plate2d = plate2d - rect_xy(x0 - 1, x0 + 3.0, yc - 3.5, yc + 3.5)
    part = ext(plate2d, Z_HP0, Z_HP1)

    # Stuetzen an den Ecken des NFC-Lesers (dort sind keine Bauteile)
    for sx in (-1, 1):
        for sy in (-1, 1):
            cx, cy = NFC_CX + sx * (NFC_W / 2 - 1.6), sy * (NFC_H / 2 - 1.6)
            part = part + box(cx - 1.3, cx + 1.3, cy - 1.3, cy + 1.3, Z_HP1 - 0.01, Z_NFC_BACK - 0.05)

    # Lautsprecherkasten: offen zum Ruecken, unten ein Fenster fuer den Schall
    iw, ih = SPK_W + 0.6, SPK_H + 0.6
    outer = rrect(iw + 2.4, ih + 2.4, 1.6, SPK_CX, SPK_CY)
    inner = rrect(iw, ih, 0.6, SPK_CX, SPK_CY)
    kasten = ext(outer - inner, Z_LEG, Z_HP0 + 0.01)
    kasten = kasten - box(SPK_CX - iw / 2 + 1, SPK_CX + iw / 2 - 1, SPK_CY - ih / 2 - 2, SPK_CY - ih / 2 + 0.1, Z_LEG - 1, Z_SPK_FACE)
    # Kabelschlitze an den kurzen Seiten, direkt unter der Platte
    for sx in (-1, 1):
        kasten = kasten - box(SPK_CX + sx * (iw / 2 + 2) - 1.5, SPK_CX + sx * (iw / 2 + 2) + 1.5,
                              SPK_CY - 2.5, SPK_CY + 2.5, Z_HP0 - 2.2, Z_HP0 + 0.02)
    # Quetschrippen, damit der Lautsprecher stramm sitzt
    for sx in (-1, 1):
        for dy in (-5, 5):
            x = SPK_CX + sx * (iw / 2 - 0.15)
            kasten = kasten + box(x - 0.3, x + 0.3, SPK_CY + dy - 0.4, SPK_CY + dy + 0.4, Z_LEG, Z_HP0 + 0.01)
    part = part + kasten

    # Fuesse an den Ecken der Platte, kurz vor dem Ruecken
    for fx in (x0 + 2.2, x1 - 2.2):
        for fy in (-yi + 2.2, yi - 2.2):
            part = part + box(fx - 1.6, fx + 1.6, fy - 1.6, fy + 1.6, Z_LEG, Z_HP0 + 0.01)
    # Rand oben, links und rechts und eine Rippe in der Mitte: tragen die Platte beim Druck (keine freien Ueberhaenge).
    # Unten bleibt offen (Schall), links Luecken fuer die Kabel.
    ring = plate2d - plate2d.offset(-1.2, JoinType.Miter)
    rim2d = (ring ^ rect_xy(x0 - 1, x1 + 1, SPK_CY + (SPK_H + 0.6) / 2, yi + 1)) \
        + (ring ^ (rect_xy(x0 - 1, x0 + 1.3, -yi, yi) + rect_xy(x1 - 1.3, x1 + 1, -yi, yi)))
    for yc in (-yi + 8.5, 0.0):
        rim2d = rim2d - rect_xy(x0 - 1, x0 + 3.0, yc - 3.5, yc + 3.5)
    rib_y = (SPK_CY + (SPK_H + 0.6) / 2 + 1.2 + yi) / 2
    rim2d = rim2d + rect_xy(x0 + 3.0, x1 - 1.0, rib_y - 0.6, rib_y + 0.6)
    part = part + ext(rim2d, Z_LEG, Z_HP0 + 0.01)
    return part ^ ext(cavity_cs(0.25), 0, D)


# ---------- Druckausrichtung ----------

def settle(m):
    bb = m.bounding_box()
    return m.translate((-(bb[0] + bb[3]) / 2, -(bb[1] + bb[4]) / 2, -bb[2]))


def front_down(m):
    """Front nach unten aufs Bett (Drehung um x, damit oben und unten im Bild bleiben)."""
    return m.rotate((180, 0, 0))


# ---------- Ausgabe ----------

def mesh_arrays(m):
    mesh = m.to_mesh()
    return np.asarray(mesh.vert_properties)[:, :3], np.asarray(mesh.tri_verts)


def write_stl(path, m):
    v, f = mesh_arrays(m)
    tri = v[f]
    nrm = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
    ln = np.linalg.norm(nrm, axis=1, keepdims=True)
    nrm = nrm / np.where(ln == 0, 1, ln)
    data = np.zeros(len(f), dtype=[("n", "<f4", 3), ("v", "<f4", (3, 3)), ("a", "<u2")])
    data["n"], data["v"] = nrm, tri
    with open(path, "wb") as fh:
        fh.write(b"MiniCasino v12".ljust(80, b" "))
        fh.write(np.uint32(len(f)).tobytes())
        fh.write(data.tobytes())


def write_3mf(path, title, items):
    """items: (Objektname, [(Teilname, Manifold, Filament)], x, y); alle Teile eines Objekts liegen schon richtig
    zueinander, das Objekt steht auf z = 0. Ohne Bambu-Kennung (sonst stuerzt Bambu Studio ab);
    Drucker und Filamente nimmt Bambu Studio aus der laufenden Sitzung."""
    def model_xml(objs):
        out = io.StringIO()
        out.write('<?xml version="1.0" encoding="UTF-8"?>\n<model unit="millimeter" xml:lang="en-US" '
                  'xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02" '
                  'xmlns:p="http://schemas.microsoft.com/3dmanufacturing/production/2015/06" requiredextensions="p">\n <resources>\n')
        for oid, (v, f) in objs:
            out.write(f'  <object id="{oid}" p:UUID="{uuid.uuid4()}" type="model">\n   <mesh>\n    <vertices>\n')
            out.write("".join(f'     <vertex x="{x:.4f}" y="{y:.4f}" z="{z:.4f}"/>\n' for x, y, z in v))
            out.write("    </vertices>\n    <triangles>\n")
            out.write("".join(f'     <triangle v1="{a}" v2="{b}" v3="{c}"/>\n' for a, b, c in f))
            out.write("    </triangles>\n   </mesh>\n  </object>\n")
        out.write(" </resources>\n <build/>\n</model>\n")
        return out.getvalue()

    subs, root, cfg, build = [], io.StringIO(), io.StringIO(), []
    root.write('<?xml version="1.0" encoding="UTF-8"?>\n<model unit="millimeter" xml:lang="en-US" '
               'xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02" '
               'xmlns:p="http://schemas.microsoft.com/3dmanufacturing/production/2015/06" requiredextensions="p">\n'
               f' <metadata name="Title">{title}</metadata>\n <metadata name="Designer">FelixTheDev</metadata>\n <resources>\n')
    cfg.write('<?xml version="1.0" encoding="UTF-8"?>\n<config>\n')
    sid = 1000
    for i, (name, parts, x, y) in enumerate(items):
        oid = 1 + i
        comps, cparts = [], []
        for pname, m, filament in parts:
            sid += 1
            subs.append((sid, mesh_arrays(m)))
            comps.append(f'    <component p:path="/3D/Objects/object_1.model" objectid="{sid}" p:UUID="{uuid.uuid4()}" '
                         'transform="1 0 0 0 1 0 0 0 1 0 0 0"/>\n')
            cparts.append(f'    <part id="{sid}" subtype="normal_part">\n      <metadata key="name" value="{pname}"/>\n'
                          '      <metadata key="matrix" value="1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1"/>\n'
                          f'      <metadata key="extruder" value="{filament}"/>\n    </part>\n')
        root.write(f'  <object id="{oid}" p:UUID="{uuid.uuid4()}" type="model">\n   <components>\n' + "".join(comps)
                   + "   </components>\n  </object>\n")
        build.append(f'  <item objectid="{oid}" p:UUID="{uuid.uuid4()}" transform="1 0 0 0 1 0 0 0 1 {x:.3f} {y:.3f} 0" printable="1"/>\n')
        cfg.write(f'  <object id="{oid}">\n    <metadata key="name" value="{name}"/>\n    <metadata key="extruder" value="{parts[0][2]}"/>\n'
                  + "".join(cparts) + "  </object>\n")
    root.write(f' </resources>\n <build p:UUID="{uuid.uuid4()}">\n' + "".join(build) + " </build>\n</model>\n")
    cfg.write("</config>\n")
    ct = ('<?xml version="1.0" encoding="UTF-8"?>\n<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">\n'
          ' <Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>\n'
          ' <Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/>\n</Types>\n')
    rels = ('<?xml version="1.0" encoding="UTF-8"?>\n<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">\n'
            ' <Relationship Target="/3D/3dmodel.model" Id="rel-1" Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/>\n</Relationships>\n')
    mrels = ('<?xml version="1.0" encoding="UTF-8"?>\n<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">\n'
             ' <Relationship Target="/3D/Objects/object_1.model" Id="rel-1" Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/>\n</Relationships>\n')
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as z:
        z.writestr("[Content_Types].xml", ct)
        z.writestr("_rels/.rels", rels)
        z.writestr("3D/3dmodel.model", root.getvalue())
        z.writestr("3D/_rels/3dmodel.model.rels", mrels)
        z.writestr("3D/Objects/object_1.model", model_xml(subs))
        z.writestr("Metadata/model_settings.config", cfg.getvalue())


def build_parts():
    """Alle Teile im Zusammenbau."""
    inlays = [(n, inlay_solid(cs), f) for n, cs, f in inlay_shapes()]
    shell = front_shell()
    for _, m, _ in inlays:
        shell = shell - m
    return {"front": shell, "inlays": inlays, "ruecken": lid(), "halter": holder()}


def thin_spots(m, zs, min_wall=0.6):
    """Stellen duenner als min_wall in waagerechten Schnitten finden (morphologisches Oeffnen)."""
    found = []
    for z in zs:
        cs = m.slice(z)
        opened = cs.offset(-min_wall / 2, JoinType.Miter).offset(min_wall / 2, JoinType.Miter)
        lost = cs - opened
        for piece in lost.decompose():
            if piece.area() > 0.05:
                b = piece.bounds()
                found.append((round(z, 2), round((b[0] + b[2]) / 2, 1), round((b[1] + b[3]) / 2, 1), round(piece.area(), 2)))
    return found


def main():
    argparse.ArgumentParser(description=__doc__).parse_args()
    OUT.mkdir(exist_ok=True)
    print(f"Gehaeuse aussen: {W:.1f} x {H:.1f} x {D:.1f} mm")
    p = build_parts()
    for name in ("front", "ruecken", "halter"):
        m = p[name]
        bodies = sorted(m.decompose(), key=lambda b: -b.volume())
        print(f"  {name:8s} {m.volume() / 1000:5.2f} cm3, {len(bodies)} Koerper",
              [(round(b.volume(), 2), [round(v, 1) for v in b.bounding_box()]) for b in bodies[1:4]])

    # Druckplatte: Front mit der Sichtseite nach unten, Ruecken mit der Aussenseite nach unten, Halter mit den Fuessen nach unten
    def placed(m):
        bb = m.bounding_box()
        return (bb[0] + bb[3]) / 2, (bb[1] + bb[4]) / 2, bb[2]

    fr = front_down(p["front"])
    cx, cy, cz = placed(fr)
    front_parts = [("Gehaeuse", fr.translate((-cx, -cy, -cz)), 1)]
    for n, m, f in p["inlays"]:
        front_parts.append((n, front_down(m).translate((-cx, -cy, -cz)), f))
    lid_m = settle(p["ruecken"])
    hold_m = settle(p["halter"])
    items = [("Front", front_parts, 128.0, 188.0),
             ("Ruecken", [("Ruecken", lid_m, 1)], 128.0, 126.0),
             ("Halter", [("Halter", hold_m, 1)], 128.0, 66.0)]
    write_3mf(OUT / "gehaeuse.3mf", "MiniCasino Gehaeuse", items)
    write_stl(OUT / "front.stl", front_parts[0][1])
    for n, m, _ in front_parts[1:]:
        write_stl(OUT / f"inlay_{n.lower()}.stl", m)
    write_stl(OUT / "ruecken.stl", lid_m)
    write_stl(OUT / "halter.stl", hold_m)
    json.dump({"aussen_mm": [round(W, 1), round(H, 1), round(D, 1)],
               "teile": [{"name": n, "x": x, "y": y} for n, _, x, y in items]},
              open(OUT / "gehaeuse.json", "w", encoding="utf-8"), indent=1, ensure_ascii=False)
    print("geschrieben:", OUT / "gehaeuse.3mf")

    # Pruefung: Teile duerfen sich im Zusammenbau nicht ueberschneiden, Waende nicht zu duenn
    fr0, li, ho = p["front"], p["ruecken"], p["halter"]
    print("Ueberschneidung Front/Ruecken:", round((fr0 ^ li).volume(), 3), "mm3",
          "| Front/Halter:", round((fr0 ^ ho).volume(), 3), "| Ruecken/Halter:", round((li ^ ho).volume(), 3))
    zs = [0.3, 1.0, 2.0, 2.8, 4.5, 7.0, Z_PCB_BACK + 0.5, 13.0, 16.0, D - 1.0]
    print("duenne Stellen Front (z, x, y, Flaeche):", thin_spots(fr0, zs)[:20])
    print("duenne Stellen Ruecken:", thin_spots(li, [0.3, 1.5, 2.5, 3.2])[:20])



if __name__ == "__main__":
    main()
