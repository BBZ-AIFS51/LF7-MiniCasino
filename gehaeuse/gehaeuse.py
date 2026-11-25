"""Schraubenloses Gehaeuse fuer das MiniCasino v12, parametrisch (manifold3d).

    pip install manifold3d numpy matplotlib
    python gehaeuse/gehaeuse.py --probe      Probestuecke auf einer Platte: gehaeuse/druck/probestuecke.3mf

Koordinaten im Zusammenbau: x nach rechts, y nach oben, z aus der Vorderseite heraus.
Rueckseite bei z = 0, Vorderseite bei z = D. Alle Masse in mm.

Masse der Bauteile:
  Display ES3C28P (lcdwiki, Zeichnung "ES3C28P_Size"): Platine 86 x 50 x 1,6, Loecher 3,2 im Raster 78 x 42,
  4 mm vom Rand; Touchglas 69,2 x 50, Sichtbereich 58,05 x 43,6; Glas vorne bis Platine vorne 4,3;
  Bauteile hinten bis 4,7; USB-C hinten an der kurzen Kante, Mitte 26,87 mm von der Kante (Vorderansicht).
"""
from pathlib import Path
import argparse
import io
import json
import uuid
import zipfile

import numpy as np
from manifold3d import CrossSection, JoinType, Manifold
from matplotlib.font_manager import FontProperties
from matplotlib.textpath import TextPath

HERE = Path(__file__).resolve().parent
OUT = HERE / "druck"
FONT = HERE.parent / "firmware" / "tools" / "fonts" / "Outfit-700.ttf"

# ---------- Grundmasse ----------
WALL = 2.2           # Seitenwaende
FRONT = 1.6          # Frontwand
LIP = 0.3            # Dichtlippe innen am Fensterrand, auf ihr liegt das Touchglas
GAP = 0.25           # Luft um Platine und NFC-Leser
LID_T = 2.0          # Ruecken
FRAME_T = 1.6        # Halterahmen
POST = 7.0           # Platz hinter der Platine fuer Bauteile und 1,25-mm-Stecker
PCB_W, PCB_H, PCB_T = 86.0, 50.0, 1.6
STACK = 4.3          # Touchglas vorne bis Platine vorne
NFC_W, NFC_H = 42.7, 40.4
DIVIDER = 1.2

D = LID_T + 0.2 + FRAME_T + POST + PCB_T + STACK + LIP + FRONT
W = 2 * WALL + 4 * GAP + PCB_W + DIVIDER + NFC_W
H = 2 * WALL + 2 * GAP + PCB_H
X0, X1 = -W / 2, W / 2
R_XY = 7.0           # Ecken von vorne gesehen
EDGE = 1.4           # Kantenbruch an der Vorderkante

PCB_X0 = X0 + WALL + GAP           # USB-Ende der Platine links
PCB_X1 = PCB_X0 + PCB_W
Z_PCB_FRONT = D - FRONT - LIP - STACK
Z_PCB_BACK = Z_PCB_FRONT - PCB_T
HOLES = [(PCB_X0 + 4, -21.0), (PCB_X0 + 4, 21.0), (PCB_X1 - 4, -21.0), (PCB_X1 - 4, 21.0)]

# Sichtbereich, 16,99 mm vom USB-Ende; Fenster 0,4 mm groesser
VA_X0, VA_W, VA_H = PCB_X0 + 16.99, 58.05, 43.6
WIN_W, WIN_H, WIN_CX = VA_W + 0.8, VA_H + 0.8, VA_X0 + VA_W / 2

# USB-C: Mitte 26,87 mm von der Kante, die im Querformat oben liegt, also knapp unter der Mitte
USB_Y = PCB_H / 2 - 26.87
USB_Z = Z_PCB_BACK - 1.6             # Buchse ist 3,2 hoch und sitzt hinten auf der Platine
USB_OPEN_Y, USB_OPEN_Z = 13.6, 7.6   # Platz fuer den Steckerkoerper, damit er ganz einrastet

