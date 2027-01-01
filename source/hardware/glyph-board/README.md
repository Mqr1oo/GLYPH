# GLYPH board (v2)

The whole of GLYPH on one board: no LilyGO, no Qwiic modules, no cables
between them. It has everything the LilyGO T3-S3 E-Paper has, on the same
ESP32 pins, so the GLYPH firmware runs on it unchanged, plus everything GLYPH
adds today, plus three sensors a phone does not have.

| On the board | Part | Notes |
|---|---|---|
| Processor | Espressif ESP32-S3-MINI-1-N4R2 | the LilyGO's chip; the whole module on the board, its Wi-Fi and Bluetooth antenna at the top edge |
| LoRa | Ai-Thinker Ra-01SH (SX1262, 22 dBm) | on an **SMA jack** at the top edge, like the LilyGO's; own 3.3 V regulator switched by IO35 |
| GNSS | u-blox SAM-M8Q (patch antenna built in) | I2C 0x42, at the top edge on the ground plane; a SAM-M10Q fits the same pads |
| Motion, compass | ST LSM6DSOX + LIS3MDL (**9 axes**) | I2C 0x6A, 0x1C; kept away from what disturbs them (below) |
| Temperature, humidity | Sensirion SHT40 | I2C 0x44, at the bottom edge |
| Barometer | ST LPS22HB (LPS22DF, LPS22HH fit the same pads) | I2C 0x5C: altitude, the weather's trend; the HB is the one LCSC has in stock |
| Lightning | Sciosense AS3935 + Coilcraft MA5532-AE coil | I2C 0x03, IRQ on IO10: storms up to 40 km, and how far |
| Carbon monoxide | SGX MiCS-5524 | heater switched by IO21, reading on IO9 |
| Buttons A, B, C | NXP PCF8574 + a 4-pin port (JST SH: GND, A, B, C) | I2C 0x20; wire the case's buttons to the port |
| Display | the LilyGO's 24-pin e-paper FPC with its boost circuit | for the 2.13" 250x122 **GDEY0213B74** (DEPG0213BN), the panel the firmware drives: plug its ribbon in and it works; it draws nothing while it shows a page. The connector's mouth faces the middle of the board: the ribbon comes in over the board, not over the edge |
| Storage | microSD (Hirose DM3AT, push-push) | on the left edge under the USB-C, the card goes in from the side; its own SPI, as on the LilyGO |
| Charging | USB-C with Power Delivery: WCH CH221K asks the charger for **9 V**; TI BQ25895 charges at **2 A** | about 4 times the LilyGO's 0.5 A; any 5 V charger works too |
| Battery | one 18650 underneath, on/off switch, voltage on IO1 | the switch cuts the electronics; the cell still charges when off |
| Also | BOOT and RST buttons, LED (IO37), Qwiic port, 2x4 GPIO header (SMD), 3 M2 holes | |

Board: 84 x 48 mm, 4 layers (layer 2 is all ground), 1.6 mm, JLCPCB's
standard rules (0.127 mm track and gap, 0.3 mm vias). Every part's name is
on the silkscreen (ESP32-S3, LoRa SX1262, GPS, 9-AXIS IMU, SHT40, BARO,
LIGHTNING, AS3935, CO, USB-C PD, CHARGER, ON/OFF, BOOT, RST, ...).

## Antennas

- **LoRa**: the module's antenna pad (1) is the corner right under the SMA
  jack: 4.5 mm of 50 ohm line (0.35 mm over layer 2's ground, ground poured
  0.25 mm beside it), ground vias in the jack's pads and beside the line.
  Screw on an 868 MHz antenna before sending.
- **GNSS**: the SAM-M8Q's patch faces up, at the top edge, over the solid
  ground of layer 2. Nothing tall next to it; keep the case open to the sky
  there (plastic, no metal paint).
- **Wi-Fi, Bluetooth**: the whole ESP32 module is on the board, its antenna
  end at the top edge. No copper under the antenna on any layer, nor 2.8 mm
  to each side of it, and no part there; no metal in the case over it. A
  little less range than an antenna hanging over the edge, plenty for the
  phone beside you. The LoRa jack is 30 mm away from it.

## Sensors, kept honest

