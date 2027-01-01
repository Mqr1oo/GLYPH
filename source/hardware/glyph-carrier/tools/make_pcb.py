"""Builds ../glyph-carrier.kicad_pcb from design.py with KiCad's own Python:
outline, footprints in place with their nets (linked to the schematic's
symbols), the battery leads pre-routed wide, then Freerouting for the rest,
then ground on both layers.

    "C:\\Program Files\\KiCad\\9.0\\bin\\python.exe" make_pcb.py [--no-route]
"""
import math
import os
import subprocess
import sys

import pcbnew

import design
from make_schematic import uid

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT_DIR = os.path.normpath(os.path.join(HERE, ".."))
PCB = os.path.join(ROOT_DIR, "glyph-carrier.kicad_pcb")
DSN = os.path.join(ROOT_DIR, "build", "glyph-carrier.dsn")
SES = os.path.join(ROOT_DIR, "build", "glyph-carrier.ses")
FP_DIR = r"C:\Program Files\KiCad\9.0\share\kicad\footprints"
CLI = r"C:\Program Files\KiCad\9.0\bin\kicad-cli.exe"
# Freerouting 1.9.0 on Java 21 (Android Studio's): the 2.5 Windows build
# crashes in its routing thread and never finishes.
TOOLS = os.path.normpath(os.path.join(ROOT_DIR, "..", "..", "..", "tools-pcb"))
FREEROUTING = [r"C:\Program Files\Android\Android Studio\jbr\bin\java.exe", "-jar",
               os.path.join(TOOLS, "freerouting-1.9.0.jar")]

X0, Y0 = 100.0, 100.0          # the board's top left corner on the sheet
CORNER = 2.5                    # outline corner radius


def mm(v):
    return pcbnew.FromMM(v)


def pt(x, y):
    return pcbnew.VECTOR2I(mm(X0 + x), mm(Y0 + y))


def outline(board):
    w, h, r = design.BOARD_W, design.BOARD_H, CORNER

    def seg(a, b):
        s = pcbnew.PCB_SHAPE(board, pcbnew.SHAPE_T_SEGMENT)
        s.SetLayer(pcbnew.Edge_Cuts)
        s.SetWidth(mm(0.1))
        s.SetStart(pt(*a))
        s.SetEnd(pt(*b))
        board.Add(s)

    def arc(start, mid, end):
        s = pcbnew.PCB_SHAPE(board, pcbnew.SHAPE_T_ARC)
        s.SetLayer(pcbnew.Edge_Cuts)
        s.SetWidth(mm(0.1))
        s.SetArcGeometry(pt(*start), pt(*mid), pt(*end))
        board.Add(s)

    k = r * (1 - math.sqrt(0.5))
    seg((r, 0), (w - r, 0))
    arc((w - r, 0), (w - k, k), (w, r))
    seg((w, r), (w, h - r))
    arc((w, h - r), (w - k, h - k), (w - r, h))
    seg((w - r, h), (r, h))
    arc((r, h), (k, h - k), (0, h - r))
    seg((0, h - r), (0, r))
    arc((0, r), (k, k), (r, 0))


def text(board, s, x, y, size=1.0, layer=pcbnew.F_SilkS, bold=False):
    t = pcbnew.PCB_TEXT(board)
    t.SetText(s)
    t.SetPosition(pt(x, y))
    t.SetLayer(layer)
    t.SetTextSize(pcbnew.VECTOR2I(mm(size), mm(size)))
    t.SetTextThickness(mm(size * (0.2 if bold else 0.15)))
    if layer == pcbnew.B_SilkS:
        t.SetMirrored(True)
    board.Add(t)


def zone(board, net, layer):
    z = pcbnew.ZONE(board)
    z.SetLayer(layer)
    z.SetNet(net)
    z.SetLocalClearance(mm(0.3))
    z.SetMinThickness(mm(0.25))
    z.SetPadConnection(pcbnew.ZONE_CONNECTION_THERMAL)
    z.SetThermalReliefGap(mm(0.3))
    z.SetThermalReliefSpokeWidth(mm(0.35))
    poly = z.Outline()
    poly.NewOutline()
    m = 0.3
    for (x, y) in ((m, m), (design.BOARD_W - m, m), (design.BOARD_W - m, design.BOARD_H - m), (m, design.BOARD_H - m)):
        poly.Append(mm(X0 + x), mm(Y0 + y))
    board.Add(z)