# Ruecken: Feder oben und unten in einer Nut der Waende, Einschub von rechts
TONGUE_Z0, TONGUE_Z1 = 0.5, 1.5      # Hoehe der Feder im Ruecken (z)
TONGUE_DEPTH = 1.0                   # wie weit sie in die Wand greift (y)
LID_CLEAR = 0.15                     # Luft Ruecken zu Wand
DETENT_X = X1 - 26.0                 # Rastnoppe: hier sitzt sie, wenn der Ruecken zu ist


# ---------- Hilfen ----------

def rrect(w, h, r):
    r = max(0.05, min(r, w / 2 - 0.01, h / 2 - 0.01))
    return CrossSection.square((w - 2 * r, h - 2 * r), center=True).offset(r, JoinType.Round, circular_segments=48)


def slab(w, h, r, z0, z1, x=0.0, y=0.0):
    return Manifold.extrude(rrect(w, h, r), z1 - z0).translate((x, y, z0))


def box(x0, x1, y0, y1, z0, z1):
    return Manifold.cube((x1 - x0, y1 - y0, z1 - z0)).translate((x0, y0, z0))


def cyl(r, z0, z1, x, y, seg=40):
    return Manifold.cylinder(z1 - z0, r, r, seg).translate((x, y, z0))


def outer_body():
    """Aussenform mit gebrochener Vorderkante."""
    body = slab(W, H, R_XY, 0, D - EDGE)
    top = slab(W - 2 * EDGE, H - 2 * EDGE, R_XY - EDGE, D - 0.01, D)
    return Manifold.batch_hull([body, top])


def text_shape(text, height, x, y, font=FONT):
    tp = TextPath((0, 0), text, size=height, prop=FontProperties(fname=str(font)))
    polys = [np.asarray(p, float) for p in tp.to_polygons() if len(p) >= 3]
    cs = CrossSection(polys, CrossSection.FillRule.EvenOdd) if hasattr(CrossSection, "FillRule") else CrossSection(polys)
    b = cs.bounds()
    return cs.translate((x - (b[0] + b[2]) / 2, y - (b[1] + b[3]) / 2))


def dots(n, x, y, z, spacing=2.2, r=0.7, h=0.4):
    """Markierung: n kleine Punkte nebeneinander (erhaben, in +z)."""
    m = Manifold()
    for i in range(n):
        m = m + cyl(r, z, z + h, x + (i - (n - 1) / 2) * spacing, y, 24)
    return m


# ---------- Teile ----------

def pin(x, y, interference):
    """Stift durch das Platinenloch: Schulter als Anschlag, duenner Stift mit drei Quetschrippen."""
    shoulder = cyl(2.5, Z_PCB_FRONT + 0.1, D - FRONT + 0.01, x, y)
    core = cyl(1.4, Z_PCB_BACK - 3.0, Z_PCB_FRONT + 0.2, x, y)
    ribs = Manifold()
    rib_r = 1.6 + interference / 2  # Lochradius 1,6 plus halbe Ueberdeckung
    for k in range(3):
        a = np.radians(90 + 120 * k)
        rib = box(-0.3, 0.3, 0, rib_r, Z_PCB_BACK - 0.6, Z_PCB_FRONT)
        rib = rib.rotate((0, 0, np.degrees(a) - 90)).translate((x, y, 0))
        ribs = ribs + rib
    tip = Manifold.batch_hull([cyl(1.4, Z_PCB_BACK - 3.0, Z_PCB_BACK - 2.99, x, y), cyl(0.9, Z_PCB_BACK - 3.6, Z_PCB_BACK - 3.59, x, y)])
    return shoulder + core + (ribs ^ cyl(rib_r, Z_PCB_BACK - 0.6, Z_PCB_FRONT, x, y, 48)) + tip


