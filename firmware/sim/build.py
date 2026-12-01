"""Baut den PC-Simulator der Oberflaeche (braucht gcc/g++, z. B. WinLibs) und laesst Skripte laufen.

    python sim/build.py                       bauen
    python sim/build.py run sim/rand.txt out  bauen, Skript ausfuehren, Bilder als PNG nach out/

LVGL kommt aus .pio/libdeps/casino/lvgl (einmal "pio run" vorher). Objektdateien landen in sim/.build.
"""
import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

FW = Path(__file__).resolve().parent.parent
SIM = FW / "sim"
OUT = SIM / ".build"
LVGL = FW / ".pio" / "libdeps" / "casino" / "lvgl"
INC = ["-I", str(SIM / "stubs"), "-I", str(FW / "include"), "-I", str(LVGL), "-I", str(FW / "lib" / "board"),
       "-I", str(FW / "src")]
DEFS = ["-DLV_CONF_INCLUDE_SIMPLE", "-DSIM=1"]


def sources():
    for p in sorted((LVGL / "src").rglob("*.c")):
        yield p, "lvgl"
    for p in sorted((FW / "src" / "assets").glob("*.c")):
        yield p, "fw"
    for sub in ("ui", "games"):
        for p in sorted((FW / "src" / sub).glob("*.cpp")):
            yield p, "fw"
    # vom Board nur der Speicher; Display, Ton, NFC und WLAN ersetzt sim_extra.cpp
    yield FW / "src" / "app" / "store.cpp", "fw"
    for p in sorted(SIM.glob("*.cpp")):
        yield p, "sim"


def compile_one(src, kind):
    rel = src.relative_to(FW).as_posix().replace("/", "_").replace(".", "_")
    obj = OUT / (rel + ".o")
    conf = (FW / "include" / "lv_conf.h").stat().st_mtime  # neue LVGL-Einstellungen: alles neu bauen
    if obj.exists() and obj.stat().st_mtime > max(src.stat().st_mtime, conf) and kind == "lvgl":
        return obj, None
    cc = "gcc" if src.suffix == ".c" else "g++"
    std = ["-std=gnu11"] if src.suffix == ".c" else ["-std=gnu++17"]
    opt = ["-O1"] if kind == "lvgl" else ["-O0", "-g"]
    warn = [] if kind == "lvgl" else ["-Wall", "-Wno-unused-function", "-Wno-missing-field-initializers"]
    cmd = [cc, *std, *opt, *warn, *DEFS, *INC, "-c", str(src), "-o", str(obj)]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        return obj, r.stderr
    if r.stderr.strip() and kind != "lvgl":
        print(r.stderr.strip())
    return obj, None


def build():
    OUT.mkdir(exist_ok=True)
    srcs = list(sources())
    with ThreadPoolExecutor(max_workers=os.cpu_count() or 4) as ex:
        results = list(ex.map(lambda s: compile_one(*s), srcs))
    errors = [e for _, e in results if e]
    if errors:
        print("\n".join(errors[:6]))
        sys.exit("Fehler beim Bauen")
    exe = OUT / "sim.exe"
    rsp = OUT / "objs.rsp"  # Windows: Befehlszeile waere zu lang
    rsp.write_text(" ".join('"' + str(o).replace("\\", "/") + '"' for o, _ in results))
    r = subprocess.run(["g++", "-o", str(exe), "@" + str(rsp), "-lm"], capture_output=True, text=True)
    if r.returncode:
        print(r.stderr)
        sys.exit("Fehler beim Linken")
    return exe


def run(exe, script, outdir):
    outdir = Path(outdir)
    outdir.mkdir(parents=True, exist_ok=True)
    r = subprocess.run([str(exe), str(Path(script).resolve())], cwd=outdir, capture_output=True, text=True)
    print(r.stdout)
    if r.returncode:
        print(r.stderr)
        sys.exit(r.returncode)
    try:
        from PIL import Image
    except ImportError:
        return
    for ppm in outdir.glob("*.ppm"):
        Image.open(ppm).resize((640, 480), Image.NEAREST).save(ppm.with_suffix(".png"))
        ppm.unlink()


if __name__ == "__main__":
    exe = build()
    if len(sys.argv) >= 4 and sys.argv[1] == "run":
        run(exe, sys.argv[2], sys.argv[3])
    else:
        print("gebaut:", exe)
