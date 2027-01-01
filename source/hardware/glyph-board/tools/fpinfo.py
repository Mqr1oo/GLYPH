"""Courtyard size and pads of footprints, to plan a placement:

    "C:\Program Files\KiCad\9.0\bin\python.exe" fpinfo.py Lib:Name [...] [--pads]
"""
import sys

import pcbnew

FP = r"C:\Program Files\KiCad\9.0\share\kicad\footprints"
show_pads = "--pads" in sys.argv
for spec in [a for a in sys.argv[1:] if not a.startswith("--")]:
    lib, name = spec.split(":")
    fp = pcbnew.FootprintLoad(FP + "\\" + lib + ".pretty", name)
    cy = fp.GetCourtyard(pcbnew.F_CrtYd).BBox() if fp.GetCourtyard(pcbnew.F_CrtYd).OutlineCount() else fp.GetBoundingBox(False)
    mm = pcbnew.ToMM
    print("%-75s courtyard x %6.2f..%6.2f  y %6.2f..%6.2f  (%.1f x %.1f)  zones %d" % (
        spec, mm(cy.GetLeft()), mm(cy.GetRight()), mm(cy.GetTop()), mm(cy.GetBottom()),
        mm(cy.GetWidth()), mm(cy.GetHeight()), len(list(fp.Zones()))))
    if show_pads:
        for p in fp.Pads():
            pos = p.GetPosition()
            print("    pad %-4s (%.2f, %.2f) %.2fx%.2f" % (p.GetNumber(), mm(pos.x), mm(pos.y), mm(p.GetSize().x), mm(p.GetSize().y)))