def front_shell(pin_interference=(0.15, 0.15, 0.15, 0.15)):
    shell = outer_body()
    cavity = box(X0 + WALL, X1 - WALL, -H / 2 + WALL, H / 2 - WALL, -1, D - FRONT)
    shell = shell - cavity
    # Fenster mit Fase nach aussen
    shell = shell - slab(WIN_W, WIN_H, 1.0, D - FRONT - 1, D + 1, WIN_CX, 0)
    shell = shell - Manifold.batch_hull([slab(WIN_W, WIN_H, 1.0, D - 0.9, D - 0.89, WIN_CX, 0),
                                         slab(WIN_W + 2.2, WIN_H + 2.2, 2.1, D + 0.2, D + 0.21, WIN_CX, 0)])
    # Dichtlippe: Ring auf der Innenseite, auf dem das Touchglas aufliegt
    ring = rrect(WIN_W + 3.6, WIN_H + 3.6, 2.6) - rrect(WIN_W + 2.4, WIN_H + 2.4, 2.0)
    shell = shell + Manifold.extrude(ring, LIP + 0.01).translate((WIN_CX, 0, D - FRONT - LIP))
    # Stifte fuer die Platine
    for (x, y), inter in zip(HOLES, pin_interference):
        shell = shell + pin(x, y, inter)
    # USB-C: Oeffnung durch die linke Wand, gross genug fuer den Steckerkoerper
    # rotate((0, 90, 0)) macht aus x -> -z und aus der Extrusion (z) -> x
    opening = Manifold.extrude(rrect(USB_OPEN_Z, USB_OPEN_Y, 2.4), WALL + 0.6).rotate((0, 90, 0))
    shell = shell - opening.translate((X0 - 0.3, USB_Y, USB_Z))
    # Nut fuer die Feder des Rueckens, oben und unten, offen nach rechts
    for s in (-1, 1):
        y_in = s * (H / 2 - WALL)
        groove = box(X0 + WALL, X1 + 1, min(y_in, y_in + s * TONGUE_DEPTH), max(y_in, y_in + s * TONGUE_DEPTH),
                     TONGUE_Z0 - 0.0, TONGUE_Z1 + 0.0)
        shell = shell - groove
        # Mulde fuer die Rastnoppe der Feder, in der Seite der Nut, die zur Front zeigt (dort ist Material)
        shell = shell - cyl(0.6, TONGUE_Z1 - 0.01, TONGUE_Z1 + 0.35, DETENT_X, y_in + s * (TONGUE_DEPTH / 2 - 0.05), 24)
    # Rechte Wand hinten offen: dort schliesst das Ende des Rueckens
    shell = shell - box(X1 - WALL - 0.01, X1 + 1, -H / 2 + WALL, H / 2 - WALL, -1, LID_T)
    return shell


def lid(clear=LID_CLEAR):
    """Ruecken: Platte mit Feder oben und unten und einem Ende, das die rechte Wand schliesst."""
    yi = H / 2 - WALL
    plate = box(X0 + WALL + clear, X1 - WALL, -yi + clear, yi - clear, 0, LID_T)
    end = box(X1 - WALL, X1 + 1, -yi + clear, yi - clear, 0, LID_T)
    tongue = Manifold()
    for s in (-1, 1):
        y0, y1 = sorted((s * (yi - clear), s * (yi + TONGUE_DEPTH - clear)))
        # Feder bis ganz nach rechts: sie fuellt dort das offene Ende der Nut, keine Luecke an der Seite
        tongue = tongue + box(X0 + WALL + clear, X1 + 1, y0, y1, TONGUE_Z0 + clear, TONGUE_Z1 - clear)
        # Rastnoppe oben auf der Feder (Richtung Front), rastet beim Zuschieben in die Mulde der Nut
        yb = s * (yi + TONGUE_DEPTH / 2 - 0.05)
        top = TONGUE_Z1 - clear
        tongue = tongue + Manifold.batch_hull([cyl(0.45, top - 0.01, top, DETENT_X, yb, 24),
                                               cyl(0.15, top + 0.25 + clear, top + 0.26 + clear, DETENT_X, yb, 16)])
    return (plate + end + tongue) ^ outer_body()


