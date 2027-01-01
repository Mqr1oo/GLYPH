"""Writes ../glyph-board.kicad_sch from design.py.

Every pin gets a short wire and a net label at its end (or a no-connect
flag), so the drawing is plain to read and nothing is joined by accident.
Symbols are copied from KiCad's libraries (and glyph.kicad_sym) into the
file. Parts are laid out by group, left to right in rows.

    python make_schematic.py
"""
import os
import uuid

import design
from kicadlib import Sym, dump, pins, symbol

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", design.PROJECT + ".kicad_sch")
G = 2.54
LABEL_ROOM = 20.0          # wire + label text beyond a pin end

# One stable id per thing, so regenerating keeps the same ids (the board
# links its footprints to the schematic by them).
NS = uuid.UUID("3b9c2e7a-58d4-4f0e-9d1b-7a6c5e4f3a21")


def uid(*parts):
    return str(uuid.uuid5(NS, "/".join(str(p) for p in parts)))


ROOT = uid("root")


def snap(v):
    return round(round(v / 1.27) * 1.27, 4)


def num(v):
    return round(v, 4)


def at(x, y, a=0):
    return [Sym("at"), num(x), num(y), a]


def effects(hide=False, justify=None, size=1.27, bold=False):
    font = [Sym("font"), [Sym("size"), size, size]]
    if bold:
        font += [[Sym("thickness"), round(size / 5, 3)], [Sym("bold"), Sym("yes")]]
    e = [Sym("effects"), font]
    if justify:
        e.append([Sym("justify")] + [Sym(j) for j in justify.split()])
    if hide:
        e.append([Sym("hide"), Sym("yes")])
    return e


def prop(name, value, x, y, hide=False, justify=None):
    return [Sym("property"), name, value, at(x, y), effects(hide, justify)]


def extent(plist):
    """Room a symbol takes with its labels: (left, right, up, down) from its origin."""
    if not plist:
        return 10, 10, 10, 10
    xs = [p[3] for p in plist]
    ys = [-p[4] for p in plist]
    left = -min(xs) + (LABEL_ROOM if any(int(p[5]) % 360 == 0 for p in plist) else 5)
    right = max(xs) + (LABEL_ROOM if any(int(p[5]) % 360 == 180 for p in plist) else 5)
    up = -min(ys) + (LABEL_ROOM if any(int(p[5]) % 360 == 270 for p in plist) else 8)
    down = max(ys) + (LABEL_ROOM if any(int(p[5]) % 360 == 90 for p in plist) else 8)
    return left, right, up, down


def layout(lib_syms, width):
    """Origin of every part, packed in rows group by group; and the titles."""
    starts = {i: t for t, i in design.GROUPS}
    places, titles = {}, []
    x0, y = 25.0, 30.0
    x, row_h = x0, 0.0
    for i, p in enumerate(design.PARTS):
        l, r, u, d = extent(pins(lib_syms[p["sym"]]))
        if i in starts:
            if x > x0:
                y += row_h + 12
            x, row_h = x0, 0.0
            titles.append((starts[i], x0, y))
            y += 10
        if x + l + r > width - 20 and x > x0:
            y += row_h + 6
            x, row_h = x0, 0.0
        places[p["ref"]] = (snap(x + l), snap(y + u))
        x += l + r + 4
        row_h = max(row_h, u + d)
    return places, titles, y + row_h + 20


