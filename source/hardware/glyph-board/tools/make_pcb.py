"""Builds ../glyph-board.kicad_pcb from design.py with KiCad's own Python:
the project's rules, a 4-layer board, footprints with their nets (linked to
the schematic's symbols) and 3D models, the small parts placed beside the
pads they serve, what the silkscreen says, the antenna line to the SMA jack,
copper kept from under the lightning coil and the 9-axis sensors, ground as
a plane on layer 2, Freerouting for the tracks, then ground poured on the
other layers.

    "C:\\Program Files\\KiCad\\9.0\\bin\\python.exe" make_pcb.py [--no-route]
"""
import json
import math
import os
import re
import shutil
import subprocess
import sys

import pcbnew

import design

# KiCad's own debug checks (a footprint outline it closes itself, in the
# Specctra export) would open a dialog each and wait for a click.
try:
    import wx
    wx.DisableAsserts()
except Exception:
    pass
from make_schematic import uid

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT_DIR = os.path.normpath(os.path.join(HERE, ".."))
NAME = design.PROJECT
PCB = os.path.join(ROOT_DIR, NAME + ".kicad_pcb")
PRO = os.path.join(ROOT_DIR, NAME + ".kicad_pro")
DRU = os.path.join(ROOT_DIR, NAME + ".kicad_dru")
DSN = os.path.join(ROOT_DIR, "build", NAME + ".dsn")
SES = os.path.join(ROOT_DIR, "build", NAME + ".ses")
FP_DIR = r"C:\Program Files\KiCad\9.0\share\kicad\footprints"
LOCAL_FP = {"GLYPH": os.path.join(ROOT_DIR, "glyph.pretty")}
CLI = r"C:\Program Files\KiCad\9.0\bin\kicad-cli.exe"
# Freerouting 1.9.0 on Java 21 (Android Studio's): the 2.5 Windows build
# crashes in its routing thread and never finishes.
TOOLS = os.path.normpath(os.path.join(ROOT_DIR, "..", "..", "..", "tools-pcb"))
FREEROUTING = [r"C:\Program Files\Android\Android Studio\jbr\bin\java.exe", "-jar",
               os.path.join(TOOLS, "freerouting-1.9.0.jar")]

X0, Y0 = 100.0, 100.0          # the board's top left corner on the sheet
ANTENNA_SIDE = 2.8             # mm kept clear beside the ESP32's antenna
REMOVED = []
ROUTE_TRIES = 6
KICAD_CLI = os.path.join(os.path.dirname(sys.executable), "kicad-cli.exe")   # beside KiCad's python
CORNER = 2.0                    # outline corner radius
GND_PLANE = pcbnew.In1_Cu

# 3D models in place of the library's (not installed, or none): make_models.py
# writes them, each in its footprint's own frame. The holder gets its cell.
KICAD_3D = "${KICAD9_3DMODEL_DIR}/"
OWN_3D = "${KIPRJMOD}/3d/"
MODELS = {
    "ESP32-S2-MINI-1": [OWN_3D + "ESP32-S3-MINI-1.wrl"],
    "Ai-Thinker-Ra-01-LoRa": [OWN_3D + "Ra-01SH.wrl"],
    "ublox_SAM-M8Q": [OWN_3D + "SAM-M8Q.wrl"],
    "USB_C_Receptacle_HRO_TYPE-C-31-M-12": [OWN_3D + "USB-C_HRO_TYPE-C-31-M-12.wrl"],
    "JST_SH_SM04B-SRSS-TB_1x04-1MP_P1.00mm_Horizontal": [OWN_3D + "JST_SH_SM04B-SRSS-TB.wrl"],
    "Jushuo_AFC07-S24FCA-00_1x24-1MP_P0.50_Horizontal": [OWN_3D + "FPC_Jushuo_AFC07-S24FCA.wrl"],
    "Sensirion_DFN-4_1.5x1.5mm_P0.8mm_SHT4x_NoCentralPad": [OWN_3D + "SHT40.wrl"],
    "Sensortech_MiCS_5x7mm_P1.25mm": [OWN_3D + "MiCS-5524.wrl"],
    "MLPQ-16-1EP_4x4mm_P0.65mm_EP2.8x2.8mm": [OWN_3D + "AS3935_MLPQ-16.wrl"],
    "BatteryHolder_MPD_BH-18650-PC": [KICAD_3D + "Battery.3dshapes/BatteryHolder_MPD_BH-18650-PC2.wrl",
                                      OWN_3D + "Cell_18650.wrl"],
}

# The parts' names on the silkscreen: text height (mm), and room from the part.
LABEL_SIZE, LABEL_GAP = 0.9, 0.35


def mm(v):
    return pcbnew.FromMM(v)


def pt(x, y):
    return pcbnew.VECTOR2I(mm(X0 + x), mm(Y0 + y))