def track(board, net, a, b, width, layer):
    t = pcbnew.PCB_TRACK(board)
    t.SetStart(a)
    t.SetEnd(b)
    t.SetWidth(mm(width))
    t.SetLayer(layer)
    t.SetNet(net)
    t.SetLocked(True)
    board.Add(t)


def via(board, net, p):
    v = pcbnew.PCB_VIA(board)
    v.SetPosition(p)
    v.SetWidth(mm(0.8))
    v.SetDrill(mm(0.4))
    v.SetNet(net)
    v.SetLocked(True)
    board.Add(v)


def pad_pos(fp, number):
    for p in fp.Pads():
        if p.GetNumber() == number:
            return p.GetPosition()
    raise KeyError(fp.GetReference() + " pad " + number)


def schematic_nets():
    """(reference, pin) -> net name, from the schematic's own netlist."""
    from kicadlib import find, find_all, parse
    netfile = os.path.join(ROOT_DIR, "build", "glyph-carrier.net")
    subprocess.run([CLI, "sch", "export", "netlist", "--format", "kicadsexpr", "-o", netfile,
                    os.path.join(ROOT_DIR, "glyph-carrier.kicad_sch")], check=True, stdout=subprocess.DEVNULL)
    with open(netfile, encoding="utf-8") as f:
        root = parse(f.read())
    out = {}
    for n in find_all(find(root, "nets"), "net"):
        name = find(n, "name")[1]
        for node in find_all(n, "node"):
            out[(find(node, "ref")[1], find(node, "pin")[1])] = name
    return out


