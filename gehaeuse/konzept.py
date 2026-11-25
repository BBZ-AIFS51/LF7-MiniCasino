"""Konzeptmodell des Gehaeuses fuer das MiniCasino v12 (massstabsgetreu, Mechanik noch vereinfacht).

    pip install manifold3d trimesh matplotlib numpy
    python gehaeuse/konzept.py            schreibt gehaeuse/konzept.glb und gehaeuse/konzept.json

Koordinaten: x nach rechts, y nach oben, z aus der Vorderseite heraus. Vorderseite bei z = D, Rueckseite bei z = 0.
Masse der Bauteile aus den Datenblaettern: Display ES3C28P (lcdwiki), NFC-Modul PN532 V3 (42,7 x 40,4 mm),
Lautsprecher 2030 (30 x 20 x 4,5 mm).
"""
from pathlib import Path
import json

import numpy as np
import trimesh
from manifold3d import CrossSection, JoinType, Manifold
from matplotlib.font_manager import FontProperties
from matplotlib.textpath import TextPath

HERE = Path(__file__).resolve().parent
FONT = HERE.parent / "firmware" / "tools" / "fonts" / "Outfit-700.ttf"

# ---------- Hauptmasse ----------
WALL = 2.0          # Seitenwand
FRONT = 1.6         # Frontwand
GAP = 0.25          # Luft um Bauteile
PCB_W, PCB_H = 86.0, 50.0
NFC_W, NFC_H = 42.7, 40.4
DIVIDER = 1.2

W = WALL + GAP + PCB_W + GAP + DIVIDER + GAP + NFC_W + GAP + WALL
H = WALL + GAP + PCB_H + GAP + WALL
STACK = 4.3          # Touchglas + Kleber + LCD + Kleber bis zur Platine (Datenblatt)
PCB_T = 1.6
BACK_SPACE = 6.6     # Bauteile hinten (max. 4,7) plus Stecker der 1,25-mm-Kabel
FRAME_T = 1.6        # Halterahmen hinter der Platine
MODULE_T = 2.6       # flaches Rueckenmodul
D_SHELL = FRONT + STACK + PCB_T + BACK_SPACE + FRAME_T
D = D_SHELL + MODULE_T
R_XY = 7.0           # Eckenradius von vorne gesehen
R_EDGE = 1.6         # Kantenbruch vorne

X0 = -W / 2
PCB_X0 = X0 + WALL + GAP                  # USB-Ende der Platine links
PCB_X1 = PCB_X0 + PCB_W
NFC_X0 = PCB_X1 + GAP + DIVIDER + GAP
NFC_CX = NFC_X0 + NFC_W / 2

# Sichtbereich des LCD (Datenblatt): 58,05 x 43,6, 16,99 mm vom USB-Ende
VA_X0, VA_W, VA_H = PCB_X0 + 16.99, 58.05, 43.6
WIN_M = 0.4


def rrect(w, h, r):
    r = min(r, w / 2 - 0.01, h / 2 - 0.01)
    return CrossSection.square((w - 2 * r, h - 2 * r), center=True).offset(r, JoinType.Round, circular_segments=48)


def slab(w, h, r, z0, z1, x=0.0, y=0.0):
    return Manifold.extrude(rrect(w, h, r), z1 - z0).translate((x, y, z0))


def soft_box(w, h, r, z0, z1, edge):
    """Rundbox mit gebrochener Vorderkante (Huelle aus zwei Scheiben)."""
    body = slab(w, h, r, z0, z1 - edge)
    top = slab(w - 2 * edge, h - 2 * edge, max(r - edge, 0.5), z1 - 0.01, z1)
    return Manifold.batch_hull([body, top])


def text_section(text, height, x, y, font=FONT):
    tp = TextPath((0, 0), text, size=height, prop=FontProperties(fname=str(font)))
    polys = [p for p in tp.to_polygons() if len(p) >= 3]
    cs = CrossSection([np.asarray(p, float) for p in polys], fillrule=CrossSection.FillRule.EvenOdd) \
        if hasattr(CrossSection, "FillRule") else CrossSection([np.asarray(p, float) for p in polys])
    b = cs.bounds()
    return cs.translate((x - (b[0] + b[2]) / 2, y - (b[1] + b[3]) / 2))


