"""Writes ../glyph-carrier.kicad_sch from design.py.

Every pin gets a short wire and a net label at its end (or a no-connect
flag), so the drawing is plain to read and nothing is joined by accident.
Symbols are copied from KiCad's own libraries into the file.

    python make_schematic.py
"""
import os
import uuid

import design
from kicadlib import Sym, dump, find, find_all, pins, symbol

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "glyph-carrier.kicad_sch")
PROJECT = "glyph-carrier"
G = 2.54

# One stable id per thing, so regenerating keeps the same ids (the board
# links its footprints to the schematic by them).
NS = uuid.UUID("6f1d5a52-3c1e-4a8e-9a43-0c5b2f6c9a11")


def uid(*parts):
    return str(uuid.uuid5(NS, "/".join(str(p) for p in parts)))


ROOT = uid("root")


def snap(v):
    return round(round(v / 1.27) * 1.27, 4)


def num(v):
    return round(v, 4)


def at(x, y, a=0):
    return [Sym("at"), num(x), num(y), a]


def effects(hide=False, justify=None, size=1.27):
    e = [Sym("effects"), [Sym("font"), [Sym("size"), size, size]]]
    if justify:
        e.append([Sym("justify")] + [Sym(j) for j in justify.split()])
    if hide:
        e.append([Sym("hide"), Sym("yes")])
    return e


def prop(name, value, x, y, hide=False, justify=None):
    return [Sym("property"), name, value, at(x, y), effects(hide, justify)]


# A grid of places: parts in design order, six to a row on A3.
COLS = [40.64, 101.6, 162.56, 223.52, 284.48, 345.44]
ROWS = [50.8, 101.6, 152.4, 203.2, 254.0]