# ---------------------------------------------------------------- project
def write_project():
    """The rules (JLCPCB 4-layer) and net classes, in the .kicad_pro the
    board, DRC and the Specctra export read."""
    classes = [dict(name="Default", clearance=0.15, track_width=0.2, via_diameter=0.6, via_drill=0.3,
                    priority=2147483647)]
    patterns = []
    for i, (cname, c) in enumerate(design.NET_CLASSES.items()):
        classes.append(dict(name=cname, clearance=c["clearance"], track_width=c["track"],
                            via_diameter=c["via"][0], via_drill=c["via"][1], priority=i))
        patterns += [dict(netclass=cname, pattern=n) for n in c["nets"]]
    for c in classes:
        c.update(bus_width=12, diff_pair_gap=0.25, diff_pair_via_gap=0.25, diff_pair_width=0.2, line_style=0,
                 microvia_diameter=0.3, microvia_drill=0.1, pcb_color="rgba(0, 0, 0, 0.000)",
                 schematic_color="rgba(0, 0, 0, 0.000)", wire_width=6)
    pro = {
        "board": {"design_settings": {
            "defaults": {"board_outline_line_width": 0.1, "copper_line_width": 0.2, "copper_text_size_h": 1.5,
                         "copper_text_size_v": 1.5, "silk_line_width": 0.12, "silk_text_size_h": 0.8,
                         "silk_text_size_v": 0.8, "silk_text_thickness": 0.12},
            "rules": {"min_clearance": 0.127, "min_connection": 0.127, "min_copper_edge_clearance": 0.3,
                      "min_hole_clearance": 0.25, "min_hole_to_hole": 0.25, "min_through_hole_diameter": 0.3,
                      "min_track_width": 0.127, "min_via_annular_width": 0.13, "min_via_diameter": 0.5,
                      "min_text_height": 0.6, "min_text_thickness": 0.08, "min_silk_clearance": 0.0,
                      "use_height_for_length_calcs": True},
            "rule_severities": {"silk_overlap": "ignore", "silk_over_copper": "ignore",
                                "silk_edge_clearance": "ignore", "text_height": "warning",
                                "lib_footprint_issues": "ignore", "lib_footprint_mismatch": "ignore"},
        }},
        "meta": {"filename": NAME + ".kicad_pro", "version": 3},
        "net_settings": {"classes": classes, "meta": {"version": 4}, "net_colors": None,
                         "netclass_assignments": None, "netclass_patterns": patterns},
        "pcbnew": {"last_paths": {}},
        "schematic": {"legacy_lib_dir": "", "legacy_lib_list": []},
        "sheets": [[uid("root"), "Root"]],
    }
    with open(PRO, "w", encoding="utf-8", newline="\n") as f:
        json.dump(pro, f, indent=2)
    # The SMA jack straddles the edge, its pads up to it, as an edge-mount
    # jack must; ST's land pattern for the barometer has its pads 0.13 mm
    # apart; a pad that takes one spoke of the ground pour is enough.
    with open(DRU, "w", encoding="utf-8", newline="\n") as f:
        f.write('(version 1)\n'
                '(rule "SMA jack on the edge"\n'
                '\t(condition "A.memberOfFootprint(\'J8\')")\n'
                '\t(constraint edge_clearance (min 0mm)))\n'
                '(rule "the barometer\'s own pads, 0.13 mm apart"\n'
                '\t(condition "A.Type == \'Pad\' && B.Type == \'Pad\' && A.memberOfFootprint(\'U14\') '
                '&& B.memberOfFootprint(\'U14\')")\n'
                '\t(constraint clearance (min 0.1mm)))\n'
                '(rule "one spoke is enough"\n'
                '\t(constraint min_resolved_spokes 1))\n')


# ---------------------------------------------------------------- board pieces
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


def text(board, s, x, y, size=1.0, layer=pcbnew.F_SilkS, bold=False, angle=0, align="center"):
    t = pcbnew.PCB_TEXT(board)
    t.SetText(s)
    t.SetPosition(pt(x, y))
    t.SetLayer(layer)
    t.SetTextSize(pcbnew.VECTOR2I(mm(size), mm(size)))
    t.SetTextThickness(mm(size * (0.2 if bold else 0.15)))
    t.SetTextAngleDegrees(angle)
    t.SetHorizJustify({"left": pcbnew.GR_TEXT_H_ALIGN_LEFT, "right": pcbnew.GR_TEXT_H_ALIGN_RIGHT,
                       "center": pcbnew.GR_TEXT_H_ALIGN_CENTER}[align])
    if layer == pcbnew.B_SilkS:
        t.SetMirrored(True)
    board.Add(t)
    return t


def box_of(t, gap=0.25):
    """A text's box in board mm, a little bigger."""
    bb = t.GetBoundingBox()
    return (pcbnew.ToMM(bb.GetLeft()) - X0 - gap, pcbnew.ToMM(bb.GetTop()) - Y0 - gap,
            pcbnew.ToMM(bb.GetRight()) - X0 + gap, pcbnew.ToMM(bb.GetBottom()) - Y0 + gap)


def label(board, fp, words, side, angle=0):
    """The part's name beside its courtyard (the part on the board): N, S,
    E or W of it; at 90 degrees it reads up the part's side."""
    rs = [(max(r[0], 0.0), max(r[1], 0.0), min(r[2], design.BOARD_W), min(r[3], design.BOARD_H))
          for r in rects_of(fp, pcbnew.F_CrtYd)]
    rs = [r for r in rs if r[0] < r[2] and r[1] < r[3]]
    x0, y0 = min(r[0] for r in rs), min(r[1] for r in rs)
    x1, y1 = max(r[2] for r in rs), max(r[3] for r in rs)
    h = LABEL_SIZE / 2 + LABEL_GAP
    if angle:
        x = x1 + h if side == "E" else x0 - h
        return text(board, words, x, (y0 + y1) / 2, LABEL_SIZE, bold=True, angle=angle)
    x, y, align = {"N": ((x0 + x1) / 2, y0 - h, "center"), "S": ((x0 + x1) / 2, y1 + h, "center"),
                   "W": (x0 - LABEL_GAP, (y0 + y1) / 2, "right"),
                   "E": (x1 + LABEL_GAP, (y0 + y1) / 2, "left")}[side]
    return text(board, words, x, y, LABEL_SIZE, bold=True, align=align)


def keepout(board, x0, y0, x1, y1, layers, tracks=True, vias=True, pour=True):
    """A rule area: no tracks, vias or ground pour there, on those layers."""
    z = pcbnew.ZONE(board)
    z.SetIsRuleArea(True)
    ls = pcbnew.LSET()
    for layer in layers:
        ls.AddLayer(layer)
    z.SetLayerSet(ls)
    z.SetDoNotAllowTracks(tracks)
    z.SetDoNotAllowVias(vias)
    z.SetDoNotAllowCopperPour(pour)
    z.SetDoNotAllowPads(False)
    z.SetDoNotAllowFootprints(False)
    poly = z.Outline()
    poly.NewOutline()
    for (x, y) in ((x0, y0), (x1, y0), (x1, y1), (x0, y1)):
        poly.Append(mm(X0 + x), mm(Y0 + y))
    board.Add(z)


def track(board, net, a, b, width, layer=pcbnew.F_Cu):
    t = pcbnew.PCB_TRACK(board)
    t.SetStart(a)
    t.SetEnd(b)
    t.SetWidth(mm(width))
    t.SetLayer(layer)
    t.SetNet(net)
    t.SetLocked(True)
    board.Add(t)


def via(board, net, x, y, size=0.6, drill=0.3):
    v = pcbnew.PCB_VIA(board)
    v.SetPosition(pt(x, y))
    v.SetWidth(mm(size))
    v.SetDrill(mm(drill))
    v.SetNet(net)
    v.SetLocked(True)
    board.Add(v)


