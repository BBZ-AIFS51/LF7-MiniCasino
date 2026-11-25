"""Slict eine 3MF-Platte mit Bambu Studio (Kommandozeile) fuer den X2D und gibt Zeit und Filament aus.

    python gehaeuse/slicen.py gehaeuse/druck/gehaeuse.3mf [--filament "Bambu PETG Matte;Bambu PLA Basic;Bambu PLA Basic"] [--schicht 0.20]

Nutzt die unveraenderten Systemprofile (veraenderte Kopien fallen in Bambu Studio als "nicht kompatibel" durch).
"""
import argparse
import json
import math
import os
import subprocess
import tempfile
import time

STUDIO = r"C:\Program Files\Bambu Studio"
PROF = os.path.join(STUDIO, "resources", "profiles", "BBL")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("datei")
    ap.add_argument("--filament", default="Bambu PETG Matte;Bambu PLA Basic;Bambu PLA Basic",
                    help="Filamente 1, 2, 3 ... mit ; getrennt (1 = Gehaeuse, 2 = weiss, 3 = pink)")
    ap.add_argument("--schicht", default="0.20")
    a = ap.parse_args()
    machine = os.path.join(PROF, "machine", "Bambu Lab X2D 0.4 nozzle.json")
    process = os.path.join(PROF, "process", f"{a.schicht}mm Standard @BBL X2D.json")
    filament = ";".join(os.path.join(PROF, "filament", f"{f.strip()} @BBL X2D 0.4 nozzle.json") for f in a.filament.split(";"))
    out = tempfile.mkdtemp(prefix="minicasino_")
    pr = subprocess.Popen([os.path.join(STUDIO, "bambu-studio.exe"), "--slice", "0", "--load-settings",
                           f"{machine};{process}", "--load-filaments", filament, "--outputdir", out,
                           os.path.abspath(a.datei)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    t0 = time.time()
    while pr.poll() is None and time.time() - t0 < 600:
        if os.path.exists(os.path.join(out, "result.json")):
            time.sleep(3)  # Bambu Studio bleibt danach manchmal haengen
            break
        time.sleep(1)
    if pr.poll() is None:
        pr.kill()
    res = json.load(open(os.path.join(out, "result.json"), encoding="utf-8"))
    names = [o["name"] for pl in res.get("sliced_plates", []) for o in pl.get("objects", [])]
    sec = mm = 0.0
    plates = sorted(f for f in os.listdir(out) if f.startswith("plate_") and f.endswith(".gcode"))
    for gname in plates:
        with open(os.path.join(out, gname), encoding="utf-8", errors="ignore") as fh:
            for _ in range(60):
                line = fh.readline()
                if "total estimated time:" in line:
                    t = line.split("total estimated time:")[1].strip()
                    sec += sum(int(v[:-1]) * {"d": 86400, "h": 3600, "m": 60, "s": 1}[v[-1]] for v in t.split())
                if "total filament length [mm]" in line:
                    mm += float(line.split(":")[1])
    grams = mm * math.pi * 0.875 ** 2 / 1000 * 1.27
    print(json.dumps({"ergebnis": res.get("return_code", res.get("error_string")), "platten": len(plates),
                      "teile": names, "minuten": round(sec / 60), "gramm": round(grams, 1)}, ensure_ascii=False, indent=1))


if __name__ == "__main__":
    main()
