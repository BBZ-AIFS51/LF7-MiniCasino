"""Schraubenloses Gehaeuse fuer das MiniCasino v12, parametrisch (manifold3d), fuer den X2D mit 0,4-mm-Duese.

    pip install manifold3d numpy matplotlib trimesh
    python gehaeuse/gehaeuse.py              beide Varianten (mit und ohne NFC-Leser): gehaeuse/druck/gehaeuse_*.3mf,
                                             STL je Teil, und druck/nachdruck.3mf (beide Fronten und Halter,
                                             Ruecken ohne NFC) fuer den naechsten Druck

Koordinaten im Zusammenbau: x nach rechts, y nach oben, z aus der Vorderseite heraus.
Rueckseite bei z = 0, Vorderseite bei z = D. Alle Masse in mm.

Masse der Bauteile:
  Display ES3C28P (lcdwiki, Zeichnung "ES3C28P_Size"): Platine 86 x 50 x 1,6 mit Ecken R3,5, Loecher 3,2 im Raster
  78 x 42, 4 mm vom Rand; Touchglas 69,2 x 50, Sichtbereich 58,05 x 43,6; Glas vorne bis Platine vorne 4,3;
  Bauteile hinten bis 4,7. microSD-Schlitz an der oberen langen Kante, 1,25-mm-Buchsen (IO, I2C, SPEAKER) seitlich
  an der unteren langen Kante, Stecker kommen von der Kante her. USB-C hinten an der kurzen Kante, Mitte 26,87 mm von der Kante (Vorderansicht),
  Buchse 8,94 x 3,26, ihre Stirn steht 0,4 mm ueber die Platinenkante.
  NFC-Leser PN532 V3: 42,7 x 40,4 x 1,6, Bauteile auf der Rueckseite unter 3 mm.
  Lautsprecher aus dem Display-Set: rund 44 x 33 x 12 (aus Felix' Video am Steckbrett-Raster geschaetzt),
  geschlossenes Gehaeuse mit Klebestreifen hinten.

Aufbau (drei Teile, alles gesteckt):
  Front: Wanne aus PETG mit Fenster, Inlays aus PLA (hinterschnitten verankert), zwei Stiften rechts fuer die
    Platine (richten nur aus, ohne Quetschrippen), Nut links fuer die Platinenkante (so sitzt die USB-C-Buchse vorn
    in der Wand, die Oeffnung ist nur so gross wie die Buchse), Rippen fuer den NFC-Leser.
  Ruecken: schiebt sich von rechts ein (Feder in Nut, untere Flanke 45 Grad, damit alles ohne Stuetzen druckt),
    rastet am Ende ein und bildet mit seinem Endstueck das rechte untere Ende.
  Halter (PLA): drueckt den NFC-Leser an die Front und mit zwei Saeulen das rechte Ende der Display-Platine
    (links haelt die Nut), damit beim Tippen nichts nachgibt. Hinten klebt der Lautsprecher in einem Fach, die
    Membran zeigt zum Schallgitter im Ruecken. Der Lautsprecher bestimmt die Tiefe des Gehaeuses.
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
PCB_W, PCB_H, PCB_T, PCB_R = 86.0, 50.0, 1.6, 3.5
STACK = 4.3          # Touchglas vorne bis Platine vorne
SKIN_USB = 0.7       # Wand vor der Platinenkante links
NFC_W, NFC_H, NFC_T = 42.7, 40.4, 1.6
NFC_PARTS = 2.95     # Bauteile hinten auf dem NFC-Leser
NFC_GAP_L = 0.9      # Platinenkante bis NFC-Leser
SPK_W, SPK_H, SPK_T = 35.0, 46.0, 12.8   # Fach fuer den Lautsprecher (x, y, Tiefe), gut 1 mm Luft rundum
PLATE_T = 1.6        # Halterplatte

LEG_GAP = 0.15                   # Luft zwischen Ruecken und Halter
R_XY = 6.0                       # Ecken von vorne gesehen
R_IN = PCB_R + 0.25              # Innenecken
EDGE = 1.4                       # Kantenbruch vorne
EDGE_BACK = 0.6                  # Kantenbruch hinten
PIN_R, PIN_TIP = 1.4, 1.3        # Stift im Loch 3,2 mit 0,2 Luft; so weit steht die Spitze hinten ueber

# Sichtbereich, 16,99 mm vom USB-Ende; Fenster 0,4 mm groesser
VA_W, VA_H = 58.05, 43.6
# USB-C-Buchse 8,94 x 3,26, Oeffnung gut 0,2 groesser
USB_HOLE_W, USB_HOLE_H = 9.4, 3.7
# Stecker unten an der Platine (seitlich, Mitte von rechts gemessen): IO 18,25, I2C 36,1, SPEAKER 49,65.
# Dort hat die untere Wand innen eine Tasche, damit Stecker und Kabelknick Platz haben.
PLUG_D = 1.6
# Nut fuer den Ruecken: Profil (Tiefe in die Wand, z). Untere Flanke 45 Grad, oben waagerecht.
GZ0, GZ1, GD = 0.7, 3.0, 1.3
CABLE_Y = (-12.0, 0.0)           # Kabeldurchlaesse links im Halter (NFC-Kabel nach vorn, Lautsprecherkabel nach hinten)


def setup(nfc=True):
    """Alle abgeleiteten Masse einer Variante setzen.
    Mit NFC: rechts vorn der NFC-Leser, dahinter der Lautsprecher (133 x 60,2 x 24,1).
    Ohne NFC: rechts nur der Lautsprecher, direkt hinter der Front, das Gehaeuse wird schmaler und duenner."""
    NFC = nfc
    if nfc:
        ZONE = NFC_GAP_L + NFC_W + 0.35                      # rechts neben der Platine
        D = LID_T + LEG_GAP + SPK_T + PLATE_T + NFC_PARTS + NFC_T + FRONT
    else:
        ZONE = 0.4 + 1.6 + SPK_W + 1.6 + 0.25                 # Halter: Luft, Rand, Fach, Rand, Luft
        D = LID_T + LEG_GAP + SPK_T + PLATE_T + FRONT
    POST = D - (LID_T + LEG_GAP + PCB_T + STACK + LIP + FRONT)   # Platz hinter der Platine (Bauteile bis 4,7, Kabel)
    W = SKIN_USB + CLR + PCB_W + ZONE + WALL_R
    H = 2 * WALL_S + 2 * GAP_Y + PCB_H
    X0, X1 = -W / 2, W / 2
    YI = H / 2 - WALL_S              # Innenseite der langen Waende
    Z_IN = D - FRONT                 # Innenseite der Front

    PCB_X0 = X0 + SKIN_USB + CLR     # USB-Ende der Platine, steckt in der Nut der linken Wand
    PCB_X1 = PCB_X0 + PCB_W
    PCB_CX = (PCB_X0 + PCB_X1) / 2
    Z_PCB_FRONT = D - FRONT - LIP - STACK
    Z_PCB_BACK = Z_PCB_FRONT - PCB_T
    PINS = [(PCB_X1 - 4, -21.0), (PCB_X1 - 4, 21.0)]   # links haelt die Nut, rechts zwei Stifte

    VA_X0 = PCB_X0 + 16.99
    WIN_W, WIN_H, WIN_CX = VA_W + 0.8, VA_H + 0.8, VA_X0 + VA_W / 2

    # USB-C: Mitte 26,87 mm von der Kante, die im Querformat oben liegt; Buchse sitzt hinten auf der Platine
    USB_Y = PCB_H / 2 - 26.87
    USB_Z = Z_PCB_BACK - 3.26 / 2
    USB_FACE = PCB_X0 - 0.4          # Stirn der Buchse, steht 0,4 ueber die Platinenkante

    PLUG_X0, PLUG_X1 = PCB_X1 - 56.0, PCB_X1 - 12.0

    SEAM_X = X1 - 5.0                # bis hier reicht die Front unten, rechts davon das Endstueck des Rueckens
    GROOVE_X0 = X0 + 7.0             # Nut beginnt hinter der linken Ecke
    DETENT_X = SEAM_X - 4.0          # Rastnoppe: nur die letzten 4 mm schleift sie

    # NFC-Leser und Halter
    HX0, HX1 = PCB_X1 + 0.4, X1 - WALL_R - 0.25            # Halter in x
    NFC_X0 = PCB_X1 + NFC_GAP_L
    NFC_CX = NFC_X0 + NFC_W / 2
    Z_NFC_BACK = Z_IN - NFC_T
    Z_HP1 = Z_NFC_BACK - NFC_PARTS if nfc else Z_IN       # Halterplatte vorne
    Z_HP0 = Z_HP1 - PLATE_T                               # Halterplatte hinten
    Z_LEG = LID_T + LEG_GAP                               # Unterkante des Halters, kurz vor dem Ruecken
    SPK_CX = NFC_CX if nfc else HX0 + 1.6 + SPK_W / 2     # Lautsprecher laengs (44 mm in y)
    SPK_CY = 0.0
    Z_SPK_FACE = Z_HP0 - 12.2        # Membranseite (bei 12,2 mm Dicke), zeigt zum Schallgitter im Ruecken
    TEXT_CX = NFC_CX if nfc else (WIN_CX + WIN_W / 2 + X1 - 1.0) / 2   # Schrift rechts vom Fenster
    globals().update({k: v for k, v in locals().items() if k.isupper()})


setup(True)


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

TEXT_H, EDITION_H = 7.0, 5.0   # Schriftgroesse (Geviert) fuer Mini/Casino und die Edition-Zeile
ANCHOR = 0.3          # so viel breiter ist das Inlay hinter der sichtbaren Schicht (Hinterschnitt)
INLAY_D, ANCHOR_D = 0.6, 0.4


def inlay_shapes():
    """(Name, Umriss, Filament): weiss sind Mini und die Edition-Zeile, pink Casino und das NFC-Zeichen.
    Mit NFC: "Multi Edition" (mehrere Konten per Karte), ohne NFC: "Pocket Edition", dort ist die Schrift groesser."""
    def edition(txt, y):
        # klein gesetzt, darum 0,15 fetter: so bleibt jeder Strich ueber 0,8 mm (zwei Duesenbahnen)
        return text_cs(txt, EDITION_H, TEXT_CX, y, 0.45).offset(0.15, JoinType.Round, circular_segments=16)

    if NFC:
        white = text_cs("Mini", TEXT_H, TEXT_CX, -3.0) + edition("Multi Edition", -20.5)
        pink = text_cs("Casino", TEXT_H, TEXT_CX, -12.0) + nfc_icon(TEXT_CX, 12.5)
    else:
        white = text_cs("Mini", 8.5, TEXT_CX, 10.5) + edition("Pocket Edition", -10.0)
        pink = text_cs("Casino", 8.5, TEXT_CX, -0.5)
    return [("Weiss", white, 2), ("Pink", pink, 3)]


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


def pin(x, y):
    """Stift durch das Platinenloch: Schulter als Anschlag, Kern mit Luft, Spitze als Kegel zum Einfaedeln.
    Der Stift richtet nur aus; festgehalten wird die Platine vom Halter (Saeulen von hinten)."""
    shoulder = cyl(2.5, Z_PCB_FRONT, Z_IN + 0.01, x, y)
    z_cone = Z_PCB_BACK - 0.3
    core = cyl(PIN_R, z_cone, Z_PCB_FRONT + 0.1, x, y)
    tip = Manifold.batch_hull([cyl(PIN_R, z_cone, z_cone + 0.01, x, y),
                               cyl(0.8, Z_PCB_BACK - PIN_TIP, Z_PCB_BACK - PIN_TIP + 0.01, x, y)])
    return shoulder + core + tip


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

    # Nut links fuer die Platinenkante. Hinten flach: dort stuetzt sie die Platine, wenn man aufs Display drueckt
    # (vorher fiel sie mit 45 Grad ab, die Platine hatte Spiel). Beim Druck ist das 1 mm Ueberhang, das geht.
    # An der Oeffnung 45 Grad angefast zum Einfaedeln.
    zb, zf = Z_PCB_BACK - CLR, Z_PCB_FRONT + 0.1
    xs, xm, lead = X0 + SKIN_USB, X0 + WALL_L - 0.3, 1.0
    strip = rect_xy(xs - 0.1, X0 + 7.0, -H, H)
    edge2d = CrossSection.batch_hull([pcb_cs(CLR) ^ strip, cavity_cs() ^ strip])  # Huelle: keine Grate in den Ecken
    slot = ext(edge2d, zb, zf)
    wedge = along_y(poly([(xm, zb), (xm + lead, zb - lead), (xm + lead, zb)]), -H, H)
    shell = shell - slot - (ext(edge2d, zb - lead, zb + 0.01) ^ wedge)

    # USB-C: Oeffnung genau um die Buchse, aussen 0,3 mm angefast
    hole = rrect(USB_HOLE_W, USB_HOLE_H, USB_HOLE_H / 2, USB_Y, USB_Z)
    shell = shell - along_x(hole, X0 - 1, X0 + WALL_L + 0.5)
    shell = shell - Manifold.batch_hull([along_x(hole, X0 + 0.3, X0 + 0.31),
                                         along_x(rrect(USB_HOLE_W + 0.8, USB_HOLE_H + 0.8, USB_HOLE_H / 2 + 0.4, USB_Y, USB_Z),
                                                 X0 - 0.1, X0 - 0.09)])

    # Rippen um den NFC-Leser (Ecken), 1,2 hoch auf der Innenseite der Front
    if NFC:
        frame = rrect(NFC_W + 0.5 + 1.6, NFC_H + 0.5 + 1.6, 0.6, NFC_CX, 0) - rrect(NFC_W + 0.5, NFC_H + 0.5, 0.1, NFC_CX, 0)
        corners = CrossSection()
        for sx in (-1, 1):
            for sy in (-1, 1):
                corners = corners + rect_xy(-3.5, 3.5, -3.5, 3.5).translate((NFC_CX + sx * NFC_W / 2, sy * NFC_H / 2))
        shell = shell + (ext(frame ^ corners, Z_IN - 1.2, Z_IN + 0.01) ^ ext(cavity_cs(-0.5), 0, D))

    # Tasche in der unteren Wand fuer die seitlichen Stecker, Decke mit 45 Grad (druckt ohne Stuetzen)
    z0, z1 = max(LID_T + 0.6, Z_PCB_BACK - 6.5), Z_PCB_BACK
    pocket = poly([(-1.0, z0), (0.0, z0), (PLUG_D, z0 + PLUG_D), (PLUG_D, z1), (-1.0, z1)])
    shell = shell - along_x(side_profile(pocket, -1), PLUG_X0, PLUG_X1)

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
    lid_m = ((plate + tongue) ^ ext(outer_cs(0.01), -1, D)) + end
    # Schallgitter ueber der Membran: Schlitze, deren Laenge einer Ellipse folgt
    grille = CrossSection()
    for k in range(-3, 4):
        x = SPK_CX + k * 3.0
        length = 2 * 13.0 * np.sqrt(max(0.0, 1 - (k * 3.0 / 10.8) ** 2))
        grille = grille + rrect(1.4, max(length, 3.0), 0.7, x, SPK_CY)
    return lid_m - ext(grille, -1, LID_T + 1)


def holder():
    """Halter (PLA): vorn die Platte (mit NFC: Stuetzen auf die Ecken des NFC-Lesers, ohne NFC liegt sie an der Front),
    hinten ein voller Rahmen um das Fach fuer den Lautsprecher, links zwei Saeulen hinter den Platinenloechern.
    Der Ruecken drueckt den Halter nach vorn, die Saeulen druecken so das Display an die Front.
    Gedruckt wird er mit dem Rahmen nach unten: grosse Auflage, nur das Fach wird ueberbrueckt."""
    yi = YI - 0.25
    outline = rrect(HX1 - HX0, 2 * yi, R_IN - 0.25, (HX0 + HX1) / 2, 0)
    notches = CrossSection()
    if NFC:  # Kabeldurchlass links durch die ganze Hoehe: NFC-Kabel nach vorn zum Leser
        for yc in CABLE_Y:
            notches = notches + rect_xy(HX0 - 1, HX0 + 3.0, yc - 3.5, yc + 3.5)
    part = ext(outline - notches, Z_HP0, Z_HP1)

    if NFC:  # Stuetzen an den Ecken des NFC-Lesers (dort sind keine Bauteile)
        for sx in (-1, 1):
            for sy in (-1, 1):
                cx, cy = NFC_CX + sx * (NFC_W / 2 - 1.6), sy * (NFC_H / 2 - 1.6)
                part = part + box(cx - 1.3, cx + 1.3, cy - 1.3, cy + 1.3, Z_HP1 - 0.01, Z_NFC_BACK - 0.05)

    # Rahmen bis kurz vor den Ruecken, innen das Fach. Der Lautsprecher klebt mit seinem Klebestreifen an der Platte,
    # die Membran zeigt zum Schallgitter.
    fach = rrect(SPK_W, SPK_H, 1.2, SPK_CX, SPK_CY)
    part = part + ext(outline - fach - notches, Z_LEG, Z_HP0 + 0.01)
    # Kanal fuer das Lautsprecherkabel, hinten offen: vom Fach nach links hinter die Platine (zur SPEAKER-Buchse)
    yk = CABLE_Y[0]
    part = part - box(HX0 - 1, SPK_CX - SPK_W / 2 + 1.0, yk - 2.0, yk + 2.0, Z_LEG - 1, Z_LEG + 4.0)

    # Saeulen hinter den Platinenloechern rechts; oben ein Loch fuer die Stiftspitze, Arm zum Rahmen
    for px, py in PINS:
        col = cyl(2.4, Z_LEG, Z_PCB_BACK - 0.02, px, py, 64)
        arm = box(px, HX0 + 2.0, py - 2.4, py + 2.4, Z_LEG, Z_PCB_BACK - 0.8)
        part = part + col + arm - cyl(1.75, Z_PCB_BACK - PIN_TIP - 0.5, Z_PCB_BACK + 1, px, py)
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


def print_pose(p):
    """Teile in Druckrichtung, mittig und auf z = 0: Front mit der Sichtseite nach unten (samt Inlays),
    Ruecken mit der Aussenseite nach unten, Halter mit dem Rahmen nach unten."""
    fr = front_down(p["front"])
    bb = fr.bounding_box()
    c = (-(bb[0] + bb[3]) / 2, -(bb[1] + bb[4]) / 2, -bb[2])
    front = [("Gehaeuse", fr.translate(c), 1)] + [(n, front_down(m).translate(c), f) for n, m, f in p["inlays"]]
    return front, settle(p["ruecken"]), settle(p["halter"])


def turned(parts):
    """Objekt hochkant auf die Platte drehen (um z), damit mehr Teile nebeneinander passen."""
    return [(n, m.rotate((0, 0, 90)), f) for n, m, f in parts]


def check(tag, p):
    """Teile duerfen sich im Zusammenbau nicht ueberschneiden, Waende nicht zu duenn, jedes Teil ein Koerper."""
    print(f"[{tag}] aussen {W:.1f} x {H:.1f} x {D:.1f} mm")
    for name in ("front", "ruecken", "halter"):
        m = p[name]
        bodies = sorted(m.decompose(), key=lambda b: -b.volume())
        print(f"  {name:8s} {m.volume() / 1000:5.2f} cm3, {len(bodies)} Koerper",
              [(round(b.volume(), 2), [round(v, 1) for v in b.bounding_box()]) for b in bodies[1:4]])
    fr0, li, ho = p["front"], p["ruecken"], p["halter"]
    print("  Ueberschneidung Front/Ruecken:", round((fr0 ^ li).volume(), 3), "mm3",
          "| Front/Halter:", round((fr0 ^ ho).volume(), 3), "| Ruecken/Halter:", round((li ^ ho).volume(), 3))
    zs = [0.3, 1.0, 2.0, 2.8, 4.5, 7.0, Z_PCB_BACK + 0.5, Z_PCB_FRONT + 0.05, Z_IN - 0.5, D - 1.0]
    print("  duenne Stellen Front (z, x, y, Flaeche):", thin_spots(fr0, zs)[:20])
    print("  duenne Stellen Ruecken:", thin_spots(li, [0.3, 1.5, 2.5, 3.2])[:20])
    print("  duenne Stellen Halter:", thin_spots(ho, [Z_LEG + 0.3, Z_LEG + 5, Z_HP0 - 0.3, Z_HP0 + 0.5])[:20])


def main():
    argparse.ArgumentParser(description=__doc__).parse_args()
    OUT.mkdir(exist_ok=True)
    poses, sizes = {}, {}
    for nfc, tag in ((True, "mit_nfc"), (False, "ohne_nfc")):
        setup(nfc)
        p = build_parts()
        check(tag, p)
        front, lid_m, hold_m = print_pose(p)
        poses[tag], sizes[tag] = (front, lid_m, hold_m), [round(W, 1), round(H, 1), round(D, 1)]
        write_stl(OUT / f"front_{tag}.stl", front[0][1])
        for n, m, _ in front[1:]:
            write_stl(OUT / f"inlay_{n.lower()}_{tag}.stl", m)
        write_stl(OUT / f"ruecken_{tag}.stl", lid_m)
        write_stl(OUT / f"halter_{tag}.stl", hold_m)
        write_3mf(OUT / f"gehaeuse_{tag}.3mf", f"MiniCasino Gehaeuse {tag}",
                  [("Front", front, 128.0, 188.0), ("Ruecken", [("Ruecken", lid_m, 1)], 128.0, 126.0),
                   ("Halter", [("Halter", hold_m, 2)], 128.0, 66.0)])
    setup(True)

    # Naechster Druck: beide Fronten und Halter, dazu der Ruecken ohne NFC (der Ruecken mit NFC ist schon gedruckt).
    # Fronten und Ruecken hochkant, Halter (PLA weiss) darunter.
    fm, _, hm = poses["mit_nfc"]
    fo, lo, ho = poses["ohne_nfc"]
    # Links auf der Platte liegt beim X2D ein Streifen nur fuer die linke Duese, darum alles nach rechts.
    items = [("Front mit NFC", turned(fm), 68.0, 160.0),
             ("Front ohne NFC", turned(fo), 136.0, 160.0),
             ("Ruecken ohne NFC", turned([("Ruecken", lo, 1)]), 204.0, 160.0),
             ("Halter mit NFC", [("Halter", hm, 2)], 82.0, 50.0),
             ("Halter ohne NFC", [("Halter", ho, 2)], 150.0, 50.0)]
    write_3mf(OUT / "nachdruck.3mf", "MiniCasino Nachdruck", items)
    json.dump({"aussen_mm": sizes, "nachdruck": [{"name": n, "x": x, "y": y} for n, _, x, y in items]},
              open(OUT / "gehaeuse.json", "w", encoding="utf-8"), indent=1, ensure_ascii=False)
    print("geschrieben:", OUT / "nachdruck.3mf")


if __name__ == "__main__":
    main()
