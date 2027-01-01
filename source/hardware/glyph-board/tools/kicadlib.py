"""Small helpers to read KiCad 9 symbol libraries: an S-expression parser,
symbol lookup with `extends` resolved, and the pins of a symbol.

Used by make_symbols.py and make_schematic.py; plain Python, no KiCad needed.
"""
import os
import re

KICAD = r"C:\Program Files\KiCad\9.0\share\kicad"
SYMBOLS = os.path.join(KICAD, "symbols")
FOOTPRINTS = os.path.join(KICAD, "footprints")


class Sym(str):
    """An unquoted atom, to tell (pin passive ...) from "passive"."""


def parse(text):
    """S-expression to nested lists. Strings stay str, atoms become Sym."""
    tokens = re.findall(r'\(|\)|"(?:\\.|[^"\\])*"|[^\s()"]+', text)
    stack = [[]]
    for t in tokens:
        if t == "(":
            stack.append([])
        elif t == ")":
            done = stack.pop()
            stack[-1].append(done)
        elif t.startswith('"'):
            stack[-1].append(t[1:-1].replace('\\"', '"').replace("\\\\", "\\"))
        else:
            stack[-1].append(Sym(t))
    return stack[0][0]


def dump(node, indent=0):
    """Nested lists back to S-expression text, KiCad style."""
    if not isinstance(node, list):
        if isinstance(node, Sym):
            return str(node)
        if isinstance(node, (int, float)):
            return fmt_num(node)
        return '"' + str(node).replace("\\", "\\\\").replace('"', '\\"') + '"'
    simple = all(not isinstance(x, list) for x in node)
    if simple:
        return "(" + " ".join(dump(x) for x in node) + ")"
    pad = "\t" * (indent + 1)
    parts = []
    head = []
    for x in node:
        if isinstance(x, list):
            break
        head.append(dump(x))
    rest = node[len(head):]
    out = "(" + " ".join(head)
    for x in rest:
        out += "\n" + pad + dump(x, indent + 1)
    out += "\n" + "\t" * indent + ")"
    return out


def fmt_num(v):
    if isinstance(v, int):
        return str(v)
    s = ("%.4f" % v).rstrip("0").rstrip(".")
    return "0" if s in ("-0", "") else s


_lib_cache = {}


# The board's own symbols (make_symbols.py), next to the project.
LOCAL = {"GLYPH": os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "glyph.kicad_sym")}


def load_lib(lib):
    if lib not in _lib_cache:
        path = LOCAL.get(lib) or os.path.join(SYMBOLS, lib + ".kicad_sym")
        with open(path, encoding="utf-8") as f:
            _lib_cache[lib] = parse(f.read())
    return _lib_cache[lib]


def find(node, key):
    for x in node:
        if isinstance(x, list) and x and x[0] == key:
            return x
    return None


def find_all(node, key):
    return [x for x in node if isinstance(x, list) and x and x[0] == key]


def raw_symbol(lib, name):
    root = load_lib(lib)
    for s in find_all(root, "symbol"):
        if s[1] == name:
            return s
    raise KeyError(lib + ":" + name)


def symbol(lib, name):
    """The symbol as it must be embedded in a schematic's lib_symbols:
    named "lib:name", with an `extends` parent's graphics and pins copied in
    (sub-symbols renamed to this name)."""
    import copy
    s = copy.deepcopy(raw_symbol(lib, name))
    ext = find(s, "extends")
    if ext is not None:
        parent = copy.deepcopy(raw_symbol(lib, ext[1]))
        s.remove(ext)
        pname = parent[1]
        # this symbol's properties win; the parent's units come along
        own_props = {p[1] for p in find_all(s, "property")}
        for x in parent[2:]:
            if isinstance(x, list) and x[0] == "property" and x[1] in own_props:
                continue
            if isinstance(x, list) and x[0] == "symbol":
                x[1] = x[1].replace(pname, name, 1)
                s.append(x)
            elif isinstance(x, list) and x[0] in ("property",):
                s.append(x)
            elif isinstance(x, list) and x[0] in ("pin_names", "pin_numbers", "exclude_from_sim",
                                                    "in_bom", "on_board", "power", "embedded_fonts"):
                if find(s, x[0]) is None:
                    s.insert(2, x)
    s[1] = lib + ":" + name
    return s


def pins(sym):
    """[(number, name, type, x, y, angle, length, unit)] over every unit."""
    out = []
    for sub in find_all(sym, "symbol"):
        m = re.search(r"_(\d+)_(\d+)$", sub[1])
        unit = int(m.group(1)) if m else 0
        for p in find_all(sub, "pin"):
            at = find(p, "at")
            num = find(p, "number")[1]
            nm = find(p, "name")[1]
            ln = find(p, "length")
            out.append((num, nm, str(p[1]), float(at[1]), float(at[2]),
                        float(at[3]) if len(at) > 3 else 0.0, float(ln[1]) if ln else 2.54, unit))
    return out


if __name__ == "__main__":
    import sys
    lib, name = sys.argv[1].split(":")
    for p in sorted(pins(symbol(lib, name)), key=lambda p: (p[7], p[0])):
        print(p)
    fp = find(symbol(lib, name), "property")
    for pr in find_all(symbol(lib, name), "property"):
        if pr[1] in ("Footprint", "Value"):
            print(pr[1], "=", pr[2])