def place(i):
    return COLS[i % len(COLS)], ROWS[i // len(COLS)]


def main():
    items = []
    lib_syms = {}
    labels_at = {}

    def wire(x1, y1, x2, y2):
        items.append([Sym("wire"), [Sym("pts"), [Sym("xy"), num(x1), num(y1)], [Sym("xy"), num(x2), num(y2)]],
                      [Sym("stroke"), [Sym("width"), 0], [Sym("type"), Sym("default")]],
                      [Sym("uuid"), uid("wire", x1, y1, x2, y2)]])

    def label(net, x, y, dx, dy):
        # text runs away from the wire
        if dx > 0:
            a, j = 0, "left bottom"
        elif dx < 0:
            a, j = 180, "right bottom"
        elif dy < 0:
            a, j = 90, "left bottom"
        else:
            a, j = 270, "right bottom"
        items.append([Sym("label"), net, at(x, y, a), effects(justify=j), [Sym("uuid"), uid("label", net, x, y)]])

    def no_connect(x, y):
        items.append([Sym("no_connect"), at(x, y)[:3], [Sym("uuid"), uid("nc", x, y)]])

    def attach(net, px, py, angle):
        """A wire out of a pin end, away from the body, and its label or flag."""
        key = (round(px, 3), round(py, 3))
        if key in labels_at:            # stacked pins (the GNSS's grounds)
            return
        labels_at[key] = net
        if net == "NC":
            no_connect(px, py)
            return
        # symbol angles are y-up; the sheet is y-down
        dx = {0: -1, 90: 0, 180: 1, 270: 0}[int(angle) % 360]
        dy = {0: 0, 90: 1, 180: 0, 270: -1}[int(angle) % 360]
        ex, ey = px + dx * G * 2, py + dy * G * 2
        wire(px, py, ex, ey)
        label(net, ex, ey, dx, dy)

    for i, p in enumerate(design.PARTS):
        lib, name = p["sym"].split(":")
        if p["sym"] not in lib_syms:
            lib_syms[p["sym"]] = symbol(lib, name)
        sym = lib_syms[p["sym"]]
        x, y = place(i)
        x, y = snap(x), snap(y)
        sid = uid("sym", p["ref"])
        plist = pins(sym)
        ys = [-pp[4] for pp in plist] or [0]
        top, bottom = min(ys), max(ys)
        node = [Sym("symbol"), [Sym("lib_id"), p["sym"]], at(x, y), [Sym("unit"), 1],
                [Sym("exclude_from_sim"), Sym("no")], [Sym("in_bom"), Sym("yes" if p["mpn"] else "no")],
                [Sym("on_board"), Sym("yes")], [Sym("dnp"), Sym("no")],
                [Sym("uuid"), sid],
                prop("Reference", p["ref"], x + 3.81, y + top - 6.35, justify="left"),
                prop("Value", p["value"], x + 3.81, y + bottom + 6.35, justify="left"),
                prop("Footprint", p["fp"], x, y, hide=True),
                prop("Datasheet", "~", x, y, hide=True),
                prop("Description", "", x, y, hide=True),
                prop("MPN", p["mpn"], x, y, hide=True)]
        for pp in plist:
            node.append([Sym("pin"), pp[0], [Sym("uuid"), uid("pin", p["ref"], pp[0])]])
        node.append([Sym("instances"), [Sym("project"), PROJECT,
                                         [Sym("path"), "/" + ROOT, [Sym("reference"), p["ref"]], [Sym("unit"), 1]]]])
        items.append(node)
        for (pn, pname, ptype, px, py, pa, plen, unit) in plist:
            net = p["pins"].get(pn)
            if net is None:
                if ptype == "no_connect":
                    continue
                raise SystemExit("%s pin %s (%s) has no net in design.py" % (p["ref"], pn, pname))
            if ptype == "no_connect" and net == "NC":
                continue
            attach(net, x + px, y - py, pa)

    # Power flags: the nets fed from outside the sheet.
    flag = "power:PWR_FLAG"
    lib_syms[flag] = symbol("power", "PWR_FLAG")
    for k, (net, (fx, fy)) in enumerate(design.POWER_FLAGS):
        x, y = snap(COLS[k] + 20), snap(ROWS[-1] + 20)
        fid = uid("flag", net)
        items.append([Sym("symbol"), [Sym("lib_id"), flag], at(x, y), [Sym("unit"), 1],
                      [Sym("exclude_from_sim"), Sym("no")], [Sym("in_bom"), Sym("yes")],
                      [Sym("on_board"), Sym("yes")], [Sym("dnp"), Sym("no")], [Sym("uuid"), fid],
                      prop("Reference", "#FLG0%d" % (k + 1), x, y - 3.81, hide=True),
                      prop("Value", "PWR_FLAG", x, y - 3.81),
                      prop("Footprint", "", x, y, hide=True),
                      prop("Datasheet", "~", x, y, hide=True),
                      prop("Description", "", x, y, hide=True),
                      [Sym("pin"), "1", [Sym("uuid"), uid("flagpin", net)]],
                      [Sym("instances"), [Sym("project"), PROJECT,
                                          [Sym("path"), "/" + ROOT, [Sym("reference"), "#FLG0%d" % (k + 1)],
                                           [Sym("unit"), 1]]]]])
        wire(x, y, x, y + G * 2)
        label(net, x, y + G * 2, 0, 1)

    title = [Sym("title_block"), [Sym("title"), "GLYPH carrier"], [Sym("date"), "2026-10-07"],
             [Sym("rev"), "1"], [Sym("company"), "GLYPH"],
             [Sym("comment"), 1, "Under the LilyGO T3-S3 E-Paper: GNSS, IMU, compass, climate, buttons, 18650"],
             [Sym("comment"), 2, "I2C: SAM-M8Q 0x42, LSM6DSOX 0x6A, LIS3MDL 0x1C, SHT40 0x44, PCF8574T 0x20"]]
    doc = [Sym("kicad_sch"), [Sym("version"), 20250114], [Sym("generator"), "eeschema"],
           [Sym("generator_version"), "9.0"], [Sym("uuid"), ROOT], [Sym("paper"), "A3"], title,
           [Sym("lib_symbols")] + list(lib_syms.values())] + items + [
           [Sym("sheet_instances"), [Sym("path"), "/", [Sym("page"), "1"]]],
           [Sym("embedded_fonts"), Sym("no")]]
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write(dump(doc) + "\n")
    print("wrote", os.path.normpath(OUT), len(design.PARTS), "parts")


if __name__ == "__main__":
    main()
