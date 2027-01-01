"""Everything to order the board, from the routed .kicad_pcb, with kicad-cli:
Gerbers and drill (one zip), the BOM and the placement file in JLCPCB's
format, the schematic as PDF, and pictures of both sides.

    python make_fab.py
"""
import csv
import io
import os
import subprocess
import zipfile

import design

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, ".."))
FAB = os.path.join(ROOT, "fab")
CLI = r"C:\Program Files\KiCad\9.0\bin\kicad-cli.exe"
PCB = os.path.join(ROOT, "glyph-carrier.kicad_pcb")
SCH = os.path.join(ROOT, "glyph-carrier.kicad_sch")


def run(*args):
    subprocess.run([CLI] + list(args), check=True, stdout=subprocess.DEVNULL)


def main():
    os.makedirs(FAB, exist_ok=True)
    gerb = os.path.join(ROOT, "build", "gerbers")
    os.makedirs(gerb, exist_ok=True)
    for f in os.listdir(gerb):
        os.remove(os.path.join(gerb, f))
    layers = "F.Cu,B.Cu,F.Paste,B.Paste,F.SilkS,B.SilkS,F.Mask,B.Mask,Edge.Cuts"
    run("pcb", "export", "gerbers", "--output", gerb + os.sep, "--layers", layers,
        "--subtract-soldermask", "--use-drill-file-origin", PCB)
    run("pcb", "export", "drill", "--output", gerb + os.sep, "--format", "excellon",
        "--excellon-separate-th", "--generate-map", "--map-format", "gerberx2", PCB)
    zpath = os.path.join(FAB, "glyph-carrier-gerbers.zip")
    with zipfile.ZipFile(zpath, "w", zipfile.ZIP_DEFLATED) as z:
        for f in sorted(os.listdir(gerb)):
            z.write(os.path.join(gerb, f), f)

    # Placement (CPL) in JLCPCB's columns, top and bottom.
    pos = os.path.join(ROOT, "build", "pos.csv")
    run("pcb", "export", "pos", "--output", pos, "--format", "csv", "--units", "mm", "--side", "both", PCB)
    with open(pos, encoding="utf-8") as f:
        rows = list(csv.DictReader(f))
    with open(os.path.join(FAB, "glyph-carrier-cpl.csv"), "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(["Designator", "Mid X", "Mid Y", "Layer", "Rotation"])
        for r in rows:
            if r["Ref"].startswith("H"):
                continue
            w.writerow([r["Ref"], r["PosX"] + "mm", r["PosY"] + "mm",
                        "Top" if r["Side"] == "top" else "Bottom", r["Rot"]])

    # BOM: one line per kind of part, with the manufacturer part to match at LCSC.
    groups = {}
    for p in design.PARTS:
        if not p["mpn"]:
            continue
        key = (p["value"], p["fp"], p["mpn"])
        groups.setdefault(key, []).append(p["ref"])
    with open(os.path.join(FAB, "glyph-carrier-bom.csv"), "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(["Comment", "Designator", "Footprint", "Quantity", "MPN"])
        for (value, fp, mpn), refs in sorted(groups.items(), key=lambda kv: kv[1][0]):
            w.writerow([value, ",".join(refs), fp.split(":")[1], len(refs), mpn])

    run("sch", "export", "pdf", "--output", os.path.join(ROOT, "glyph-carrier-schematic.pdf"), SCH)
    for side in ("top", "bottom"):
        run("pcb", "render", "--output", os.path.join(ROOT, "glyph-carrier-%s.png" % side),
            "--side", side, "--width", "1600", "--height", "1000", "--quality", "high",
            "--background", "opaque", PCB)
    print("wrote", FAB)


if __name__ == "__main__":
    main()