def nfc_icon(cx, cy):
    """Karte mit drei Funkwellen, eigene Zeichnung."""
    card = rrect(13, 17, 1.6).translate((cx - 6, cy))
    hole = rrect(10.2, 14.2, 0.8).translate((cx - 6, cy))
    shape = card - hole + rrect(4.2, 3.2, 0.6).translate((cx - 7.6, cy + 3.5))
    for k, rad in enumerate((4.6, 7.4, 10.2)):
        ring = CrossSection.circle(rad + 0.7, 64) - CrossSection.circle(rad - 0.7, 64)
        wedge = CrossSection([[(0, 0), (30, -16), (30, 16)]])
        shape = shape + (ring ^ wedge).translate((cx + 2.2, cy))
    return shape


def build():
    parts = {}

    # Fronthaube: Wanne mit Frontwand, Seitenwaenden, Fenster und Inlay-Taschen
    shell = soft_box(W, H, R_XY, MODULE_T, D, R_EDGE)
    inner = slab(W - 2 * WALL, H - 2 * WALL, R_XY - WALL, MODULE_T - 1, D - FRONT)
    shell = shell - inner
    win = slab(VA_W + 2 * WIN_M, VA_H + 2 * WIN_M, 1.5, D - FRONT - 1, D + 1, VA_X0 + VA_W / 2, 0)
    chamfer = Manifold.batch_hull([slab(VA_W + 2 * WIN_M, VA_H + 2 * WIN_M, 1.5, D - 0.8, D - 0.79, VA_X0 + VA_W / 2, 0),
                                   slab(VA_W + 2 * WIN_M + 2.0, VA_H + 2 * WIN_M + 2.0, 2.5, D + 0.2, D + 0.21, VA_X0 + VA_W / 2, 0)])
    shell = shell - win - chamfer
    # Trennwand zwischen Display und NFC
    shell = shell + slab(DIVIDER, H - 2 * WALL, 0.1, D - FRONT - 8, D - FRONT, PCB_X1 + GAP + DIVIDER / 2, 0)
    # USB-C-Mulde links mit buendigem Stopfen
    usb_y, usb_z = 1.9, D - (FRONT + STACK + PCB_T + 1.6)
    port = Manifold.cube((1.2, 6.8, 12.4), center=True).translate((X0 + 0.6, usb_y, usb_z))
    shell = shell - port - Manifold.cube((3, 3.6, 9.4), center=True).translate((X0 + 1.5, usb_y, usb_z))
    parts["stopfen"] = Manifold.cube((1.15, 6.7, 12.3), center=True).translate((X0 + 0.6, usb_y, usb_z)) + \
        Manifold.cube((4.0, 2.9, 8.5), center=True).translate((X0 + 2.6, usb_y, usb_z))

    # Inlays: NFC-Symbol und Schriftzug, 0,6 mm tief buendig in der Front
    inlay2d = nfc_icon(NFC_CX, 10.0) + text_section("Mini", 6.6, NFC_CX, -9.0) + text_section("Casino", 6.6, NFC_CX, -18.5)
    inlay = Manifold.extrude(inlay2d, 0.6).translate((0, 0, D - 0.6))
    parts["front"] = shell - inlay
    parts["schrift"] = inlay

    # Bauteile (Platzhalter in echter Groesse)
    z_tp = D - FRONT - 1.0
    parts["touchglas"] = slab(69.2, 50, 0.6, z_tp, z_tp + 1.0, PCB_X0 + 8.58 + 34.6, 0)
    parts["lcd"] = slab(69.2, 50, 0.4, D - FRONT - STACK, z_tp, PCB_X0 + 8.58 + 34.6, 0)
    z_pcb = D - FRONT - STACK - PCB_T
    pcb = slab(PCB_W, PCB_H, 3.5, z_pcb, z_pcb + PCB_T, (PCB_X0 + PCB_X1) / 2, 0)
    for hx in (PCB_X0 + 4, PCB_X1 - 4):
        for hy in (-21, 21):
            pcb = pcb - Manifold.cylinder(5, 1.6, 1.6, 24).translate((hx, hy, z_pcb - 1))
    parts["platine"] = pcb + Manifold.cube((8.9, 3.2, 7.4), center=True).translate((PCB_X0 + 3.4, usb_y, usb_z)) \
        + slab(30, 34, 1, z_pcb - 4.2, z_pcb, PCB_X0 + 44, 2)
    z_nfc = D - FRONT - 1.6 - 0.3
    parts["nfc"] = slab(NFC_W, NFC_H, 1.0, z_nfc, z_nfc + 1.6, NFC_CX, 0)
    parts["lautsprecher"] = slab(30, 20, 2, z_nfc - 9.0, z_nfc - 4.5, NFC_CX, -6)

    # Halterahmen: haelt Platine, NFC und Lautsprecher, rastet in die Haube ein
    zf0 = MODULE_T + 0.2
    frame = slab(W - 2 * WALL - 0.4, H - 2 * WALL - 0.4, R_XY - WALL, zf0, zf0 + FRAME_T)
    frame = frame - slab(26, 12, 2, zf0 - 1, zf0 + 3, PCB_X0 + 20, 14) - slab(20, 12, 2, zf0 - 1, zf0 + 3, PCB_X0 + 66, -14)
    for hx in (PCB_X0 + 4, PCB_X1 - 4):
        for hy in (-21, 21):
            frame = frame + Manifold.cylinder(z_pcb - zf0 - FRAME_T, 2.6, 2.6, 32).translate((hx, hy, zf0 + FRAME_T))
    for sx in (-1, 1):
        for xx in (-40, 0, 40):
            frame = frame + Manifold.cube((8, 1.2, 4), center=True).translate((xx, sx * (H / 2 - WALL - 0.8), zf0 + 2))
    parts["rahmen"] = frame

    # Rueckenmodul flach: Platte mit Schwalbenschwanz-Federn oben und unten
    back = soft_box(W, H, R_XY, 0, MODULE_T, 0.01)
    rail = CrossSection([[(-1.6, 0), (1.6, 0), (2.4, 1.6), (-2.4, 1.6)]])
    for sy in (-1, 1):
        r = Manifold.extrude(rail, W - 16).rotate((0, 90, 0)).rotate((0, 0, 0))
        r = r.translate((-(W - 16) / 2, sy * (H / 2 - WALL - 1.0), MODULE_T))
        back = back + Manifold.cube((W - 16, 3.2, 1.6), center=True).translate((0, sy * (H / 2 - WALL - 1.6), MODULE_T + 0.8))
    for k in range(6):  # Schallschlitze an der Unterkante
        back = back - Manifold.cube((1.2, 4, 1.4), center=True).translate((NFC_CX - 7.5 + 3 * k, -H / 2 + 1.6, 0.6))
    parts["ruecken"] = back

    return parts


