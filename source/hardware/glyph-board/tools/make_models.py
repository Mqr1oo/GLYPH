"""Writes ../3d/*.wrl: 3D models for the parts whose KiCad models are not
installed (or do not exist), so the renders show every chip, connector and
the cell. Simple shapes in each part's real size and colours, built in the
footprint's own frame (x right, y down, millimetres) and written in KiCad's
VRML units (2.54 mm, y up).

    python make_models.py
"""
import math
import os

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "3d")
U = 2.54                                   # one VRML unit in mm

# colour: (diffuse rgb, specular rgb, shininess)
COLOURS = {
    "pcb_black": ((0.07, 0.07, 0.08), (0.2, 0.2, 0.2), 0.3),
    "pcb_blue": ((0.08, 0.18, 0.42), (0.2, 0.2, 0.3), 0.3),
    "shield": ((0.56, 0.57, 0.60), (0.9, 0.9, 0.95), 0.7),
    "gold": ((0.83, 0.65, 0.25), (0.9, 0.8, 0.5), 0.7),
    "copper": ((0.78, 0.42, 0.18), (0.9, 0.6, 0.4), 0.6),
    "black": ((0.06, 0.06, 0.06), (0.25, 0.25, 0.25), 0.4),
    "dark": ((0.16, 0.16, 0.17), (0.2, 0.2, 0.2), 0.3),
    "brown": ((0.30, 0.18, 0.10), (0.2, 0.15, 0.1), 0.3),
    "ivory": ((0.90, 0.87, 0.78), (0.3, 0.3, 0.3), 0.2),
    "ceramic": ((0.83, 0.76, 0.60), (0.3, 0.3, 0.3), 0.2),
    "white": ((0.93, 0.93, 0.92), (0.3, 0.3, 0.3), 0.2),
    "grey": ((0.62, 0.63, 0.64), (0.4, 0.4, 0.4), 0.4),
    "cell": ((0.10, 0.36, 0.66), (0.5, 0.5, 0.6), 0.5),
    "red": ((0.75, 0.10, 0.10), (0.4, 0.3, 0.3), 0.4),
}


class Model:
    def __init__(self):
        self.parts = {}                    # colour -> (points, faces)

    def _add(self, colour, pts, faces):
        # Every shape is convex: turn each triangle so its normal points
        # away from the shape's middle, as seen in VRML's frame (y up), for
        # the renderer's lighting.
        q = [(x, -y, z) for x, y, z in pts]
        mid = [sum(c) / len(q) for c in zip(*q)]
        out = []
        for a, b, c in faces:
            u = [q[b][i] - q[a][i] for i in range(3)]
            v = [q[c][i] - q[a][i] for i in range(3)]
            n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
            fc = [(q[a][i] + q[b][i] + q[c][i]) / 3 - mid[i] for i in range(3)]
            out.append((a, b, c) if sum(n[i] * fc[i] for i in range(3)) >= 0 else (a, c, b))
        p, f = self.parts.setdefault(colour, ([], []))
        base = len(p)
        p.extend(pts)
        f.extend([tuple(base + i for i in face) for face in out])

    def box(self, x0, y0, x1, y1, z0, z1, colour):
        pts = [(x, y, z) for z in (z0, z1) for y in (y0, y1) for x in (x0, x1)]
        # corners: 0 (x0,y0,z0) 1 (x1,y0,z0) 2 (x0,y1,z0) 3 (x1,y1,z0), +4 at z1
        quads = [(0, 2, 3, 1), (4, 5, 7, 6), (0, 1, 5, 4), (2, 6, 7, 3), (0, 4, 6, 2), (1, 3, 7, 5)]
        self._add(colour, pts, [t for q in quads for t in ((q[0], q[1], q[2]), (q[0], q[2], q[3]))])

    def cyl(self, c, r, a0, a1, axis, colour, n=28):
        """A cylinder of radius r along axis ('x', 'y' or 'z') from a0 to a1,
        its axis through c (the other two coordinates)."""
        def at(a, u, v):
            if axis == "x":
                return (a, c[0] + u, c[1] + v)
            if axis == "y":
                return (c[0] + u, a, c[1] + v)
            return (c[0] + u, c[1] + v, a)
        ring = [(r * math.cos(2 * math.pi * k / n), r * math.sin(2 * math.pi * k / n)) for k in range(n)]
        pts = [at(a0, u, v) for u, v in ring] + [at(a1, u, v) for u, v in ring] + [at(a0, 0, 0), at(a1, 0, 0)]
        faces = []
        for k in range(n):
            j = (k + 1) % n
            faces += [(k, j, n + j), (k, n + j, n + k), (2 * n, j, k), (2 * n + 1, n + k, n + j)]
        self._add(colour, pts, faces)

    def strip(self, x0, y0, x1, y1, w, z0, z1, colour):
        """A straight bar from (x0, y0) to (x1, y1), w wide (axis-aligned)."""
        h = w / 2
        self.box(min(x0, x1) - h, min(y0, y1) - h, max(x0, x1) + h, max(y0, y1) + h, z0, z1, colour)

    def write(self, name):
        os.makedirs(OUT, exist_ok=True)
        out = ["#VRML V2.0 utf8", "# GLYPH board, tools/make_models.py"]
        for colour, (pts, faces) in self.parts.items():
            d, s, sh = COLOURS[colour]
            out.append("Shape {")
            out.append(" appearance Appearance { material Material { diffuseColor %.3f %.3f %.3f "
                       "specularColor %.3f %.3f %.3f ambientIntensity 0.3 shininess %.2f } }" % (d + s + (sh,)))
            out.append(" geometry IndexedFaceSet { creaseAngle 0.6")
            out.append("  coord Coordinate { point [")
            out.append(",\n".join("%.4f %.4f %.4f" % (x / U, -y / U, z / U) for x, y, z in pts))
            out.append("  ] }")
            out.append("  coordIndex [")
            out.append(",\n".join("%d,%d,%d,-1" % f for f in faces))
            out.append("  ] } }")
        with open(os.path.join(OUT, name + ".wrl"), "w", encoding="utf-8", newline="\n") as f:
            f.write("\n".join(out) + "\n")


