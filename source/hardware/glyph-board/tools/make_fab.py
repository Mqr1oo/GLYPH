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
NAME = design.PROJECT
PCB = os.path.join(ROOT, NAME + ".kicad_pcb")
SCH = os.path.join(ROOT, NAME + ".kicad_sch")

# JLCPCB's part models don't all share KiCad's zero orientation. These turns
# (degrees counter-clockwise, added to the CPL rotation) put pin 1 of JLCPCB's
# model on KiCad's pad 1, as checked in JLCPCB's placement viewer; by LCSC
# number, since it's that part's model that is turned.
JLC_TURN = {
    "C7519": 270,      # USBLC6-2SC6, SOT-23-6
    "C5125736": 270,   # CH221K, SOT-23-6
    "C478483": 270,    # LIS3MDL, LGA-12
    "C7827": 180,      # SN74LVC1G04, SOT-23-5
    "C57790": 180,     # PCF8574TS, SSOP-20
    "C469327": 180,    # Si1308EDL, SOT-323
    "C3172723": 90,    # SMA edge jack: barrel out over the top edge
}


def run(*args):
    subprocess.run([CLI] + list(args), check=True, stdout=subprocess.DEVNULL)


def main():
    os.makedirs(FAB, exist_ok=True)
    gerb = os.path.join(ROOT, "build", "gerbers")
    os.makedirs(gerb, exist_ok=True)
    for f in os.listdir(gerb):
        os.remove(os.path.join(gerb, f))
    layers = "F.Cu,In1.Cu,In2.Cu,B.Cu,F.Paste,B.Paste,F.SilkS,B.SilkS,F.Mask,B.Mask,Edge.Cuts"
    run("pcb", "export", "gerbers", "--output", gerb + os.sep, "--layers", layers,
        "--subtract-soldermask", "--use-drill-file-origin", PCB)
    run("pcb", "export", "drill", "--output", gerb + os.sep, "--format", "excellon",
        "--excellon-separate-th", "--generate-map", "--map-format", "gerberx2", PCB)
    zpath = os.path.join(FAB, NAME + "-gerbers.zip")
    with zipfile.ZipFile(zpath, "w", zipfile.ZIP_DEFLATED) as z:
        for f in sorted(os.listdir(gerb)):
            z.write(os.path.join(gerb, f), f)
    cpl()
    bom()
    run("sch", "export", "pdf", "--output", os.path.join(ROOT, NAME + "-schematic.pdf"), SCH)
    for side in ("top", "bottom"):
        run("pcb", "render", "--output", os.path.join(ROOT, NAME + "-%s.png" % side),
            "--side", side, "--width", "1600", "--height", "1000", "--quality", "high",
            "--background", "opaque", "--zoom", "1.4", PCB)
    # and one from above the front edge, to see the parts standing
    run("pcb", "render", "--output", os.path.join(ROOT, NAME + "-3d.png"), "--width", "1600",
        "--height", "1000", "--quality", "high", "--background", "opaque", "--perspective",
        "--rotate", "'-50,0,0'", "--zoom", "1.2", PCB)    # quoted: a bare -50 reads as an option
    print("wrote", FAB)


def cpl():
    """Placement (CPL) in JLCPCB's columns, top and bottom."""
    os.makedirs(os.path.join(ROOT, "build"), exist_ok=True)
    pos = os.path.join(ROOT, "build", "pos.csv")
    run("pcb", "export", "pos", "--output", pos, "--format", "csv", "--units", "mm", "--side", "both", PCB)
    with open(pos, encoding="utf-8") as f:
        rows = list(csv.DictReader(f))
    lcsc = {p["ref"]: design.LCSC.get(p["mpn"]) for p in design.PARTS}
    with open(os.path.join(FAB, NAME + "-cpl.csv"), "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(["Designator", "Mid X", "Mid Y", "Layer", "Rotation"])
        for r in rows:
            if r["Ref"].startswith("H"):
                continue          # holes
            rot = (float(r["Rot"]) + JLC_TURN.get(lcsc.get(r["Ref"]), 0)) % 360
            w.writerow([r["Ref"], r["PosX"] + "mm", r["PosY"] + "mm",
                        "Top" if r["Side"] == "top" else "Bottom", "%.6f" % rot])


def bom():
    """One line per kind of part, with the manufacturer part and its LCSC
    number (JLCPCB matches the part by it; blank: JLCPCB's Global Sourcing)."""
    groups = {}
    for p in design.PARTS:
        if not p["mpn"]:
            continue
        key = (p["value"], p["fp"], p["mpn"])
        groups.setdefault(key, []).append(p["ref"])
    with open(os.path.join(FAB, NAME + "-bom.csv"), "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(["Comment", "Designator", "Footprint", "Quantity", "MPN", "LCSC Part #"])
        for (value, fp, mpn), refs in sorted(groups.items(), key=lambda kv: kv[1][0]):
            w.writerow([value, ",".join(refs), fp.split(":")[1], len(refs), mpn, design.LCSC.get(mpn, "")])


if __name__ == "__main__":
    main()