def zone(board, net, layer, priority=0):
    z = pcbnew.ZONE(board)
    z.SetLayer(layer)
    z.SetNet(net)
    z.SetLocalClearance(mm(0.25))
    z.SetMinThickness(mm(0.2))
    # SMD pads straight into the pour, holes through thermal spokes.
    z.SetPadConnection(pcbnew.ZONE_CONNECTION_THT_THERMAL)
    z.SetThermalReliefGap(mm(0.25))
    z.SetThermalReliefSpokeWidth(mm(0.3))
    z.SetAssignedPriority(priority)
    z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
    poly = z.Outline()
    poly.NewOutline()
    m = 0.3
    for (x, y) in ((m, m), (design.BOARD_W - m, m), (design.BOARD_W - m, design.BOARD_H - m), (m, design.BOARD_H - m)):
        poly.Append(mm(X0 + x), mm(Y0 + y))
    board.Add(z)
    return z


def antenna_on_board(fp):
    """The ESP32 module's footprint as for an antenna out past the edge: a
    keepout and a courtyard 45 mm wide and 20 mm beyond it. On this board
    the module sits whole, its antenna end at the edge: the courtyard
    becomes the module, the keepout comes back smaller (ANTENNA_SIDE) from
    main(), and the silk stops short of the edge. What comes off is kept
    in REMOVED: Python freeing it breaks pcbnew's wrappers."""
    for z in list(fp.Zones()):
        fp.Remove(z)
        REMOVED.append(z)
    for g in list(fp.GraphicalItems()):
        if g.GetLayer() == pcbnew.F_CrtYd:
            fp.Remove(g)
            REMOVED.append(g)
        elif g.GetLayer() == pcbnew.F_SilkS and g.GetClass() == "PCB_SHAPE" and min(
                g.GetStart().y, g.GetEnd().y) < mm(-9.9):
            if g.GetStart().x == g.GetEnd().x and max(g.GetStart().y, g.GetEnd().y) > mm(-8.0):
                for set_, get in ((g.SetStart, g.GetStart), (g.SetEnd, g.GetEnd)):
                    if get().y < mm(-9.9):
                        set_(pcbnew.VECTOR2I(get().x, mm(-9.0)))
            else:
                fp.Remove(g)
                REMOVED.append(g)
    r = pcbnew.PCB_SHAPE(fp, pcbnew.SHAPE_T_RECT)
    r.SetStart(pcbnew.VECTOR2I(mm(-7.95), mm(-10.0)))
    r.SetEnd(pcbnew.VECTOR2I(mm(7.95), mm(10.5)))
    r.SetLayer(pcbnew.F_CrtYd)
    r.SetWidth(mm(0.05))
    fp.Add(r)


def pad_of(fp, number):
    for p in fp.Pads():
        if p.GetNumber() == number:
            return p
    raise KeyError(fp.GetReference() + " pad " + number)


def schematic_nets():
    """(reference, pin) -> net name, from the schematic's own netlist."""
    from kicadlib import find, find_all, parse
    netfile = os.path.join(ROOT_DIR, "build", NAME + ".net")
    subprocess.run([CLI, "sch", "export", "netlist", "--format", "kicadsexpr", "-o", netfile,
                    os.path.join(ROOT_DIR, NAME + ".kicad_sch")], check=True, stdout=subprocess.DEVNULL)
    with open(netfile, encoding="utf-8") as f:
        root = parse(f.read())
    out = {}
    for n in find_all(find(root, "nets"), "net"):
        name = find(n, "name")[1]
        for node in find_all(n, "node"):
            out[(find(node, "ref")[1], find(node, "pin")[1])] = name
    return out


# ---------------------------------------------------------------- placement
def rects_of(fp, layer):
    """The courtyard as rectangles in board mm (an L or T shape becomes
    several), or the bounding box when there is no courtyard."""
    fp.BuildCourtyardCaches()
    poly = fp.GetCourtyard(layer)
    if poly.OutlineCount() == 0:
        bb = fp.GetBoundingBox(False)
        return [(pcbnew.ToMM(bb.GetLeft()) - X0, pcbnew.ToMM(bb.GetTop()) - Y0,
                 pcbnew.ToMM(bb.GetRight()) - X0, pcbnew.ToMM(bb.GetBottom()) - Y0)] if layer == pcbnew.F_CrtYd else []
    out = []
    for i in range(poly.OutlineCount()):
        o = poly.Outline(i)
        pts = [(pcbnew.ToMM(o.CPoint(k).x) - X0, pcbnew.ToMM(o.CPoint(k).y) - Y0) for k in range(o.PointCount())]
        ys = sorted({round(y, 3) for _, y in pts})
        if len(pts) > 12:                                  # round: its box
            xs = [x for x, _ in pts]
            out.append((min(xs), ys[0], max(xs), ys[-1]))
            continue
        for y0, y1 in zip(ys, ys[1:]):
            ym = (y0 + y1) / 2
            xs = []
            for (ax, ay), (bx, by) in zip(pts, pts[1:] + pts[:1]):
                if (ay <= ym) != (by <= ym):
                    xs.append(ax + (ym - ay) * (bx - ax) / (by - ay))
            xs.sort()
            for a, b in zip(xs[::2], xs[1::2]):
                out.append((a, y0, b, y1))
    return out


def grow(r, d):
    return (r[0] - d, r[1] - d, r[2] + d, r[3] + d)


def hit(a, b):
    return a[0] < b[2] and b[0] < a[2] and a[1] < b[3] and b[1] < a[3]


def margin_for(ref):
    # Room around chips and connectors for their tracks to get out.
    if ref in ("U1", "U8"):          # the ESP32's and the charger's fine pitch
        return 0.7
    if ref[0] in "UJ":
        return 0.45
    return 0.12


OFFSETS = sorted(((dx * 0.25, dy * 0.25) for dx in range(-80, 81) for dy in range(-80, 81)),
                 key=lambda d: d[0] * d[0] + d[1] * d[1])