- **9 axes**: the IMU and the compass sit 15 mm and more from both
  inductors, the lightning coil's ferrite, the CO heater, the screws and the
  charger. No via under them and no track under them on any layer (the
  ground plane under them stays whole), so no current flows close by. The
  cell's steel can underneath is fixed to the board: the compass calibration
  takes it out. While charging at 2 A the ground carries that current: read
  the compass off the charger.
- **Lightning**: the coil has no copper under it on any layer, 35 mm from
  the charger's inductor; the chip tunes it to 500 kHz with its own
  capacitors (firmware). Optional: leave U15 and L3 off to save about $12.
- **CO**: in the bottom left corner, away from the SHT40, the barometer and
  the IMU it would warm. The heater takes 32 mA (76 mW) while on; firmware
  runs it in short bursts. Not a certified CO alarm: it shows a trend, it
  does not replace a detector at home.
- **SHT40, barometer**: at the bottom edge, away from the ESP32, the charger
  and the regulators; give them a vent in the case.

## Pins

The firmware's (GLYPH_.ino), all as on the LilyGO:

| | Pins |
|---|---|
| LoRa | SCK 5, MISO 3, MOSI 6, CS 7, RST 8, DIO1 33, BUSY 34, power 35 |
| microSD | SCK 14, MISO 2, MOSI 11, CS 13 |
| e-paper | on the SD bus: CS 15, DC 16, RST 47, BUSY 48 |
| I2C (sensors, GNSS, buttons, Qwiic) | SDA 43, SCL 44 |
| battery voltage | 1 (half the cell) |
| BOOT | 0 |

New, for the firmware to use: lightning IRQ on IO10, CO heater on IO21 (off
at reset), CO reading on IO9 (ADC1), the charger's own I2C (SDA 40, SCL 39,
INT 41; the BQ25895 is at 0x6A there, away from the IMU's 0x6A), the
PCF8574's INT on IO4 (an RTC pin, for waking on a button), the LED on IO37,
and IO12, 17, 18, 36, 38, 42 on the GPIO header (1 = 3V3, 2 = GND).

## Files

| File | What |
|---|---|
| `glyph-board.kicad_pro` / `.kicad_sch` / `.kicad_pcb` / `.kicad_dru` | the KiCad 9 project and its extra rules |
| `glyph.kicad_sym`, `glyph.pretty/` | the parts KiCad lacks (CH221K, Ra-01SH, the MA5532 coil) |
| `3d/` | 3D models of the parts KiCad has none for, and the cell |
| `glyph-board-schematic.pdf` | the schematic to read |
| `fab/` | for ordering: Gerbers + drill (zip), BOM and placement for assembly |
| `glyph-board-top.png`, `-bottom.png`, `-3d.png` | how it looks |
| `tools/` | the scripts it is made from; `design.py` is the one list of parts and nets |

To change the board, edit `tools/design.py` and run, from `tools/`:

```
python make_symbols.py
python make_models.py
python make_schematic.py
"C:\Program Files\KiCad\9.0\bin\python.exe" make_pcb.py
python make_fab.py
```

`make_pcb.py` places the small parts beside the pads they serve, routes with
Freerouting 1.9.0 (`tools-pcb/freerouting-1.9.0.jar` next to the repo, run on
Android Studio's Java 21) and pours the ground. Freerouting routes the same
board differently each time: the script runs KiCad's DRC after each try and
routes again (up to 6 tries, 2-5 minutes each) until nothing is left open. Or edit the files in KiCad;
then the scripts no longer apply.

## Ordering at JLCPCB, all assembled

1. Upload `fab/glyph-board-gerbers.zip`: 4 layers, 1.6 mm, any colour.
2. PCB Assembly, **Standard** (the holder is through-hole), top side: upload
   `fab/glyph-board-bom.csv` and `fab/glyph-board-cpl.csv`. The BOM's
   `LCSC Part #` column names every part JLCPCB stocks (checked 2026-10-07).
   The placement file already turns the parts whose JLCPCB model sits
   differently from KiCad's footprint (`JLC_TURN` in `make_fab.py`: the two
   SOT-23-6, the SOT-23-5, the SSOP-20, the compass, both SOT-323 and the
   SMA jack). In the preview, check every chip's pin-1 dot against the
   silkscreen triangle and the diodes' cathode bars against the closed end
   of their outline before going on.