COLORS = {
    "front": (24, 24, 30, 255), "schrift": (255, 79, 163, 255), "stopfen": (34, 34, 42, 255),
    "touchglas": (20, 30, 60, 230), "lcd": (10, 10, 14, 255), "platine": (20, 20, 20, 255),
    "nfc": (200, 30, 40, 255), "lautsprecher": (150, 150, 160, 255), "rahmen": (60, 60, 70, 255),
    "ruecken": (28, 28, 34, 255), "akkumodul": (28, 28, 34, 255), "akku": (190, 190, 200, 255),
}


def to_trimesh(m, color):
    mesh = m.to_mesh()
    t = trimesh.Trimesh(np.asarray(mesh.vert_properties)[:, :3], np.asarray(mesh.tri_verts), process=False)
    mat = trimesh.visual.material.PBRMaterial(baseColorFactor=[c / 255 for c in color], metallicFactor=0.1,
                                              roughnessFactor=0.55, alphaMode="BLEND" if color[3] < 255 else "OPAQUE")
    t.visual = trimesh.visual.TextureVisuals(material=mat)
    return t


def main():
    parts = build()
    scene = trimesh.Scene()
    for name, m in parts.items():
        scene.add_geometry(to_trimesh(m, COLORS[name]), node_name=name, geom_name=name)
    scene.export(HERE / "konzept.glb")
    info = {"breite": round(W, 1), "hoehe": round(H, 1), "tiefe": round(D, 1),
            "volumen_cm3": {k: round(v.volume() / 1000, 2) for k, v in parts.items()}}
    (HERE / "konzept.json").write_text(json.dumps(info, indent=1), encoding="utf-8")
    print(json.dumps(info, indent=1))


if __name__ == "__main__":
    main()