def esp32_s3_mini():
    """ESP32-S3-MINI-1: 15.4 x 20.5 mm, a black board with the antenna's
    meander at the top end and a metal can over the rest, 2.4 mm high."""
    m = Model()
    m.box(-7.7, -9.75, 7.7, 10.25, 0, 0.8, "pcb_black")
    m.box(-7.3, -4.9, 7.3, 9.85, 0.8, 2.4, "shield")
    meander = [(-7.1, -9.15, -4.1, -9.15), (-7.1, -6.0, -7.1, -9.15), (-5.6, -6.0, -5.6, -9.15),
               (-4.1, -9.15, -4.1, -6.95), (-4.1, -6.95, -1.3, -6.95), (-1.3, -9.15, 1.5, -9.15),
               (-1.3, -6.95, -1.3, -9.15), (1.5, -9.15, 1.5, -6.95), (1.5, -6.95, 4.3, -6.95),
               (4.3, -9.15, 7.1, -9.15), (4.3, -6.95, 4.3, -9.15), (7.1, -9.15, 7.1, -6.0)]
    for x0, y0, x1, y1 in meander:
        m.strip(x0, y0, x1, y1, 0.45, 0.8, 0.84, "gold")
    m.cyl((-5.6, 8.4), 0.45, 2.4, 2.42, "z", "dark")          # the can's pin-1 dot
    return m


def ra01sh():
    """Ai-Thinker Ra-01SH: 16 x 17 x 3.2 mm, blue board, metal can, the
    castellated pads on the long sides and an IPEX by the antenna pad."""
    m = Model()
    m.box(-8.0, -8.5, 8.0, 8.5, 0, 0.8, "pcb_blue")
    m.box(-6.8, -6.3, 7.2, 7.8, 0.8, 3.2, "shield")
    for k in range(8):
        y = -7 + 2 * k
        for x in (-8.0, 8.0):
            m.box(x - 0.45, y - 0.5, x + 0.45, y + 0.5, 0, 0.82, "gold")
    m.box(-7.6, -8.3, -5.0, -6.6, 0.8, 1.0, "gold")              # IPEX base
    m.cyl((-6.3, -7.45), 0.9, 1.0, 2.05, "z", "gold")
    m.cyl((-6.3, -7.45), 0.35, 2.05, 2.1, "z", "dark")
    return m


def sam_m8q():
    """u-blox SAM-M8Q: 15.5 x 15.5 x 6.3 mm, a shielded board under a
    15 x 15 mm ceramic patch antenna with its silver plate and feed."""
    m = Model()
    m.box(-7.75, -7.75, 7.75, 7.75, 0, 0.9, "pcb_black")
    m.box(-7.6, -7.6, 7.6, 7.6, 0.9, 2.2, "shield")
    m.box(-7.5, -7.5, 7.5, 7.5, 2.2, 6.2, "ceramic")
    m.box(-5.8, -5.8, 5.8, 5.8, 6.2, 6.28, "shield")
    m.cyl((0.0, 1.9), 0.55, 6.28, 6.36, "z", "shield")
    return m


def usb_c():
    """HRO TYPE-C-31-M-12: a 8.94 x 7.3 mm, 3.16 mm high stadium shell, its
    mouth at +y (the board edge), the tongue inside."""
    m = Model()
    h, r = 3.16, 1.58
    m.box(-4.47 + r, -3.65, 4.47 - r, 3.65, 0, h, "shield")
    for x in (-4.47 + r, 4.47 - r):
        m.cyl((x, r), r, -3.65, 3.65, "y", "shield")
    m.box(-3.6, 3.62, 3.6, 3.7, 0.55, h - 0.55, "black")          # the opening
    m.box(-3.1, 1.0, 3.1, 3.71, 1.28, 1.88, "dark")               # the tongue
    for x in (-4.32, 4.32):                                        # legs
        m.box(x - 0.4, -3.6, x + 0.4, -2.6, 0, 0.4, "shield")
    return m


