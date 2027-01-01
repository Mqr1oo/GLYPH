import pcbnew, sys
FP = r"C:\Program Files\KiCad\9.0\share\kicad\footprints"
for spec in sys.argv[1:]:
    lib, name = spec.split(":")
    fp = pcbnew.FootprintLoad(FP + "\\" + lib + ".pretty", name)
    bb = fp.GetBoundingBox(False)
    print("==", spec, "bbox mm: x %.2f..%.2f y %.2f..%.2f" % (pcbnew.ToMM(bb.GetLeft()), pcbnew.ToMM(bb.GetRight()), pcbnew.ToMM(bb.GetTop()), pcbnew.ToMM(bb.GetBottom())))
    for p in fp.Pads():
        pos = p.GetPosition()
        print("  pad %-4s at (%.2f, %.2f) size %.2fx%.2f %s" % (p.GetNumber(), pcbnew.ToMM(pos.x), pcbnew.ToMM(pos.y), pcbnew.ToMM(p.GetSize().x), pcbnew.ToMM(p.GetSize().y), "THT" if p.GetAttribute()==pcbnew.PAD_ATTRIB_PTH else ""))