def place_near(fp, anchor, occupied, report):
    """Puts fp at the free spot nearest the anchor point, upright or turned."""
    ax, ay = anchor
    lim = (0.6, 0.6, design.BOARD_W - 0.6, design.BOARD_H - 0.6)
    shapes = {}
    for rot in (0, 90):
        fp.SetOrientationDegrees(rot)
        fp.SetPosition(pt(0, 0))
        shapes[rot] = [grow(r, margin_for(fp.GetReference())) for r in rects_of(fp, pcbnew.F_CrtYd)]
    for dx, dy in OFFSETS:
        x, y = ax + dx, ay + dy
        for rot in (0, 90):
            rs = [(r[0] + x, r[1] + y, r[2] + x, r[3] + y) for r in shapes[rot]]
            if any(r[0] < lim[0] or r[1] < lim[1] or r[2] > lim[2] or r[3] > lim[3] for r in rs):
                continue
            if any(hit(r, o) for r in rs for o in occupied):
                continue
            fp.SetOrientationDegrees(rot)
            fp.SetPosition(pt(x, y))
            occupied.extend(rs)
            report.append("%-5s %5.1f mm from its anchor" % (fp.GetReference(), math.hypot(dx, dy)))
            return
    raise SystemExit("no room for " + fp.GetReference())


def rule_areas(board):
    """Every keepout: the board's and the footprints' own."""
    return [z for z in list(board.Zones()) + [z for fp in board.GetFootprints() for z in fp.Zones()]
            if z.GetIsRuleArea()]