def jst_sh4():
    """JST SH SM04B-SRSS-TB: natural housing 6 x 4.25 x 2.9 mm, opening at
    +y, metal tabs at the sides, the four leads at the back."""
    m = Model()
    m.box(-3.0, -1.675, 3.0, 2.575, 0, 2.9, "ivory")
    m.box(-2.3, 1.2, 2.3, 2.6, 0.5, 2.3, "dark")                  # the opening
    for x in (-3.3, 3.3):
        m.box(x - 0.3, 1.0, x + 0.3, 2.6, 0, 2.2, "shield")
    for k in range(4):
        x = -1.5 + k
        m.box(x - 0.2, -2.6, x + 0.2, -1.675, 0, 0.3, "gold")
    return m


def fpc24():
    """Jushuo AFC07-S24FCA: 24-pin 0.5 mm back-flip FPC, black body with a
    brown flip over the contacts and the slot facing +y."""
    m = Model()
    m.box(-8.25, -0.75, 8.25, 3.25, 0, 1.5, "black")
    m.box(-6.5, 1.4, 6.5, 3.26, 0.5, 1.0, "dark")                 # the slot
    m.box(-7.9, -1.6, 7.9, 0.6, 1.2, 2.0, "brown")                # the flip
    for x in (-7.4, 7.4):
        m.box(x - 0.9, -0.6, x + 0.9, 2.1, 0, 1.6, "shield")
    for k in range(24):
        x = -5.75 + 0.5 * k
        m.box(x - 0.1, -2.2, x + 0.1, -0.75, 0, 0.2, "gold")
    return m


def sht4x():
    """Sensirion SHT40: 1.5 x 1.5 x 0.5 mm DFN, the sensing opening on top."""
    m = Model()
    m.box(-0.75, -0.75, 0.75, 0.75, 0, 0.5, "grey")
    m.box(-0.3, -0.3, 0.3, 0.3, 0.5, 0.52, "black")
    return m


def mics5524():
    """SGX MiCS-5524: 5 x 7 x 1.55 mm, a ceramic base under a metal cap with
    the gas opening."""
    m = Model()
    m.box(-2.5, -3.5, 2.5, 3.5, 0, 0.55, "white")
    m.box(-2.2, -3.1, 2.2, 3.1, 0.55, 1.55, "shield")
    m.cyl((0.0, 0.0), 1.1, 1.55, 1.58, "z", "black")
    return m


def mlpq16():
    """AS3935: 4 x 4 x 0.9 mm MLPQ, pin 1 marked."""
    m = Model()
    m.box(-2.0, -2.0, 2.0, 2.0, 0, 0.9, "black")
    m.cyl((-1.35, -1.35), 0.25, 0.9, 0.92, "z", "grey")
    return m


def ma5532():
    """Coilcraft MA5532-AE: a copper winding on a black plastic bobbin,
    11.7 x 3.5 x 2.6 mm, the gold terminals under its ends."""
    m = Model()
    m.box(-5.85, -1.75, 5.85, 1.75, 0, 0.5, "black")
    for x in (-5.85, 4.75):
        m.box(x, -1.75, x + 1.1, 1.75, 0.5, 2.6, "black")         # the flanges
    m.cyl((0.0, 1.55), 1.05, -4.75, 4.75, "x", "copper")
    for x in (-4.0, 4.0):
        m.box(x - 0.6, -1.5, x + 0.6, 1.5, 0, 0.12, "gold")
    return m


def cell18650():
    """An 18650 in its holder (pad 1, the + contact, at the origin): 18.4 x
    65 mm, its + end towards pad 1."""
    m = Model()
    x0, x1, r, z = 3.95, 68.95, 9.2, 10.4
    m.cyl((0.0, z), r, x0 + 0.6, x1 - 0.6, "x", "cell")
    m.cyl((0.0, z), r - 0.4, x0, x0 + 0.6, "x", "shield")
    m.cyl((0.0, z), r - 0.4, x1 - 0.6, x1, "x", "shield")
    m.cyl((0.0, z), 3.0, x0 - 0.7, x0, "x", "shield")             # the + cap
    m.cyl((0.0, z), r + 0.02, 13.0, 15.0, "x", "red")             # a band near +
    return m


MODELS = {
    "ESP32-S3-MINI-1": esp32_s3_mini, "Ra-01SH": ra01sh, "SAM-M8Q": sam_m8q, "USB-C_HRO_TYPE-C-31-M-12": usb_c,
    "JST_SH_SM04B-SRSS-TB": jst_sh4, "FPC_Jushuo_AFC07-S24FCA": fpc24, "SHT40": sht4x, "MiCS-5524": mics5524,
    "AS3935_MLPQ-16": mlpq16, "Coilcraft_MA5532-AE": ma5532, "Cell_18650": cell18650,
}


def main():
    for name, make in MODELS.items():
        make().write(name)
    print("wrote", len(MODELS), "models to", os.path.normpath(OUT))


if __name__ == "__main__":
    main()