def stopper(interference):
    """Stopfen fuer die USB-C-Oeffnung, buendig, mit Quetschrippen an den langen Seiten."""
    core = Manifold.extrude(rrect(USB_OPEN_Z - 0.2, USB_OPEN_Y - 0.2, 2.3), WALL - 0.05).rotate((0, 90, 0))
    core = core.translate((X0, USB_Y, USB_Z))
    ribs = Manifold()
    for s in (-1, 1):
        for dz in (-1.6, 1.6):
            ribs = ribs + box(X0 + 0.4, X0 + WALL - 0.3, s * (USB_OPEN_Y / 2 - 0.1) - 0.3 + USB_Y,
                              s * (USB_OPEN_Y / 2 - 0.1) + 0.3 + USB_Y, USB_Z + dz - 0.3, USB_Z + dz + 0.3) \
                .translate((0, s * interference, 0))
    # Griffkante: kleine Fase unten, damit der Fingernagel ansetzen kann
    nail = box(X0 - 0.1, X0 + 0.5, USB_Y - 3, USB_Y + 3, USB_Z - USB_OPEN_Z / 2 - 0.1, USB_Z - USB_OPEN_Z / 2 + 0.6)
    return (core + ribs) - nail


# ---------- Probestuecke ----------

def probe_pieces():
    """A: linke Ecke (Stifte, USB-C, Fensterecke). B: rechtes Ende mit Nut und drei Ruecken-Stuecken."""
    pieces = []
    shell = front_shell(pin_interference=(0.10, 0.20, 0.15, 0.15))  # links unten 0,10, links oben 0,20
    a = shell ^ box(X0 - 1, X0 + 30, -H, H, -1, D + 1)
    # Markierung der Stifte innen auf der Front: 1 Punkt = locker (0,10), 2 Punkte = stramm (0,20)
    zin = D - FRONT
    # (neben den Stiften, ausserhalb des Touchglases, das erst 8,58 mm vom Platinenrand anfaengt)
    a = a + dots(1, PCB_X0 + 3.6, -12, zin - 0.4, spacing=1.8, r=0.6, h=0.41) + dots(2, PCB_X0 + 3.6, 12, zin - 0.4, spacing=1.8, r=0.6, h=0.41)
    pieces.append(("A Ecke links", to_print_front(a)))
    for n, inter in ((1, 0.08), (2, 0.16)):
        st = stopper(inter)
        mark = dots(n, 0, 0, 0, spacing=2.0, r=0.5, h=0.3).rotate((0, 90, 0))  # Punkte zeigen nach innen (+x)
        st = st + mark.translate((X0 + WALL - 0.06, USB_Y, USB_Z))
        pieces.append((f"Stopfen {n}", to_print_stopper(st)))
    b = front_shell() ^ box(X1 - 34, X1 + 1, -H, H, -1, D + 1)
    pieces.append(("B Schiene", to_print_front(b)))
    for n, clear in ((1, 0.10), (2, 0.15), (3, 0.22)):
        l = lid(clear) ^ box(X1 - 32, X1 + 1, -H, H, -1, D + 1)
        l = l + dots(n, X1 - 18, 0, LID_T - 0.01, spacing=2.4, r=0.8, h=0.4)
        pieces.append((f"Ruecken {n}", to_print_flat(l)))
    return pieces


def to_print_front(m):
    """Front nach unten aufs Bett."""
    m = m.rotate((180, 0, 0))
    return settle(m)


def to_print_flat(m):
    return settle(m)


def to_print_stopper(m):
    """Stopfen mit der Aussenseite nach unten."""
    return settle(m.rotate((0, 90, 0)))