def fanout(board, gnd, skip=(), avoid=()):
    """Every ground pin on top gets its own via down to the plane before
    routing, beside it (or in it, for a big pad) on a short track:
    Freerouting leaves ground pins to the pour, and the pour cannot reach
    them all. No via in the avoid boxes (board mm): the plane will not be
    there. Returns how many, and the pins left without one."""
    gc = gnd.GetNetCode()
    clear, r, w = mm(0.2), mm(0.3), mm(0.2)
    others = []                  # (polygon, layer) of every pad on another net
    for fp in board.GetFootprints():
        for p in fp.Pads():
            if p.GetNetCode() != gc:
                for layer in (pcbnew.F_Cu, pcbnew.B_Cu):
                    if p.IsOnLayer(layer):
                        others.append(p.GetEffectivePolygon(layer))
    gnd_smd = [(fp, p) for fp in board.GetFootprints() if fp.GetReference() not in skip
               for p in fp.Pads() if p.GetNetCode() == gc and p.GetAttribute() == pcbnew.PAD_ATTRIB_SMD
               and p.IsOnLayer(pcbnew.F_Cu)]
    own = [p.GetEffectivePolygon(pcbnew.F_Cu) for _, p in gnd_smd]
    banned = [z.Outline() for z in rule_areas(board) if z.GetDoNotAllowVias()]
    vias = [t.GetPosition() for t in board.GetTracks() if t.GetClass() == "PCB_VIA"]
    lines = [(pcbnew.SEG(t.GetStart(), t.GetEnd()), t.GetWidth() // 2) for t in board.GetTracks()
             if t.GetClass() == "PCB_TRACK" and t.GetNetCode() != gc]
    edge = mm(0.6)
    lo_x, lo_y = mm(X0) + edge + r, mm(Y0) + edge + r
    hi_x, hi_y = mm(X0 + design.BOARD_W) - edge - r, mm(Y0 + design.BOARD_H) - edge - r

    boxes = [(mm(X0 + x0) - r, mm(Y0 + y0) - r, mm(X0 + x1) + r, mm(Y0 + y1) + r) for x0, y0, x1, y1 in avoid]

    def via_ok(v, pad_poly):
        if not (lo_x <= v.x <= hi_x and lo_y <= v.y <= hi_y):
            return False
        if any(bx[0] <= v.x <= bx[2] and bx[1] <= v.y <= bx[3] for bx in boxes):
            return False
        if any((v.x - q.x) ** 2 + (v.y - q.y) ** 2 < (2 * r + clear) ** 2 for q in vias):
            return False
        if any(b.Collide(v, r) for b in banned):
            return False
        if any(o.Collide(v, r + clear) for o in others):
            return False
        if any(sg.Distance(v) < r + clear + hw for sg, hw in lines):
            return False
        # not on another ground pin (only its own)
        return not any(o.Collide(v, r) for o in own if o is not pad_poly)

    no_tracks = [z.Outline() for z in rule_areas(board) if z.GetDoNotAllowTracks() and z.IsOnLayer(pcbnew.F_Cu)]

    def track_ok(a, v):
        seg = pcbnew.SEG(a, v)
        tc = mm(0.15)                       # the default track clearance
        return (not any(o.Collide(seg, w // 2 + tc) for o in others)
                and not any(b.Collide(seg, w // 2) for b in no_tracks)
                and not any(seg.Distance(sg) < w // 2 + tc + hw for sg, hw in lines))

    count, left = 0, []
    for fp, p in gnd_smd:
        c = p.GetPosition()
        poly = p.GetEffectivePolygon(pcbnew.F_Cu)
        if any(poly.Collide(q, 0) for q in vias):            # one there already
            continue
        size = p.GetSize()
        if min(size.x, size.y) >= mm(1.0):                   # a big pad: in it
            if via_ok(c, poly):
                via(board, gnd, pcbnew.ToMM(c.x) - X0, pcbnew.ToMM(c.y) - Y0)
                vias.append(c)
                count += 1
                continue
        # away from the part's middle first
        f = fp.GetPosition()
        away = math.atan2(c.y - f.y, c.x - f.x) if (c.x, c.y) != (f.x, f.y) else 0.0
        angles = sorted((away + k * math.pi / 8 for k in range(16)),
                        key=lambda a: abs(math.remainder(a - away, 2 * math.pi)))
        done = False
        for d in [x / 10 for x in range(6, 26)]:
            for a in angles:
                v = pcbnew.VECTOR2I(int(c.x + mm(d) * math.cos(a)), int(c.y + mm(d) * math.sin(a)))
                if via_ok(v, poly) and track_ok(c, v):
                    via(board, gnd, pcbnew.ToMM(v.x) - X0, pcbnew.ToMM(v.y) - Y0)
                    track(board, gnd, c, v, 0.2)
                    vias.append(v)
                    count += 1
                    done = True
                    break
            if done:
                break
        if not done:
            left.append("%s.%s" % (fp.GetReference(), p.GetNumber()))
    return count, left


def escape(board, net, points, width, via_size=None):
    """A short track out of a pin Freerouting cannot get at (boxed in by
    its neighbours or the ground vias), through the points given, ending on
    a via when via_size is given: the router then meets it there. Says so
    if it would touch another net."""
    clear = mm(0.15)
    segs = [pcbnew.SEG(a, b) for a, b in zip(points, points[1:])]
    for fp in board.GetFootprints():
        for p in fp.Pads():
            if p.GetNetCode() != net.GetNetCode() and p.IsOnLayer(pcbnew.F_Cu):
                poly = p.GetEffectivePolygon(pcbnew.F_Cu)
                if any(poly.Collide(sg, mm(width) // 2 + clear) for sg in segs) or (
                        via_size and poly.Collide(points[-1], mm(via_size[0]) // 2 + clear)):
                    print("escape for %s touches %s.%s" % (net.GetNetname(), fp.GetReference(), p.GetNumber()))
    for a, b in zip(points, points[1:]):
        track(board, net, a, b, width)
    if via_size:
        via(board, net, pcbnew.ToMM(points[-1].x) - X0, pcbnew.ToMM(points[-1].y) - Y0, *via_size)


def prune(board, skip_net=None, only_net=None):
    """What the router left hanging off the pre-routed stubs it went round:
    a track end that meets no pad, via, track or pour of its net is cut
    back to the last thing that does meet the track (the router often joins
    a stub part way along), or the track goes if nothing does; a via must
    join two layers. skip_net (ground, before its pour) is left alone;
    only_net, after the pour, is the only one looked at. Returns how many
    were cut."""
    cut = 0

    def along(t, q):                      # 0 at the start, 1 at the end
        s, e = t.GetStart(), t.GetEnd()
        dx, dy = e.x - s.x, e.y - s.y
        n = dx * dx + dy * dy
        return 0.0 if n == 0 else min(1.0, max(0.0, ((q.x - s.x) * dx + (q.y - s.y) * dy) / n))

    while True:
        by_net, pads = {}, {}
        for t in board.GetTracks():
            code = t.GetNetCode()
            if (skip_net is None or code != skip_net.GetNetCode()) and (
                    only_net is None or code == only_net.GetNetCode()):
                by_net.setdefault(code, []).append(t)
        pours = {}
        for z in board.Zones():
            if not z.GetIsRuleArea() and (only_net is not None and z.GetNetCode() == only_net.GetNetCode()):
                for layer in z.GetLayerSet().Seq():
                    pours.setdefault(layer, []).append(z.GetFilledPolysList(layer))
        for fp in board.GetFootprints():
            for p in fp.Pads():
                pads.setdefault(p.GetNetCode(), []).append(p)
        changed = False
        for code, items in by_net.items():
            for t in items:
                if t.GetClass() != "PCB_TRACK":
                    c = t.GetPosition()
                    layers = {o.GetLayer() for o in items if o.GetClass() == "PCB_TRACK" and o.HitTest(c, 0)}
                    layers.update(l for l, fs in pours.items() if any(f.Contains(c) for f in fs))
                    for p in pads.get(code, ()):
                        if p.HitTest(c):
                            layers.update(l for l in (pcbnew.F_Cu, pcbnew.B_Cu) if p.IsOnLayer(l))
                    if len(layers) < 2:
                        board.Remove(t)
                        cut += 1
                        changed = True
                        break
                    continue
                layer = t.GetLayer()
                ps = [p for p in pads.get(code, ()) if p.IsOnLayer(layer)]
                os_ = [o for o in items if o is not t and o.IsOnLayer(layer)]

                fills = pours.get(layer, ())

                def meets(q):
                    return (any(p.HitTest(q) for p in ps) or any(o.HitTest(q, 0) for o in os_)
                            or any(f.Contains(q) for f in fills))

                if meets(t.GetStart()) and meets(t.GetEnd()):
                    continue
                # where along the track something of its net meets it
                hits = []
                for o in os_:
                    for q in ((o.GetStart(), o.GetEnd()) if o.GetClass() == "PCB_TRACK" else (o.GetPosition(),)):
                        if t.HitTest(q, 0):
                            hits.append(along(t, q))
                for p in ps:
                    if p.GetEffectivePolygon(layer).Collide(pcbnew.SEG(t.GetStart(), t.GetEnd()), t.GetWidth() // 2):
                        hits.append(along(t, p.GetPosition()))
                if meets(t.GetStart()):           # the end hangs: back to the farthest meeting
                    far = max(hits, default=0.0)
                    keep_from, keep_to = t.GetStart(), far
                else:                             # the start hangs
                    far = min(hits, default=1.0)
                    keep_from, keep_to = t.GetEnd(), 1.0 - far
                length = t.GetLength()
                if keep_to * length < mm(0.01):
                    board.Remove(t)
                else:
                    s0, e0 = t.GetStart(), t.GetEnd()
                    f = far
                    q = pcbnew.VECTOR2I(int(s0.x + (e0.x - s0.x) * f), int(s0.y + (e0.y - s0.y) * f))
                    if keep_from == s0:
                        t.SetEnd(q)
                    else:
                        t.SetStart(q)
                cut += 1
                changed = True
                break
            if changed:
                break
        if not changed:
            return cut


def stitch(board, gnd, step=1.0, spacing=2.5):
    """Ground vias wherever all four layers are poured ground around the
    spot: they tie every piece of the top pour to the plane on layer 2
    (Freerouting leaves the ground pins to the pour). Returns how many."""
    fills = []
    for z in board.Zones():
        if not z.GetIsRuleArea() and z.GetNetCode() == gnd.GetNetCode():
            for layer in z.GetLayerSet().Seq():
                fills.append(z.GetFilledPolysList(layer))
    banned = [z.Outline() for z in rule_areas(board) if z.GetDoNotAllowVias()]
    placed = [t.GetPosition() for t in board.GetTracks()
              if t.GetClass() == "PCB_VIA" and t.GetNetCode() == gnd.GetNetCode()]
    ring = [(math.cos(a * math.pi / 4), math.sin(a * math.pi / 4)) for a in range(8)]
    r = mm(0.3 + 0.05)

    def fits(p):
        spots = [p] + [pcbnew.VECTOR2I(int(p.x + r * cx), int(p.y + r * cy)) for cx, cy in ring]
        return all(all(f.Contains(s) for s in spots) for f in fills) and not any(b.Collide(p, r) for b in banned)

    count = 0
    x = 1.0
    while x < design.BOARD_W - 1.0:
        y = 1.0
        while y < design.BOARD_H - 1.0:
            p = pt(x, y)
            if all((p.x - q.x) ** 2 + (p.y - q.y) ** 2 >= mm(spacing) ** 2 for q in placed) and fits(p):
                via(board, gnd, x, y)
                placed.append(p)
                count += 1
            y += step
        x += step

    # Then every piece of the top pour the grid missed gets one, if it has
    # room for one anywhere.
    top = [z for z in board.Zones() if not z.GetIsRuleArea() and z.GetNetCode() == gnd.GetNetCode()
           and z.IsOnLayer(pcbnew.F_Cu)][0].GetFilledPolysList(pcbnew.F_Cu)
    lonely = []
    for i in range(top.OutlineCount()):
        o = top.Outline(i)
        if any(o.PointInside(q) for q in placed):
            continue
        bb = o.BBox()
        found = None
        yy = bb.GetTop()
        while yy <= bb.GetBottom() and not found:
            xx = bb.GetLeft()
            while xx <= bb.GetRight():
                p = pcbnew.VECTOR2I(xx, yy)
                if o.PointInside(p) and fits(p):
                    found = p
                    break
                xx += mm(0.1)
            yy += mm(0.1)
        if found:
            via(board, gnd, pcbnew.ToMM(found.x) - X0, pcbnew.ToMM(found.y) - Y0)
            placed.append(found)
            count += 1
        else:
            lonely.append("(%.1f, %.1f) %.1fx%.1f mm" % (pcbnew.ToMM(bb.Centre().x) - X0, pcbnew.ToMM(bb.Centre().y) - Y0,
                                                      pcbnew.ToMM(bb.GetWidth()), pcbnew.ToMM(bb.GetHeight())))
    if lonely:
        print("top pour pieces with no room for a via:", "; ".join(lonely))
    return count


# ---------------------------------------------------------------- main
def main():
    route = "--no-route" not in sys.argv
    os.makedirs(os.path.dirname(DSN), exist_ok=True)
    write_project()
    board = pcbnew.NewBoard(PCB)
    board.SetCopperLayerCount(4)
    board.SetLayerType(GND_PLANE, pcbnew.LT_POWER)

    # The nets are the schematic's, exactly as KiCad names them, so the
    # board and the schematic agree.
    pin_net = schematic_nets()
    nets = {}

    def net(name):
        if name not in nets:
            n = pcbnew.NETINFO_ITEM(board, name)
            board.Add(n)
            nets[name] = n
        return nets[name]

    fps = {}
    for p in design.PARTS:
        lib, name = p["fp"].split(":")
        fp = pcbnew.FootprintLoad(LOCAL_FP.get(lib) or os.path.join(FP_DIR, lib + ".pretty"), name)
        if fp is None:
            raise SystemExit("no footprint " + p["fp"])
        if name in MODELS:
            models = fp.Models()
            models.clear()
            for path in MODELS[name]:
                m = pcbnew.FP_3DMODEL()
                m.m_Filename = path
                models.push_back(m)
        if name == "ESP32-S2-MINI-1":
            antenna_on_board(fp)
        fp.SetReference(p["ref"])
        fp.SetValue(p["value"])
        fp.SetFPIDAsString(p["fp"])
        fp.SetPath(pcbnew.KIID_PATH("/" + uid("sym", p["ref"])))
        if hasattr(fp, "SetSheetfile"):
            fp.SetSheetfile(NAME + ".kicad_sch")
            fp.SetSheetname("Root")
        board.Add(fp)
        for pad in fp.Pads():
            n = pin_net.get((p["ref"], pad.GetNumber()))
            if n:
                pad.SetNet(net(n))
        # Small parts carry no reference on the silkscreen: there is no room,
        # and the placement file tells the assembler where each goes.
        # No references on the silkscreen: the parts that matter carry
        # their names (label()), and the placement file tells the assembler
        # where each goes.
        fp.Reference().SetVisible(False)
        fp.Reference().SetTextSize(pcbnew.VECTOR2I(mm(0.8), mm(0.8)))
        fp.Reference().SetTextThickness(mm(0.12))
        fp.Value().SetVisible(False)
        fps[p["ref"]] = fp

    # Fixed parts first; what the placer must keep clear of.
    occupied, raw, problems = [], [], []
    for p in design.PARTS:
        if not p["pcb"]:
            continue
        fp = fps[p["ref"]]
        x, y, rot, side = p["pcb"]
        fp.SetPosition(pt(x, y))
        fp.SetOrientationDegrees(rot)
        if side == "B":
            fp.Flip(fp.GetPosition(), pcbnew.FLIP_DIRECTION_LEFT_RIGHT)
            # its pins and pegs come through: keep the top clear around them
            for pad in fp.Pads():
                if pad.GetAttribute() in (pcbnew.PAD_ATTRIB_PTH, pcbnew.PAD_ATTRIB_NPTH):
                    c = pad.GetPosition()
                    cx, cy = pcbnew.ToMM(c.x) - X0, pcbnew.ToMM(c.y) - Y0
                    d = pcbnew.ToMM(max(pad.GetSize().x, pad.GetSize().y)) / 2 + 0.6
                    occupied.append((cx - d, cy - d, cx + d, cy + d))
                    raw.append((p["ref"] + " peg", (cx - d + 0.6, cy - d + 0.6, cx + d - 0.6, cy + d - 0.6)))
            continue
        rs = rects_of(fp, pcbnew.F_CrtYd)
        problems += ["%s overlaps %s" % (p["ref"], q) for r in rs for q, o in raw if hit(r, o)]
        raw.extend((p["ref"], r) for r in rs)
        occupied.extend(grow(r, margin_for(p["ref"])) for r in rs)
    if problems:
        print("\n".join(sorted(set(problems))))

    # The ESP32's antenna (the module's end, 4.5 mm, at the top edge): no
    # copper on any layer under it nor ANTENNA_SIDE to each side, and no part.
    u1 = next(p for p in design.PARTS if p["ref"] == "U1")["pcb"]
    ant = (u1[0] - 7.7 - ANTENNA_SIDE, 0.0, u1[0] + 7.7 + ANTENNA_SIDE, u1[1] - 5.25)
    keepout(board, *ant, (pcbnew.F_Cu, pcbnew.In1_Cu, pcbnew.In2_Cu, pcbnew.B_Cu))
    occupied.append(ant)

    # Words on the board: each part's name, the buttons', the board's; the
    # small parts keep clear of them.
    for p in design.PARTS:
        if p["label"]:
            occupied.append(box_of(label(board, fps[p["ref"]], *p["label"])))
    for words, x, y, size, layer in design.WORDS:
        t = text(board, words, x, y, size, pcbnew.F_SilkS if layer == "F" else pcbnew.B_SilkS, bold=size >= 0.9)
        if layer == "F":
            occupied.append(box_of(t))

    report = []
    for p in design.PARTS:
        if p["pcb"]:
            continue
        ref, padnum = p["near"].split(".")
        c = pad_of(fps[ref], padnum).GetPosition()
        place_near(fps[p["ref"]], (pcbnew.ToMM(c.x) - X0, pcbnew.ToMM(c.y) - Y0), occupied, report)
    far = [r for r in report if float(r.split()[1]) > 5.0]
    print("placed %d small parts; farther than 5 mm: %s" % (len(report), ", ".join(far) or "none"))

    outline(board)

    def at_mm(fp, padnum):
        c = pad_of(fp, padnum).GetPosition()
        return pcbnew.ToMM(c.x) - X0, pcbnew.ToMM(c.y) - Y0

    # The antenna line: the SMA jack's centre pin straight to the module's
    # antenna pad, ground vias in the jack's ground pads and beside the line.
    ant = net("/RF_ANT")
    gnd = net("/GND")
    jx, jy = at_mm(fps["J8"], "1")
    ax, ay = at_mm(fps["U2"], "1")
    track(board, ant, pt(jx, jy), pt(ax, ay), design.NET_CLASSES["RF"]["track"])
    for pad in fps["J8"].Pads():
        if pad.GetNumber() == "2" and pad.IsOnLayer(pcbnew.F_Cu):
            c = pad.GetPosition()
            for dy in (-1.2, 1.2):
                via(board, gnd, pcbnew.ToMM(c.x) - X0, pcbnew.ToMM(c.y) - Y0 + dy)
    for dx, dy in ((-1.75, -1.6), (1.6, -1.6), (2.0, 0.5)):
        via(board, gnd, ax + dx, ay + dy)
    print("antenna line: SMA (%.2f, %.2f) to the module (%.2f, %.2f), %.1f mm" % (
        jx, jy, ax, ay, math.hypot(ax - jx, ay - jy)))

    # The charger's ground pad into the plane: 3 x 3 vias of 0.3 mm.
    ex, ey = at_mm(fps["U8"], "25")
    for dx in (-0.9, 0.0, 0.9):
        for dy in (-0.9, 0.0, 0.9):
            via(board, gnd, ex + dx, ey + dy)

    # The lightning coil: no copper under it on any layer, as the AS3935
    # asks: no track or via between its pads now; the pour kept 1 mm off it
    # after routing (a pour-only area would reach Freerouting as a keepout
    # over the coil's own pads).
    every = (pcbnew.F_Cu, pcbnew.In1_Cu, pcbnew.In2_Cu, pcbnew.B_Cu)
    rs = rects_of(fps["L3"], pcbnew.F_CrtYd)
    coil = (min(r[0] for r in rs) - 1.0, min(r[1] for r in rs) - 1.0,
            max(r[2] for r in rs) + 1.0, max(r[3] for r in rs) + 1.0)
    lx = (coil[0] + coil[2]) / 2
    keepout(board, lx - 3.3, coil[1], lx + 3.3, coil[3], every)

    # The 9-axis sensors: no via under them, no track under their bodies
    # on top, nor on layers 3 and 4 around them (the plane on layer 2 stays
    # whole): no currents close by to read as a field.
    for ref in ("U4", "U5"):
        rs = rects_of(fps[ref], pcbnew.F_CrtYd)
        sx0, sy0 = min(r[0] for r in rs), min(r[1] for r in rs)
        sx1, sy1 = max(r[2] for r in rs), max(r[3] for r in rs)
        keepout(board, sx0 - 0.8, sy0 - 0.8, sx1 + 0.8, sy1 + 0.8, (pcbnew.In2_Cu, pcbnew.B_Cu),
                vias=False, pour=False)
        keepout(board, sx0, sy0, sx1, sy1, every, tracks=False, pour=False)

    # The charger's paired pins (two each for SW, SYS, BAT, ...) joined pad
    # to pad: Freerouting reaches one and may leave its twin.
    for a, b in (("2", "3"), ("8", "9"), ("13", "14"), ("15", "16"), ("17", "18"), ("19", "20")):
        pa, pb = pad_of(fps["U8"], a), pad_of(fps["U8"], b)
        track(board, pa.GetNet(), pa.GetPosition(), pb.GetPosition(), 0.25)

    # The SHT40's pads sit in its footprint's own keepout but for their
    # outer ends: a short track out of each, for the router to reach.
    for p in fps["U6"].Pads():
        c = p.GetPosition()
        side = 1 if c.x > fps["U6"].GetPosition().x else -1
        track(board, p.GetNet(), c, pcbnew.VECTOR2I(c.x + side * mm(0.7), c.y), 0.2)

    # Ways out for the pins the router left boxed in: the charger's SYS
    # pair (between BAT and ground) and TS (between ILIM and QON) each down
    # a via; the 9-axis sensors' supply pins straight to their own
    # decoupling capacitors, clear of their ground vias.
    def at(pad, dx=0.0, dy=0.0):
        c = pad.GetPosition()
        return pcbnew.VECTOR2I(c.x + mm(dx), c.y + mm(dy))

    u8 = fps["U8"]
    s15, s16 = at(pad_of(u8, "15")), at(pad_of(u8, "16"))
    sys_mid = pcbnew.VECTOR2I((s15.x + s16.x) // 2, (s15.y + s16.y) // 2)
    power = design.NET_CLASSES["Power"]
    escape(board, pad_of(u8, "15").GetNet(), [sys_mid, pcbnew.VECTOR2I(sys_mid.x + mm(1.0), sys_mid.y)],
           power["track"], power["via"])
    ts = pad_of(u8, "11")
    escape(board, ts.GetNet(), [at(ts), at(ts, 0, 1.05)], 0.2, (0.6, 0.3))
    supply = design.NET_CLASSES["Supply"]["track"]
    p8, c24 = pad_of(fps["U4"], "8"), pad_of(fps["C24"], "1")
    escape(board, p8.GetNet(), [at(p8), at(c24)], supply)
    p5, p6, c26 = pad_of(fps["U5"], "5"), pad_of(fps["U5"], "6"), pad_of(fps["C26"], "1")
    track(board, p5.GetNet(), at(p5), at(p6), 0.2)
    # down from pin 5, between C25 and C26, round to C26's supply pad
    x_gap = (pcbnew.ToMM(pad_of(fps["C25"], "2").GetPosition().x) + 0.28
             + pcbnew.ToMM(pad_of(fps["C26"], "2").GetPosition().x) - 0.28) / 2
    p5x, p5y = pcbnew.ToMM(p5.GetPosition().x), pcbnew.ToMM(p5.GetPosition().y)
    c26y = pcbnew.ToMM(c26.GetPosition().y)
    escape(board, p5.GetNet(), [at(p5), at(p5, 0, 0.55), pcbnew.VECTOR2I(mm(x_gap), mm(p5y + 1.0)),
                                pcbnew.VECTOR2I(mm(x_gap), mm(c26y)), at(c26)], supply)

    # Tracks and vias 0.35 mm off the edge (the pour keeps 0.3 by itself).
    w, h, e = design.BOARD_W, design.BOARD_H, 0.35
    for x0, y0, x1, y1 in ((0, 0, w, e), (0, h - e, w, h), (0, 0, e, h), (w - e, 0, w, h)):
        keepout(board, x0, y0, x1, y1, every, pour=False)

    # Ground pins down to the plane now, before the router comes.
    n, left = fanout(board, gnd, skip=("J8",), avoid=(coil,))
    print("ground vias beside the pins: %d; none fits for %s" % (n, ", ".join(left) or "none"))

    # Ground as a plane on layer 2: Freerouting takes every ground pin
    # straight down to it and keeps the layer for nothing else.
    plane = zone(board, gnd, GND_PLANE)
    pcbnew.SaveBoard(PCB, board)

    # Routing and the pour work on the board as saved and read back: the
    # Specctra export stops on a board only built in memory. Freerouting
    # does not route the same board the same way twice: a try that leaves
    # a connection open (KiCad's DRC says) is set aside and the board routed
    # again from the unrouted copy; the best try is kept.
    pre = os.path.join(ROOT_DIR, "build", "pre")
    for ext in (".kicad_pro", ".kicad_dru"):
        shutil.copy(os.path.join(ROOT_DIR, NAME + ext), pre + ext)
    shutil.copy(PCB, pre + ".kicad_pcb")
    tries = ROUTE_TRIES if route else 1
    best = None
    for attempt in range(1, tries + 1):
        board = pcbnew.LoadBoard(pre + ".kicad_pcb")
        if route:
            if not pcbnew.ExportSpecctraDSN(board, DSN):
                raise SystemExit("DSN export failed")
            print("routing with Freerouting, try %d of %d..." % (attempt, tries), flush=True)
            if os.path.exists(SES):
                os.remove(SES)
            # -mt 0: no optimising pass after the routing; Freerouting 1.9's
            # optimiser can leave two nets' tracks crossing.
            subprocess.run(FREEROUTING + ["-de", DSN, "-do", SES, "-mp", "60", "-mt", "0", "-dct", "0"],
                           check=True, timeout=3600)
            if not os.path.exists(SES):
                raise SystemExit("Freerouting wrote no session")
            if not pcbnew.ImportSpecctraSES(board, SES):
                raise SystemExit("SES import failed")
            print("hanging tracks and vias cut back:", prune(board, skip_net=board.FindNet("/GND")))
        pour(board, coil)
        pcbnew.SaveBoard(PCB, board)
        if not route:
            break
        problems, opens = drc()
        print("try %d: %d DRC problems, %d open:" % (attempt, problems, len(opens)))
        for o in opens:
            print("   ", o)
        if best is None or (problems, len(opens)) < best[0]:
            best = ((problems, len(opens)), attempt)
            shutil.copy(PCB, os.path.join(ROOT_DIR, "build", "best.kicad_pcb"))
        if problems == 0 and not opens:
            break
    if route and best[1] != attempt:
        shutil.copy(os.path.join(ROOT_DIR, "build", "best.kicad_pcb"), PCB)
        print("kept try", best[1])
    print("wrote", PCB)


def drc():
    """KiCad's DRC on the saved board: how many errors (warnings, such as
    a thin neck of ground pour, do not count), and what is left
    unconnected (one line each)."""
    rpt = os.path.join(ROOT_DIR, "build", "drc-try.rpt")
    subprocess.run([KICAD_CLI, "pcb", "drc", "-o", rpt, PCB], check=True, stdout=subprocess.DEVNULL,
                   stderr=subprocess.DEVNULL)
    text = open(rpt, encoding="utf-8").read()
    violations = text.split("** Found")[1] if "** Found" in text else ""
    violations = violations.split("unconnected pads")[0]
    problems = len(re.findall(r"; error\n", violations))
    opens = []
    for block in text.split("[unconnected_items]")[1:]:
        items = re.findall(r"@\((.*?)\): (.*)", block)[:2]
        opens.append(" / ".join(i[1].strip() for i in items))
    return problems, opens


def pour(board, coil):
    """Ground poured on the outer layers and layer 3, last, around the
    tracks; none under the lightning coil; stitched to the plane."""
    keepout(board, *coil, (pcbnew.F_Cu, pcbnew.In1_Cu, pcbnew.In2_Cu, pcbnew.B_Cu), tracks=False, vias=False)
    gnd = board.FindNet("/GND")
    for layer in (pcbnew.F_Cu, pcbnew.In2_Cu, pcbnew.B_Cu):
        zone(board, gnd, layer)
    # First every scrap of pour, so the vias find room on every layer; the
    # scraps still alone after them go.
    pours = [z for z in board.Zones() if not z.GetIsRuleArea()]
    for z in pours:
        z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_NEVER)
    board.BuildConnectivity()          # without it the fill ignores pads and holes
    pcbnew.ZONE_FILLER(board).Fill(board.Zones())
    print("stitching vias:", stitch(board, gnd))
    for z in pours:
        z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
    board.BuildConnectivity()
    pcbnew.ZONE_FILLER(board).Fill(board.Zones())
    # A ground via the pours left on one layer (where the pour was kept off,
    # under the coil) goes, with what hangs off it.
    n = prune(board, only_net=gnd)
    if n:
        print("ground vias and stubs left alone by the pour, cut:", n)
        board.BuildConnectivity()
        pcbnew.ZONE_FILLER(board).Fill(board.Zones())


if __name__ == "__main__":
    main()