3. The three with no LCSC number, JLCPCB's Global Sourcing buys for the
   order (from DigiKey/Mouser, 1-2 weeks more): the MA5532 coil, the 18650
   holder, and the AS3935 (LCSC lists it, out of stock).
4. Ask for the two hand-soldered steps in the order's notes: the 18650
   holder underneath (through-hole) and the SMA jack's two bottom pads.

What it costs (October 2026, USD). Each part at its LCSC price for the
quantity, JLCPCB's published Standard PCBA fees, DigiKey's price for the three
Global Sourcing parts; JLCPCB's quote at order time is the real number:

| | 2 boards | 5 boards | 10 boards |
|---|---|---|---|
| Parts from LCSC (52 kinds) | 123 | 307 | 553 |
| Global Sourcing: AS3935, coil, holder, + about 12 freight | 41 | 85 | 139 |
| Assembly: setup 25.56, stencil 8.21, loading 54 kinds of part x 1.53, 608 joints x 0.0016 a board, hand soldering 3.58 | 123 | 126 | 131 |
| 4-layer PCBs (5 made at least) | 8 | 8 | 13 |
| Shipping to Romania (DHL/FedEx) | 22 | 25 | 30 |
| **Total before VAT** | **317** | **552** | **866** |
| **With 21 % VAT, per board** | **192** | **134** | **105** |

A board's parts come to about $60; the dearest are the SAM-M8Q (12), the
AS3935 (9.35), the Amphenol SMA jack (8.6), the MiCS-5524 (6.5), the ESP32
(5), the Ra-01SH (4.6), the IMU and compass (3.9 + 3.8) and the holder (3.5).
The assembly fees are per order, which is why 10 boards cost half as much
each as 2.

Cheaper, if you can do without: leave the lightning and CO sensors off (U15,
L3, C45-C47, R30, R31; U16, Q2, R26-R28, C48) and fit an LCSC edge SMA
(XUNPU SMA-KE-347-H13.5-1.6, C5723200, $0.41; check its drawing against the
pads first): **$154 / $100 / $76 a board** for 2 / 5 / 10.

Per device on top: the 2.13" e-paper panel (about $7), an 18650 cell (5-8),
an 868 MHz SMA antenna (3-5), the case and three buttons. Over EUR 150 the
courier also charges for customs clearance (about EUR 10-20).

## Check before you order

- **Ra-01SH antenna**: the board takes the radio from the module's pad 1.
  Check on the module that its RF reaches pad 1 (not only its IPEX socket);
  otherwise move its 0 ohm link, or join the IPEX to the SMA with a pigtail.
- **LoRa crystal**: the Ra-01SH has a plain crystal. Firmware 07.10.26.5 and
  later start it (after trying a TCXO at 1.6 V and 1.8 V).
- **E-paper FPC**: the pin order is the LilyGO's, for a top-contact
  back-flip connector, with the ribbon's contacts facing up. The connector
  now faces the middle of the board: lay the panel where it goes in the case
  and fold its ribbon into the connector before ordering; if its contacts
  come out facing down, the panel goes the other way round or the ribbon
  takes a half twist.
- **Barometer**: the LPS22HB answers 0xB1 to WHO_AM_I (the DF 0xB4, the HH
  0xB3); the barometer support still to write in the firmware should take
  all three.
- **AS3935**: I2C (SI high), address 0x03, regulator off, CS held high by
  R30. Firmware tunes the coil (TUN_CAP) and reads it; until then it sleeps.
- **Battery**: + goes by the USB-C end (silkscreen underneath). The holder's
  two pegs pass through the board, nothing sits over them.
- **Power Delivery**: R5 sets what the CH221K asks for: 10 k = 5 V,
  20 k = 9 V (fitted), 47 k = 12 V. The BQ25895 takes up to 14 V; keep 9 V.
- **Charging current**: the BQ25895's own defaults (2 A into the cell, input
  held to 2 A by R8 = 180 ohm). No firmware is needed for it to charge.

Made from GLYPH's own schematic choices and the parts' datasheets; not
tested on hardware yet. Have a first one assembled and checked before more.
