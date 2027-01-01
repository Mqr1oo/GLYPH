# GLYPH carrier board (v1)

One board under the LilyGO T3-S3 E-Paper that carries everything GLYPH has
as Qwiic modules today. The build needs one Qwiic cable and the battery
lead instead of four modules and five cables.

| On the board | Part | I2C |
|---|---|---|
| GNSS | u-blox SAM-M10Q (patch antenna built in; the SAM-M8Q's newer, cheaper successor) | 0x42 |
| Motion | ST LSM6DSOX | 0x6A |
| Compass | ST LIS3MDL | 0x1C |
| Temperature, humidity | Sensirion SHT40 | 0x44 |
| Buttons A, B, C | 3 × 6 mm tactile switches on an NXP PCF8574T | 0x20 |
| Power | 18650 holder (underneath), on/off switch, battery lead to the LilyGO | |
| Spare | a second Qwiic port | |

The addresses are the ones the firmware already uses, so the GNSS, motion,
compass and climate code work unchanged. The buttons are new: firmware
from **07.10.26.2** reads them from the PCF8574 when it finds one at 0x20,
and from the Modulino Buttons otherwise.

Board: 86 × 48 mm, 2 layers, 1.6 mm, ground poured on both sides, four M2.5
holes. Rules are JLCPCB's standard ones (0.127 mm track and gap, 0.3 mm
drill).

## Files

| File | What |
|---|---|
| `glyph-carrier.kicad_pro` / `.kicad_sch` / `.kicad_pcb` | the KiCad 9 project: open it in KiCad |
| `glyph-carrier-schematic.pdf` | the schematic to read |
| `fab/` | for ordering: Gerbers + drill (zip), BOM and placement for assembly |
| `glyph-carrier-top.png`, `-bottom.png` | how it looks |
| `tools/` | the scripts the schematic and board are made from (`design.py` is the single list of parts and nets) |

To change the board, edit `tools/design.py` and run, from `tools/`:

```
python make_schematic.py
"C:\Program Files\KiCad\9.0\bin\python.exe" make_pcb.py
```

`make_pcb.py` routes with Freerouting 1.9.0 (`tools-pcb/freerouting-1.9.0.jar` next to
the repo, run on Android Studio's Java 21). Or edit the files directly in KiCad; then the scripts no
longer apply.

## Ordering at JLCPCB

1. Upload `fab/glyph-carrier-gerbers.zip`. Defaults are fine: 2 layers,
   1.6 mm, any colour.
2. For assembly (recommended: the LGA chips are hard to solder by hand),
   choose "PCBA", top side, and upload `fab/glyph-carrier-bom.csv` and
   `fab/glyph-carrier-cpl.csv`. Match each line to an LCSC part by the MPN
   column; check the rotation of the chips in the preview.
3. The 18650 holder, the slide switch and the connectors can be soldered by
   hand afterwards.

## Check before you order

- **Battery lead (J3)**: a JST PH 2.0 mm socket. The LilyGO's battery
  socket is smaller (1.25 mm). Use a PH 2.0 to 1.25 mm lead and check the
  polarity with a meter before plugging it in: pin 1 is + .
- **The case**: the board is a new shape. The buttons sit along one long
  edge (A, B, C, 15 mm apart), the switch on the short edge, the SHT40 at
  the bottom-left edge. The case needs a new inner layout.
- **Compass axes**: the LIS3MDL sits differently from the Adafruit board;
  the compass may need its axes swapped in the firmware after a first test.
- **GNSS**: the SAM-M10Q is u-blox's successor to the SAM-M8Q in the same
  package; check its pin table against the footprint before ordering.
  V_BCKP is on 3.3 V (no backup cell): after the switch was off, the first
  fix is a cold start (a minute or so in the open).

Made from GLYPH's own schematic choices; not tested on hardware yet.
