"""Writes the parts KiCad's libraries do not have: ../glyph.kicad_sym
(symbols) and ../glyph.pretty (footprints).

  CH221K    WCH USB Power Delivery sink in SOT-23-6: asks the charger for
            5 to 20 V, chosen by one resistor (manual, table 5-1 and 6.4).
  Ra-01SH   Ai-Thinker SX1262 LoRa module, 17 x 16 mm, 16 castellated pads
            at 2 mm, the Ra-01 land pattern (KiCad's Ai-Thinker-Ra-01-LoRa).
  Coilcraft_MA5532-AE   the AS3935's antenna coil, from Coilcraft's
            document 1029: 11.7 x 3.5 x 2.6 mm, pads 1.3 x 3.2 at 8.0 mm.

    python make_symbols.py
"""
import os

from kicadlib import Sym, dump

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "glyph.kicad_sym")
FP_OUT = os.path.join(HERE, "..", "glyph.pretty")
G = 2.54


def effects(hide=False):
    e = [Sym("effects"), [Sym("font"), [Sym("size"), 1.27, 1.27]]]
    if hide:
        e.append([Sym("hide"), Sym("yes")])
    return e


def prop(name, value, x, y, hide=False):
    return [Sym("property"), name, value, [Sym("at"), x, y, 0], effects(hide)]


def symbol(name, ref, fp, datasheet, description, left, right, width=15.24):
    """left/right: [(number, name, type)] top to bottom; None leaves a gap."""
    rows = max(len(left), len(right))
    h = (rows + 1) * G
    top = h / 2
    body = [Sym("symbol"), name + "_0_1",
            [Sym("rectangle"), [Sym("start"), -width / 2, top], [Sym("end"), width / 2, -top],
             [Sym("stroke"), [Sym("width"), 0.254], [Sym("type"), Sym("default")]],
             [Sym("fill"), [Sym("type"), Sym("background")]]]]
    pins = [Sym("symbol"), name + "_1_1"]
    for side, lst in ((-1, left), (1, right)):
        for i, p in enumerate(lst):
            if p is None:
                continue
            num, pname, ptype = p
            y = top - G * (i + 1)
            x = side * (width / 2 + G)
            pins.append([Sym("pin"), Sym(ptype), Sym("line"), [Sym("at"), x, y, 0 if side < 0 else 180],
                         [Sym("length"), G], [Sym("name"), pname, effects()], [Sym("number"), num, effects()]])
    return [Sym("symbol"), name, [Sym("pin_names"), [Sym("offset"), 1.016]],
            [Sym("exclude_from_sim"), Sym("no")], [Sym("in_bom"), Sym("yes")], [Sym("on_board"), Sym("yes")],
            prop("Reference", ref, 0, top + 1.27), prop("Value", name, 0, -top - 1.27),
            prop("Footprint", fp, 0, 0, hide=True), prop("Datasheet", datasheet, 0, 0, hide=True),
            prop("Description", description, 0, 0, hide=True), body, pins,
            [Sym("embedded_fonts"), Sym("no")]]


def line(x1, y1, x2, y2, layer, width):
    return [Sym("fp_line"), [Sym("start"), x1, y1], [Sym("end"), x2, y2],
            [Sym("stroke"), [Sym("width"), width], [Sym("type"), Sym("solid")]], [Sym("layer"), layer]]


def box(x, y, layer, width):
    return [line(-x, -y, x, -y, layer, width), line(x, -y, x, y, layer, width),
            line(x, y, -x, y, layer, width), line(-x, y, -x, -y, layer, width)]