def main():
    items = []
    lib_syms = {}
    labels_at = {}

    for p in design.PARTS:
        if p["sym"] not in lib_syms:
            lib_syms[p["sym"]] = symbol(*p["sym"].split(":"))

    for paper, (w, h) in (("A2", (594, 420)), ("A1", (841, 594)), ("A0", (1189, 841))):
        places, titles, used = layout(lib_syms, w)
        if used < h - 25:
            break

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
        if key in labels_at:            # stacked pins (the module's grounds)
            if labels_at[key] != net:
                raise SystemExit("stacked pins at %s on %s and %s" % (key, labels_at[key], net))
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

    for t, x, y in titles:
        items.append([Sym("text"), t, [Sym("exclude_from_sim"), Sym("no")], at(x, y),
                      effects(justify="left bottom", size=3.5, bold=True), [Sym("uuid"), uid("title", t)]])

    for p in design.PARTS:
        sym = lib_syms[p["sym"]]
        x, y = places[p["ref"]]
        sid = uid("sym", p["ref"])
        plist = pins(sym)
        ys = [-pp[4] for pp in plist] or [0]
        top, bottom = min(ys), max(ys)
        node = [Sym("symbol"), [Sym("lib_id"), p["sym"]], at(x, y), [Sym("unit"), 1],
                [Sym("exclude_from_sim"), Sym("no")], [Sym("in_bom"), Sym("yes" if p["mpn"] else "no")],
                [Sym("on_board"), Sym("yes")], [Sym("dnp"), Sym("no")],
                [Sym("uuid"), sid],
                prop("Reference", p["ref"], x + 2.54, y + top - 5.08, justify="left"),
                prop("Value", p["value"], x + 2.54, y + bottom + 5.08, justify="left"),
                prop("Footprint", p["fp"], x, y, hide=True),
                prop("Datasheet", "~", x, y, hide=True),
                prop("Description", "", x, y, hide=True),
                prop("MPN", p["mpn"], x, y, hide=True)]
        for pp in plist:
            node.append([Sym("pin"), pp[0], [Sym("uuid"), uid("pin", p["ref"], pp[0])]])
        node.append([Sym("instances"), [Sym("project"), design.PROJECT,
                                         [Sym("path"), "/" + ROOT, [Sym("reference"), p["ref"]], [Sym("unit"), 1]]]])
        items.append(node)
        known = {pp[0] for pp in plist}
        for extra in set(p["pins"]) - known:
            raise SystemExit("%s has no pin %s" % (p["ref"], extra))
        for (pn, pname, ptype, px, py, pa, plen, unit) in plist:
            net = p["pins"].get(pn)
            if net is None:
                if ptype == "no_connect":
                    continue
                raise SystemExit("%s pin %s (%s) has no net in design.py" % (p["ref"], pn, pname))
            if ptype == "no_connect" and net == "NC":
                continue
            attach(net, x + px, y - py, pa)

    # Power flags: the nets fed from outside the sheet, in a row at the end.
    flag = "power:PWR_FLAG"
    lib_syms[flag] = symbol("power", "PWR_FLAG")
    for k, net in enumerate(design.POWER_FLAGS):
        x, y = snap(40 + k * 25), snap(used - 10)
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
                      [Sym("instances"), [Sym("project"), design.PROJECT,
                                          [Sym("path"), "/" + ROOT, [Sym("reference"), "#FLG0%d" % (k + 1)],
                                           [Sym("unit"), 1]]]]])
        wire(x, y, x, y + G * 2)
        label(net, x, y + G * 2, 0, 1)

    title = [Sym("title_block"), [Sym("title"), design.TITLE], [Sym("date"), "2026-10-07"],
             [Sym("rev"), "2"], [Sym("company"), "GLYPH"],
             [Sym("comment"), 1, "ESP32-S3-MINI-1, SX1262 (Ra-01SH, SMA), SAM-M8Q, LSM6DSOX, LIS3MDL, SHT40, LPS22DF, AS3935, MiCS-5524"],
             [Sym("comment"), 2, "USB-C PD (CH221K, 9 V) into a BQ25895 2 A charger, 18650, microSD, 2.13 in e-paper FPC, PCF8574 buttons"],
             [Sym("comment"), 3, "ESP32 pins as the LilyGO T3-S3 E-Paper: the GLYPH firmware runs unchanged"]]
    doc = [Sym("kicad_sch"), [Sym("version"), 20250114], [Sym("generator"), "eeschema"],
           [Sym("generator_version"), "9.0"], [Sym("uuid"), ROOT], [Sym("paper"), paper], title,
           [Sym("lib_symbols")] + list(lib_syms.values())] + items + [
           [Sym("sheet_instances"), [Sym("path"), "/", [Sym("page"), "1"]]],
           [Sym("embedded_fonts"), Sym("no")]]
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write(dump(doc) + "\n")
    print("wrote", os.path.normpath(OUT), len(design.PARTS), "parts on", paper)


if __name__ == "__main__":
    main()