def main():
    route = "--no-route" not in sys.argv
    os.makedirs(os.path.dirname(DSN), exist_ok=True)
    board = pcbnew.NewBoard(PCB)
    board.SetCopperLayerCount(2)

    # The nets are the schematic's, exactly as KiCad names them ("/SDA",
    # "unconnected-(U1-TXD-Pad13)"), so the board and the schematic agree.
    pin_net = schematic_nets()
    nets = {}

    def net(name):
        if name not in nets:
            n = pcbnew.NETINFO_ITEM(board, name)
            board.Add(n)
            nets[name] = n
        return nets[name]

    def label(short):
        return net("/" + short)

    fps = {}
    for p in design.PARTS:
        lib, name = p["fp"].split(":")
        fp = pcbnew.FootprintLoad(os.path.join(FP_DIR, lib + ".pretty"), name)
        if fp is None:
            raise SystemExit("no footprint " + p["fp"])
        fp.SetReference(p["ref"])
        fp.SetValue(p["value"])
        fp.SetFPIDAsString(p["fp"])
        # linked to its symbol, as "Update PCB from schematic" would
        fp.SetPath(pcbnew.KIID_PATH("/" + uid("sym", p["ref"])))
        if hasattr(fp, "SetSheetfile"):
            fp.SetSheetfile("glyph-carrier.kicad_sch")
            fp.SetSheetname("Root")
        x, y, rot, side = p["pcb"]
        board.Add(fp)
        fp.SetPosition(pt(x, y))
        fp.SetOrientationDegrees(rot)
        if side == "B":
            fp.Flip(fp.GetPosition(), pcbnew.FLIP_DIRECTION_LEFT_RIGHT)
        for pad in fp.Pads():
            n = pin_net.get((p["ref"], pad.GetNumber()))
            if n:
                pad.SetNet(net(n))
        # The SHT4x footprint's keep-out hugs its pads so closely that
        # Freerouting cannot reach them; it goes, and a board rule area
        # keeps the ground pour from under the sensor instead (below).
        for z in list(fp.Zones()):
            fp.Remove(z)
        fps[p["ref"]] = fp

    outline(board)

    # The battery's current runs wide and is laid by hand: cell (+) up the
    # back to a via beside the switch's common pin, and from the switch's ON
    # pin along the front to the lead for the LilyGO.
    vbat, vsw = label("VBAT"), label("VBAT_SW")
    bt_plus = pad_pos(fps["BT1"], "1")
    sw_com, sw_on = pad_pos(fps["SW1"], "2"), pad_pos(fps["SW1"], "1")
    j3_plus = pad_pos(fps["J3"], "1")
    v1 = pcbnew.VECTOR2I(bt_plus.x, sw_com.y)
    track(board, vbat, bt_plus, v1, 0.8, pcbnew.B_Cu)
    via(board, vbat, v1)
    track(board, vbat, v1, sw_com, 0.6, pcbnew.F_Cu)
    bend = pcbnew.VECTOR2I(j3_plus.x, sw_on.y)
    track(board, vsw, sw_on, bend, 0.6, pcbnew.F_Cu)
    track(board, vsw, bend, j3_plus, 0.6, pcbnew.F_Cu)

    # Words on the board
    text(board, "GLYPH carrier v1", 60.0, 46.3, 1.2, bold=True)
    for ref, label in (("SW2", "A"), ("SW3", "B"), ("SW4", "C")):
        p = fps[ref].GetPosition()
        text(board, label, pcbnew.ToMM(p.x) - X0, pcbnew.ToMM(p.y) - Y0 - 4.6, 1.6, bold=True)
    text(board, "LilyGO", 36.0, 7.2, 0.8)
    text(board, "Qwiic", 48.0, 7.2, 0.8)
    text(board, "BAT", 66.0, 10.4, 0.8)
    text(board, "ON", 78.4, 16.6, 0.8)
    text(board, "18650 underneath", 43.0, 32.0, 0.9)
    text(board, "GLYPH carrier v1 - 18650 this side", 43.0, 24.0, 1.0, pcbnew.B_SilkS)

    pcbnew.SaveBoard(PCB, board)

    # Routing and the ground pour work on the board as saved and read back:
    # the Specctra export stops on a board only built in memory.
    board = pcbnew.LoadBoard(PCB)
    if route:
        if not pcbnew.ExportSpecctraDSN(board, DSN):
            raise SystemExit("DSN export failed")
        print("routing with Freerouting...", flush=True)
        if os.path.exists(SES):
            os.remove(SES)
        subprocess.run(FREEROUTING + ["-de", DSN, "-do", SES, "-mp", "100", "-dct", "0"], check=True, timeout=1200)
        if not os.path.exists(SES):
            raise SystemExit("Freerouting wrote no session")
        if not pcbnew.ImportSpecctraSES(board, SES):
            raise SystemExit("SES import failed")

    # No copper pour under the humidity sensor, on either side: a ground
    # plane there carries the board's warmth into it.
    sx, sy = [pcbnew.ToMM(v) for v in (board.FindFootprintByReference("U4").GetPosition().x,
                                        board.FindFootprintByReference("U4").GetPosition().y)]
    for layer in (pcbnew.F_Cu, pcbnew.B_Cu):
        ra = pcbnew.ZONE(board)
        ra.SetIsRuleArea(True)
        ra.SetLayer(layer)
        ra.SetDoNotAllowCopperPour(True)
        ra.SetDoNotAllowTracks(False)
        ra.SetDoNotAllowVias(False)
        ra.SetDoNotAllowPads(False)
        ra.SetDoNotAllowFootprints(False)
        o = ra.Outline()
        o.NewOutline()
        for dx, dy in ((-1.6, -1.4), (1.6, -1.4), (1.6, 1.4), (-1.6, 1.4)):
            o.Append(mm(sx + dx), mm(sy + dy))
        board.Add(ra)

    # Ground on both sides, poured last so it flows around the tracks.
    gnd = board.FindNet("/GND")
    zone(board, gnd, pcbnew.F_Cu)
    zone(board, gnd, pcbnew.B_Cu)
    board.BuildConnectivity()          # without it the fill ignores pads and holes
    pcbnew.ZONE_FILLER(board).Fill(board.Zones())
    pcbnew.SaveBoard(PCB, board)
    print("wrote", PCB)


if __name__ == "__main__":
    main()