def ma5532():
    font = [Sym("effects"), [Sym("font"), [Sym("size"), 1, 1], [Sym("thickness"), 0.15]]]
    fp = [Sym("footprint"), "Coilcraft_MA5532-AE", [Sym("version"), 20241229], [Sym("generator"), "glyph"],
          [Sym("layer"), "F.Cu"],
          [Sym("descr"), "Coilcraft MA5532-AE RFID transponder coil, 100 uH, the AS3935's antenna "
                         "(https://www.coilcraft.com/getmedia/df53f62b-d229-48dc-aca7-27a25052f1de/ma5532.pdf)"],
          [Sym("tags"), "coil antenna AS3935 lightning"],
          [Sym("property"), "Reference", "REF**", [Sym("at"), 0, -2.8, 0], [Sym("layer"), "F.SilkS"], font],
          [Sym("property"), "Value", "MA5532-AE", [Sym("at"), 0, 2.8, 0], [Sym("layer"), "F.Fab"], font],
          [Sym("attr"), Sym("smd")]]
    fp += box(5.85, 1.75, "F.Fab", 0.1)
    fp += box(6.1, 2.0, "F.CrtYd", 0.05)
    # silk along the long sides, clear of the pads
    fp += [line(-2.9, -1.86, 2.9, -1.86, "F.SilkS", 0.12), line(-2.9, 1.86, 2.9, 1.86, "F.SilkS", 0.12)]
    for n, x in (("1", -4.0), ("2", 4.0)):
        fp.append([Sym("pad"), n, Sym("smd"), Sym("rect"), [Sym("at"), x, 0], [Sym("size"), 1.3, 3.2],
                   [Sym("layers"), "F.Cu", "F.Paste", "F.Mask"]])
    fp.append([Sym("model"), "${KIPRJMOD}/3d/Coilcraft_MA5532-AE.wrl",
               [Sym("offset"), [Sym("xyz"), 0, 0, 0]], [Sym("scale"), [Sym("xyz"), 1, 1, 1]],
               [Sym("rotate"), [Sym("xyz"), 0, 0, 0]]])
    fp.append([Sym("embedded_fonts"), Sym("no")])
    return fp


def main():
    ch221k = symbol(
        "CH221K", "U", "Package_TO_SOT_SMD:SOT-23-6", "~",
        "USB PD sink (WCH CH224 manual, 6.4): 1 k from VBUS to VDD with 1 uF, 5.1 k on CC1 and CC2, "
        "Rset VDD-CFG (20 k = 9 V)",
        left=[("1", "VDD", "power_in"), ("2", "GND", "power_in"), ("3", "PG", "open_collector")],
        right=[("4", "CC1", "bidirectional"), ("5", "CC2", "bidirectional"), ("6", "CFG", "passive")])
    ra01sh = symbol(
        "Ra-01SH", "U", "RF_Module:Ai-Thinker-Ra-01-LoRa", "https://docs.ai-thinker.com/en/lora",
        "Ai-Thinker SX1262 LoRa module, 22 dBm, crystal (no TCXO); TXEN/RXEN switch the RF path, "
        "the antenna on pad 1",
        left=[("1", "ANT", "passive"), ("2", "GND", "power_in"), ("3", "3V3", "power_in"),
              ("4", "RST", "input"), ("5", "TXEN", "input"), ("6", "DIO1", "bidirectional"),
              ("7", "DIO2", "bidirectional"), ("8", "DIO3", "bidirectional")],
        right=[("16", "GND", "passive"), ("15", "NSS", "input"), ("14", "MOSI", "input"),
               ("13", "MISO", "output"), ("12", "SCK", "input"), ("11", "RXEN", "input"),
               ("10", "BUSY", "output"), ("9", "GND", "passive")],
        width=17.78)
    lib = [Sym("kicad_symbol_lib"), [Sym("version"), 20241209], [Sym("generator"), "glyph"],
           [Sym("generator_version"), "9.0"], ch221k, ra01sh]
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write(dump(lib) + "\n")
    print("wrote", os.path.normpath(OUT))
    os.makedirs(FP_OUT, exist_ok=True)
    path = os.path.join(FP_OUT, "Coilcraft_MA5532-AE.kicad_mod")
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(dump(ma5532()) + "\n")
    print("wrote", os.path.normpath(path))


if __name__ == "__main__":
    main()