def settle(m):
    bb = m.bounding_box()
    return m.translate((-(bb[0] + bb[3]) / 2, -(bb[1] + bb[4]) / 2, -bb[2]))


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
    """items: (name, Manifold auf z=0, x, y). Ohne Bambu-Kennung (sonst stuerzt Bambu Studio ab);
    Drucker und Filament nimmt Bambu Studio aus der laufenden Sitzung."""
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
    for i, (name, m, x, y) in enumerate(items):
        sid, oid = 1000 + i, 1 + i
        subs.append((sid, mesh_arrays(m)))
        root.write(f'  <object id="{oid}" p:UUID="{uuid.uuid4()}" type="model">\n   <components>\n'
                   f'    <component p:path="/3D/Objects/object_1.model" objectid="{sid}" p:UUID="{uuid.uuid4()}" transform="1 0 0 0 1 0 0 0 1 0 0 0"/>\n'
                   "   </components>\n  </object>\n")
        build.append(f'  <item objectid="{oid}" p:UUID="{uuid.uuid4()}" transform="1 0 0 0 1 0 0 0 1 {x:.3f} {y:.3f} 0" printable="1"/>\n')
        cfg.write(f'  <object id="{oid}">\n    <metadata key="name" value="{name}"/>\n    <metadata key="extruder" value="1"/>\n'
                  f'    <part id="{sid}" subtype="normal_part">\n      <metadata key="name" value="{name}"/>\n'
                  '      <metadata key="matrix" value="1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1"/>\n'
                  '      <metadata key="extruder" value="1"/>\n    </part>\n  </object>\n')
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


def layout(pieces, bed=256.0, margin=30.0, gap=8.0):
    """Teile in Reihen auf die Platte legen, Mitte der Platte bei (128, 128)."""
    rows, row, row_w = [], [], 0.0
    usable = bed - 2 * margin
    for name, m in pieces:
        bb = m.bounding_box()
        w = bb[3] - bb[0]
        if row and row_w + gap + w > usable:
            rows.append(row)
            row, row_w = [], 0.0
        row.append((name, m))
        row_w += (gap if row_w else 0) + w
    rows.append(row)
    heights = [max(m.bounding_box()[4] - m.bounding_box()[1] for _, m in r) for r in rows]
    total_h = sum(heights) + gap * (len(rows) - 1)
    items, y = [], bed / 2 + total_h / 2
    for r, h in zip(rows, heights):
        widths = [m.bounding_box()[3] - m.bounding_box()[0] for _, m in r]
        x = bed / 2 - (sum(widths) + gap * (len(r) - 1)) / 2
        y -= h / 2
        for (name, m), w in zip(r, widths):
            items.append((name, m, x + w / 2, y))
            x += w + gap
        y -= h / 2 + gap
    return items


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--probe", action="store_true", help="Probestuecke auf einer Platte")
    args = ap.parse_args()
    OUT.mkdir(exist_ok=True)
    print(f"Gehaeuse aussen: {W:.1f} x {H:.1f} x {D:.1f} mm")
    if args.probe:
        pieces = probe_pieces()
        for name, m in pieces:
            write_stl(OUT / f"probe_{name.replace(' ', '_').lower()}.stl", m)
            bb = m.bounding_box()
            print(f"  {name:14s} {bb[3]-bb[0]:6.1f} x {bb[4]-bb[1]:6.1f} x {bb[5]-bb[2]:5.1f} mm  {m.volume()/1000:5.2f} cm3")
        items = layout(pieces)
        write_3mf(OUT / "probestuecke.3mf", "MiniCasino Probestuecke", items)
        json.dump([{"name": n, "x": round(x, 1), "y": round(y, 1)} for n, _, x, y in items],
                  open(OUT / "probestuecke.json", "w", encoding="utf-8"), indent=1, ensure_ascii=False)
        print("geschrieben:", OUT / "probestuecke.3mf")


if __name__ == "__main__":
    main()
