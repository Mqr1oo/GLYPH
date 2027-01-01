"""GLYPH board v2: the whole device on one board, the one description the
schematic and the board are made from (make_schematic.py, make_pcb.py).

Everything the LilyGO T3-S3 E-Paper has, on the same ESP32 pins, so the
GLYPH firmware runs unchanged, plus what GLYPH adds over Qwiic today, plus
three sensors a phone does not have:

  - ESP32-S3-MINI-1 (the LilyGO's chip), native USB on the USB-C port
  - LoRa: Ai-Thinker Ra-01SH (SX1262, 22 dBm) on an SMA jack at the top
    edge, like the LilyGO's; its own 3.3 V regulator switched by IO35 like
    the LilyGO's; RXEN is DIO2 inverted, so the RF switch follows the SX1262
    by itself (firmware 07.10.26.5 starts its crystal)
  - e-paper: the LilyGO's 24-pin FPC with its boost circuit, for the 2.13"
    GDEY0213B74 / DEPG0213BN panel the firmware drives
  - microSD on its own SPI, as on the LilyGO
  - GNSS u-blox SAM-M8Q (0x42), IMU LSM6DSOX (0x6A), compass LIS3MDL (0x1C),
    SHT40 (0x44), barometer LPS22DF (0x5C), lightning sensor AS3935 (0x03),
    buttons A/B/C on a PCF8574 (0x20) through a 4-pin port
  - carbon monoxide: SGX MiCS-5524, its heater switched by IO21, its
    reading on IO9
  - power: USB-C with Power Delivery (CH221K asks the charger for 9 V), a
    TI BQ25895 charger (2 A into the cell, power path, its own I2C on IO39/
    IO40), an 18650 underneath, an on/off switch, battery voltage on IO1
  - BOOT (IO0) and RESET buttons, LED on IO37, Qwiic, a 2x4 GPIO header

Pins the firmware uses (GLYPH_.ino): radio SCK 5 MISO 3 MOSI 6 CS 7 RST 8
DIO1 33 BUSY 34 power 35; SD SCK 14 MISO 2 MOSI 11 CS 13; e-paper CS 15
DC 16 RST 47 BUSY 48 (on the SD bus); I2C SDA 43 SCL 44; battery 1; BOOT 0.
New: lightning IRQ 10, CO heater 21, CO reading 9.

Each part: reference, symbol, value, footprint, manufacturer part, per pin
the net ('NC' unused), and either a fixed place on the board
`pcb=(x, y, rotation, side)` (mm from the top left corner) or `near`, a pad
of another part the placer puts it beside (make_pcb.py). `label` is what
the silkscreen says beside the part, and on which side of it (N, S, E, W).
"""

BOARD_W, BOARD_H = 84.0, 48.0
PROJECT = "glyph-board"
TITLE = "GLYPH board"

C0402 = "Capacitor_SMD:C_0402_1005Metric"
C0603 = "Capacitor_SMD:C_0603_1608Metric"
C0805 = "Capacitor_SMD:C_0805_2012Metric"
R0402 = "Resistor_SMD:R_0402_1005Metric"
R0603 = "Resistor_SMD:R_0603_1608Metric"
JST4 = "Connector_JST:JST_SH_SM04B-SRSS-TB_1x04-1MP_P1.00mm_Horizontal"

# The LCSC part (JLCPCB's stock) for each manufacturer part, checked
# 2026-10-07; none for the ones JLCPCB must buy elsewhere (Global Sourcing).
LCSC = {
    "Espressif ESP32-S3-MINI-1-N4R2": "C3013941",
    "Samsung CL10A106KP8NNNC": "C19702",
    "Samsung CL05B104KO5NNNC": "C1525",
    "Samsung CL05A105KA5NQNC (25 V)": "C52923",
    "Samsung CL10A475KO8NNNC": "C19666",
    "Samsung CL05B473KO5NNNC": "C307434",
    "Samsung CL21A106KAYNNNE (25 V)": "C15850",
    "Samsung CL21A475KAQNNNE (25 V)": "C1779",
    "Murata GCM1555C1H911JA16D (C0G)": "C2941944",
    "UNI-ROYAL 0402WGF1002TCE": "C25744",
    "UNI-ROYAL 0402WGF1001TCE": "C11702",
    "UNI-ROYAL 0402WGF2002TCE": "C25765",
    "UNI-ROYAL 0402WGF5101TCE": "C25905",
    "UNI-ROYAL 0402WGF1800TCE": "C38941",
    "UNI-ROYAL 0402WGF5231TCE": "C25907",
    "UNI-ROYAL 0402WGF3012TCE": "C29402",
    "UNI-ROYAL 0402WGF2201TCE": "C25879",
    "UNI-ROYAL 0402WGF1003TCE": "C25741",
    "UNI-ROYAL 0402WGF4701TCE": "C25900",
    "UNI-ROYAL 0402WGF4702TCE": "C25792",
    "UNI-ROYAL 0603WAF270JT5E": "C25190",
    "UNI-ROYAL 0603WAFR470T5E": "C23411",
    "Murata NCP18XH103F03RB": "C13564",
    "Hubei KENTO KT-0603G": "C12624",
    "Hubei KENTO KT-0603R": "C2286",
    "C&K PTS810SJM250SMTRLFS": "C116501",
    "C&K PCM12SMTR": "C221841",
    "Korean Hroparts TYPE-C-31-M-12": "C165948",
    "STMicroelectronics USBLC6-2SC6": "C7519",
    "WCH CH221K": "C5125736",
    "Texas Instruments BQ25895RTWR": "C80200",
    "Cenker CKCS4030-2.2uH/M (Isat > 4 A)": "C354584",
    "Sunlord SWPA3012S680MT": "C83421",
    "Richtek RT9080-33GJ5": "C841192",
    "Ai-Thinker Ra-01SH (LCSC C2764087)": "C2764087",
    "Texas Instruments SN74LVC1G04DBVR": "C7827",
    "u-blox SAM-M8Q-0-10 (SAM-M10Q fits too)": "C5447387",
    "ST LSM6DSOXTR": "C481766",
    "ST LIS3MDLTR": "C478483",
    "Sensirion SHT40-AD1B-R3": "C2848306",
    "ST LPS22HBTR (LPS22DF and LPS22HH fit the same pads)": "C94049",
    "NXP PCF8574TS/3": "C57790",
    "JST SM04B-SRSS-TB": "C51940130",
    "Sciosense AS3935-BQFT": "C3178344",
    "SGX Sensortech MiCS-5524": "C3659348",
    "Vishay Si1308EDL-T1-GE3": "C469327",
    "Hirose DM3AT-SF-PEJM5": "C114218",
    "0.5 mm 24P back-flip FPC, top contact (as the LilyGO's)": "C262567",
    "onsemi MBR0530T1G": "C82046",
    "2.54 mm 2x4 SMD pin header": "C192300",
    "Amphenol 132289 (SMA jack, edge mount, 1.6 mm board)": "C3172723",
}

PARTS = []
GROUPS = []          # (title, first part index) for the schematic


def group(title):
    GROUPS.append((title, len(PARTS)))


def part(ref, sym, value, fp, mpn, pins, pcb=None, near=None, label=None):
    PARTS.append(dict(ref=ref, sym=sym, value=value, fp=fp, mpn=mpn, pins=pins, pcb=pcb, near=near,
                      label=label))


def cap(ref, value, a, b, near, size="0402", pcb=None):
    fp, mpn = {
        ("910pF", "0402"): (C0402, "Murata GCM1555C1H911JA16D (C0G)"),
        ("100nF", "0402"): (C0402, "Samsung CL05B104KO5NNNC"),
        ("47nF", "0402"): (C0402, "Samsung CL05B473KO5NNNC"),
        ("1uF", "0402"): (C0402, "Samsung CL05A105KA5NQNC (25 V)"),
        ("4.7uF", "0603"): (C0603, "Samsung CL10A475KO8NNNC"),
        ("4.7uF", "0805"): (C0805, "Samsung CL21A475KAQNNNE (25 V)"),
        ("10uF", "0603"): (C0603, "Samsung CL10A106KP8NNNC"),
        ("10uF", "0805"): (C0805, "Samsung CL21A106KAYNNNE (25 V)"),
    }[(value, size)]
    part(ref, "Device:C", value, fp, mpn, {"1": a, "2": b}, pcb=pcb, near=None if pcb else near)


def res(ref, value, a, b, near, size="0402"):
    code = {"0.47R": "0603WAFR470T5E", "27R": "0603WAF270JT5E", "180R": "0402WGF1800TCE",
            "1k": "0402WGF1001TCE", "2.2k": "0402WGF2201TCE", "4.7k": "0402WGF4701TCE",
            "5.1k": "0402WGF5101TCE", "5.23k": "0402WGF5231TCE", "10k": "0402WGF1002TCE",
            "20k": "0402WGF2002TCE", "30.1k": "0402WGF3012TCE", "47k": "0402WGF4702TCE",
            "100k": "0402WGF1003TCE"}[value]
    part(ref, "Device:R", value, R0603 if size == "0603" else R0402, "UNI-ROYAL " + code,
         {"1": a, "2": b}, near=near)


# ====================================================================== ESP32
group("ESP32-S3")
part("U1", "RF_Module:ESP32-S3-MINI-1", "ESP32-S3-MINI-1-N4R2", "RF_Module:ESP32-S2-MINI-1",
     "Espressif ESP32-S3-MINI-1-N4R2",
     {"1": "GND", "2": "GND", "3": "+3V3", "4": "IO0", "5": "VBAT_ADC", "6": "SD_MISO", "7": "RF_MISO",
      "8": "PCF_INT", "9": "RF_SCK", "10": "RF_MOSI", "11": "RF_NSS", "12": "RF_RST", "13": "CO_ADC",
      "14": "LIGHT_IRQ", "15": "SPI_MOSI", "16": "IO12", "17": "SD_CS", "18": "SPI_SCK", "19": "EPD_CS",
      "20": "EPD_DC", "21": "IO17", "22": "IO18", "23": "USB_DM", "24": "USB_DP", "25": "CO_HEAT",
      "26": "NC", "27": "EPD_RST", "28": "RF_DIO1", "29": "RF_BUSY", "30": "EPD_BUSY", "31": "RF_PWR_EN",
      "32": "IO36", "33": "LED_IO37", "34": "IO38", "35": "BQ_SCL", "36": "BQ_SDA", "37": "BQ_INT",
      "38": "IO42", "39": "SDA", "40": "SCL", "41": "NC", "42": "GND", "43": "GND", "44": "NC",
      "45": "EN", **{str(n): "GND" for n in range(46, 66)}},
     # The whole module on the board, its antenna end at the top edge, no
     # copper under the antenna nor 2.8 mm to its sides (make_pcb.py).
     pcb=(31.5, 10.1, 0, "F"), label=("ESP32-S3", "S"))
cap("C1", "10uF", "+3V3", "GND", "U1.3", "0603")
cap("C2", "100nF", "+3V3", "GND", "U1.3")
res("R1", "10k", "+3V3", "EN", "U1.45")
cap("C3", "1uF", "EN", "GND", "U1.45")
res("R2", "10k", "+3V3", "IO0", "U1.4")
part("SW2", "Switch:SW_Push", "RESET", "Button_Switch_SMD:SW_SPST_PTS810", "C&K PTS810SJM250SMTRLFS",
     {"1": "EN", "2": "GND"}, pcb=(33.0, 24.2, 0, "F"), label=("RST", "S"))
part("SW3", "Switch:SW_Push", "BOOT", "Button_Switch_SMD:SW_SPST_PTS810", "C&K PTS810SJM250SMTRLFS",
     {"1": "IO0", "2": "GND"}, pcb=(26.0, 24.2, 0, "F"), label=("BOOT", "S"))
res("R3", "1k", "LED_IO37", "LED_USER", "U1.33")
part("D1", "Device:LED", "green", "LED_SMD:LED_0603_1608Metric", "Hubei KENTO KT-0603G",
     {"1": "GND", "2": "LED_USER"}, near="R3.2")

# ====================================================================== USB-C and Power Delivery
group("USB-C, Power Delivery")
part("J1", "Connector:USB_C_Receptacle_USB2.0_16P", "USB-C", "Connector_USB:USB_C_Receptacle_HRO_TYPE-C-31-M-12",
     "Korean Hroparts TYPE-C-31-M-12",
     {"A1": "GND", "A12": "GND", "B1": "GND", "B12": "GND", "A4": "VBUS", "A9": "VBUS", "B4": "VBUS",
      "B9": "VBUS", "A5": "CC1", "B5": "CC2", "A6": "USB_DP", "B6": "USB_DP", "A7": "USB_DM",
      "B7": "USB_DM", "A8": "NC", "B8": "NC", "S1": "GND"},
     pcb=(4.0, 11.0, 270, "F"), label=("USB-C PD", "S"))
part("U13", "Power_Protection:USBLC6-2SC6", "USBLC6-2SC6", "Package_TO_SOT_SMD:SOT-23-6",
     "STMicroelectronics USBLC6-2SC6",
     # Its rail on 3.3 V, not VBUS: VBUS is 9 V with Power Delivery, over its 6 V.
     {"1": "USB_DP", "6": "USB_DP", "3": "USB_DM", "4": "USB_DM", "2": "GND", "5": "+3V3"},
     pcb=(11.1, 8.1, 90, "F"))
# CH221K: 9 V from a PD charger, 5 V from anything else. Rd 5.1 k on both CC.
part("U9", "GLYPH:CH221K", "CH221K", "Package_TO_SOT_SMD:SOT-23-6", "WCH CH221K",
     {"1": "CH_VDD", "2": "GND", "3": "NC", "4": "CC1", "5": "CC2", "6": "CH_CFG"},
     pcb=(11.1, 13.6, 90, "F"))
res("R4", "1k", "VBUS", "CH_VDD", "U9.1")
cap("C4", "1uF", "CH_VDD", "GND", "U9.1")
res("R5", "20k", "CH_VDD", "CH_CFG", "U9.6")
res("R6", "5.1k", "CC1", "GND", "U9.4")
res("R7", "5.1k", "CC2", "GND", "U9.5")

# ====================================================================== charger
group("Charger BQ25895")
# D+ and D- tied together: a dedicated charger to the BQ25895 (3.25 A, held
# to 2 A by ILIM), and the USB data lines stay the ESP32's. CE and OTG low:
# always charging, never boosting. Its I2C is its own (IO39/IO40), free of
# the LSM6DSOX's 0x6A; firmware can read it there, and it charges without.
# The plain footprint: make_pcb.py puts 0.3 mm vias in its pad (JLCPCB's
# smallest without extra cost), not the library's 0.2 mm ones.
part("U8", "Battery_Management:BQ25895RTW", "BQ25895", "Package_DFN_QFN:Texas_RTW_WQFN-24-1EP_4x4mm_P0.5mm_EP2.7x2.7mm",
     "Texas Instruments BQ25895RTWR",
     {"1": "VBUS", "2": "BQ_DPDM", "3": "BQ_DPDM", "4": "BQ_STAT", "5": "BQ_SCL", "6": "BQ_SDA",
      "7": "BQ_INT", "8": "GND", "9": "GND", "10": "BQ_ILIM", "11": "BQ_TS", "12": "NC",
      "13": "BAT", "14": "BAT", "15": "SYS", "16": "SYS", "17": "GND", "18": "GND", "19": "BQ_SW",
      "20": "BQ_SW", "21": "BQ_BTST", "22": "BQ_REGN", "23": "BQ_PMID", "24": "NC", "25": "GND"},
     pcb=(15.6, 15.0, 0, "F"), label=("CHARGER", "E", 90))
# The inductor right over the switching pins (19, 20).
part("L2", "Device:L", "2.2uH", "Inductor_SMD:L_Cenker_CKCS4030", "Cenker CKCS4030-2.2uH/M (Isat > 4 A)",
     {"1": "BQ_SW", "2": "SYS"}, pcb=(18.6, 9.6, 0, "F"))
cap("C5", "1uF", "VBUS", "GND", "U8.1")
# PMID's cap right over its pin (23), the buck's input loop short.
cap("C6", "10uF", "BQ_PMID", "GND", "U8.23", "0805", pcb=(14.4, 10.0, 90, "F"))
cap("C7", "4.7uF", "BQ_REGN", "GND", "U8.22", "0603")
cap("C8", "47nF", "BQ_BTST", "BQ_SW", "U8.21")
cap("C9", "10uF", "SYS", "GND", "L2.2", "0805")
cap("C10", "10uF", "SYS", "GND", "U8.15", "0805")
cap("C11", "10uF", "BAT", "GND", "U8.13", "0805")
res("R8", "180R", "BQ_ILIM", "GND", "U8.10")
res("R9", "5.23k", "BQ_REGN", "BQ_TS", "U8.11")
res("R10", "30.1k", "BQ_TS", "GND", "U8.11")
# On the board over the cell: the charger's temperature.
part("TH1", "Device:Thermistor_NTC", "10k NTC", "Resistor_SMD:R_0603_1608Metric", "Murata NCP18XH103F03RB",
     {"1": "BQ_TS", "2": "GND"}, pcb=(29.5, 28.4, 90, "F"))
res("R11", "2.2k", "SYS", "CHG_LED", "U8.4")
part("D2", "Device:LED", "red", "LED_SMD:LED_0603_1608Metric", "Hubei KENTO KT-0603R",
     {"1": "BQ_STAT", "2": "CHG_LED"}, near="R11.2")
res("R12", "10k", "+3V3", "BQ_SCL", "U1.35")
res("R13", "10k", "+3V3", "BQ_SDA", "U1.36")
res("R14", "10k", "+3V3", "BQ_INT", "U1.37")

# ====================================================================== battery and power
group("Battery, switch, regulators")
# Underneath, its middle under the lower half of the board: only flat
# (SMD) parts above it, nothing whose pins come through.
part("BT1", "Device:Battery_Cell", "18650", "Battery:BatteryHolder_MPD_BH-18650-PC", "MPD BH-18650-PC",
     {"1": "BAT", "2": "GND"}, pcb=(5.55, 36.0, 180, "B"))
# SYS off, the cell still charges: the switch cuts the regulators only.
part("SW1", "Switch:SW_SPDT", "ON/OFF", "Button_Switch_SMD:SW_SPDT_PCM12", "C&K PCM12SMTR",
     {"1": "SYS_ON", "2": "SYS", "3": "NC"}, pcb=(16.3, 3.5, 180, "F"), label=("ON/OFF", "S"))
# The firmware's battery reading: half the cell on IO1 (BATTERY_DIVIDER 2).
res("R15", "100k", "BAT", "VBAT_ADC", "U1.5")
res("R16", "100k", "VBAT_ADC", "GND", "U1.5")
cap("C13", "100nF", "VBAT_ADC", "GND", "U1.5")
# The LilyGO's two RT9080s: one for everything, one for the radio (IO35).
part("U10", "Regulator_Linear:AP2112K-3.3", "RT9080-33", "Package_TO_SOT_SMD:SOT-23-5", "Richtek RT9080-33GJ5",
     {"1": "SYS_ON", "2": "GND", "3": "SYS_ON", "4": "NC", "5": "+3V3"}, pcb=(42.6, 20.6, 0, "F"))
cap("C14", "10uF", "SYS_ON", "GND", "U10.1", "0603")
cap("C15", "10uF", "+3V3", "GND", "U10.5", "0603")
part("U11", "Regulator_Linear:AP2112K-3.3", "RT9080-33", "Package_TO_SOT_SMD:SOT-23-5", "Richtek RT9080-33GJ5",
     {"1": "SYS_ON", "2": "GND", "3": "RF_PWR_EN", "4": "NC", "5": "VCC_RF"}, pcb=(81.6, 9.5, 90, "F"))
res("R17", "10k", "RF_PWR_EN", "GND", "U11.3")
cap("C16", "1uF", "SYS_ON", "GND", "U11.1")
cap("C17", "10uF", "VCC_RF", "GND", "U11.5", "0603")

# ====================================================================== LoRa
group("LoRa SX1262, SMA")
# Turned so its antenna pad (1) is the corner under the SMA jack: 2 mm of
# track between them, a coplanar line over the ground plane (make_pcb.py).
part("U2", "GLYPH:Ra-01SH", "Ra-01SH", "RF_Module:Ai-Thinker-Ra-01-LoRa", "Ai-Thinker Ra-01SH (LCSC C2764087)",
     {"1": "RF_ANT", "2": "GND", "3": "VCC_RF", "4": "RF_RST", "5": "RF_DIO2", "6": "RF_DIO1", "7": "RF_DIO2",
      "8": "NC", "9": "GND", "10": "RF_BUSY", "11": "RF_RXEN", "12": "RF_SCK", "13": "RF_MISO",
      "14": "RF_MOSI", "15": "RF_NSS", "16": "GND"},
     pcb=(70.0, 15.0, 270, "F"), label=("LoRa SX1262", "S"))
# The LilyGO's antenna jack: SMA, on the edge, pointing up.
part("J8", "Connector:Conn_Coaxial", "SMA", "Connector_Coaxial:SMA_Amphenol_132289_EdgeMount",
     "Amphenol 132289 (SMA jack, edge mount, 1.6 mm board)",
     {"1": "RF_ANT", "2": "GND"}, pcb=(77.0, 2.64, 90, "F"), label=("ANT", "W"))
cap("C18", "10uF", "VCC_RF", "GND", "U2.3", "0603")
cap("C19", "100nF", "VCC_RF", "GND", "U2.3")
# DIO2 is high only while sending (RadioLib's RF-switch mode): TXEN = DIO2,
# RXEN = not DIO2.
part("U12", "74xGxx:74LVC1G04", "74LVC1G04", "Package_TO_SOT_SMD:SOT-23-5", "Texas Instruments SN74LVC1G04DBVR",
     {"1": "NC", "2": "RF_DIO2", "3": "GND", "4": "RF_RXEN", "5": "VCC_RF"}, near="U2.11")
cap("C20", "100nF", "VCC_RF", "GND", "U12.5")

# ====================================================================== GNSS
group("GNSS SAM-M8Q")
# At the top edge, on the ground plane, its patch facing the sky.
part("U3", "RF_GPS:SAM-M8Q", "SAM-M8Q", "RF_GPS:ublox_SAM-M8Q", "u-blox SAM-M8Q-0-10 (SAM-M10Q fits too)",
     {"1": "GND", "2": "+3V3", "3": "+3V3", "4": "GND", "5": "GND", "6": "GND", "7": "NC", "8": "NC",
      "9": "SDA", "10": "GND", "11": "GND", "12": "SCL", "13": "NC", "14": "NC", "15": "GND", "16": "GND",
      "17": "+3V3", "18": "NC", "19": "NC", "20": "GND"},
     pcb=(52.3, 8.5, 0, "F"), label=("GPS", "S"))
cap("C21", "100nF", "+3V3", "GND", "U3.17")
cap("C22", "10uF", "+3V3", "GND", "U3.17", "0603")

# ====================================================================== sensors and buttons
group("Sensors, buttons, I2C")
# The 9 axes away from what disturbs them: 15 mm and more from both
# inductors, the lightning coil's ferrite, the CO heater, the screws and
# the charger; no track under them (make_pcb.py). LSM6DSOX, pin for pin the
# LSM6DSL (the symbol). SA0 low: 0x6A.
part("U4", "Sensor_Motion:LSM6DSL", "LSM6DSOX", "Package_LGA:LGA-14_3x2.5mm_P0.5mm_LayoutBorder3x4y",
     "ST LSM6DSOXTR",
     {"1": "GND", "2": "GND", "3": "GND", "4": "NC", "5": "+3V3", "6": "GND", "7": "GND", "8": "+3V3",
      "9": "NC", "10": "NC", "11": "NC", "12": "+3V3", "13": "SCL", "14": "SDA"},
     pcb=(60.0, 33.0, 0, "F"))
cap("C23", "100nF", "+3V3", "GND", "U4.5")
cap("C24", "100nF", "+3V3", "GND", "U4.8")
part("U5", "Sensor_Magnetic:LIS3MDL", "LIS3MDL", "Package_LGA:LGA-12_2x2mm_P0.5mm", "ST LIS3MDLTR",
     {"1": "SCL", "2": "GND", "3": "GND", "4": "MAG_C1", "5": "+3V3", "6": "+3V3", "7": "NC", "8": "NC",
      "9": "GND", "10": "+3V3", "11": "SDA", "12": "GND"},
     pcb=(64.5, 33.0, 0, "F"))
cap("C25", "100nF", "MAG_C1", "GND", "U5.4")
cap("C26", "1uF", "+3V3", "GND", "U5.5")
# At the bottom edge, by a vent in the case, away from every warm part.
part("U6", "Sensor_Humidity:SHT4x", "SHT40", "Sensor_Humidity:Sensirion_DFN-4_1.5x1.5mm_P0.8mm_SHT4x_NoCentralPad",
     "Sensirion SHT40-AD1B-R3", {"1": "SDA", "2": "SCL", "3": "+3V3", "4": "GND"},
     pcb=(63.5, 45.3, 0, "F"), label=("SHT40", "W"))
cap("C27", "100nF", "+3V3", "GND", "U6.3")
# Barometer beside it: altitude, the weather's trend. SA0 low: 0x5C; CS
# high: I2C.
part("U14", "Sensor_Pressure:LPS22DF", "LPS22HB", "Package_LGA:ST_HLGA-10_2x2mm_P0.5mm_LayoutBorder3x2y",
     "ST LPS22HBTR (LPS22DF and LPS22HH fit the same pads)",
     {"1": "+3V3", "2": "SCL", "3": "GND", "4": "SDA", "5": "GND", "6": "+3V3", "7": "NC", "8": "GND",
      "9": "GND", "10": "+3V3"},
     pcb=(67.2, 45.0, 0, "F"), label=("BARO", "N"))
cap("C44", "100nF", "+3V3", "GND", "U14.10")
# A0..A2 low: 0x20, as firmware 07.10.26.2 looks for. INT to IO4 (an RTC
# pin) for a later wake-on-button.
part("U7", "Interface_Expansion:PCF8574TS", "PCF8574TS", "Package_SO:SSOP-20_4.4x6.5mm_P0.65mm", "NXP PCF8574TS/3",
     {"1": "PCF_INT", "2": "SCL", "3": "NC", "4": "SDA", "5": "+3V3", "6": "GND", "7": "GND", "8": "NC",
      "9": "GND", "10": "BTN_A", "11": "BTN_B", "12": "BTN_C", "13": "NC", "14": "NC", "15": "GND",
      "16": "NC", "17": "NC", "18": "NC", "19": "NC", "20": "NC"},
     pcb=(73.0, 43.3, 0, "F"))
cap("C28", "100nF", "+3V3", "GND", "U7.5")
res("R18", "10k", "+3V3", "PCF_INT", "U7.1")
res("R19", "4.7k", "+3V3", "SDA", "U1.39")
res("R20", "4.7k", "+3V3", "SCL", "U1.40")
part("J4", "Connector_Generic:Conn_01x04", "Qwiic", JST4, "JST SM04B-SRSS-TB",
     {"1": "GND", "2": "+3V3", "3": "SDA", "4": "SCL"}, pcb=(80.7, 29.0, 90, "F"), label=("QWIIC", "W"))
part("J5", "Connector_Generic:Conn_01x04", "Buttons A B C", JST4, "JST SM04B-SRSS-TB",
     {"1": "GND", "2": "BTN_A", "3": "BTN_B", "4": "BTN_C"}, pcb=(80.7, 43.5, 90, "F"),
     label=("BTN ABC", "N"))

# ====================================================================== lightning
group("Lightning sensor AS3935")
# I2C (SI high), address 0x03 (ADD0, ADD1 high), its regulator off (EN_VREG
# low, VREG on VDD; 3.3 V is in its 2.4-3.6 V), datasheet figure 11: 1 uF
# on VDD, 10 uF on ACG. CS held high, SPI unused. The antenna: Coilcraft's
# MA5532-AE (100 uH) with 910 pF C0G and 10 k across it, tuned to 500 kHz
# by the chip's own capacitors (TUN_CAP, firmware); no copper under the
# coil on any layer, and 25 mm from the charger's inductor.
part("U15", "Sensor:AS3935", "AS3935", "Package_DFN_QFN:MLPQ-16-1EP_4x4mm_P0.65mm_EP2.8x2.8mm",
     "Sciosense AS3935-BQFT",
     {"1": "LS_ACG", "2": "LS_INN", "3": "LS_INP", "4": "GND", "5": "+3V3", "6": "+3V3", "7": "GND",
      "8": "LS_CS", "9": "+3V3", "10": "LIGHT_IRQ", "11": "SCL", "12": "NC", "13": "SDA", "15": "+3V3",
      "16": "+3V3", "17": "GND"},
     pcb=(51.0, 27.6, 0, "F"), label=("AS3935", "E"))
cap("C45", "1uF", "+3V3", "GND", "U15.5")
cap("C46", "10uF", "LS_ACG", "GND", "U15.1", "0603")
res("R30", "10k", "+3V3", "LS_CS", "U15.8")
part("L3", "Device:L", "100uH", "GLYPH:Coilcraft_MA5532-AE", "Coilcraft MA5532-AED",
     {"1": "LS_INP", "2": "LS_INN"}, pcb=(51.0, 20.7, 0, "F"), label=("LIGHTNING", "S"))
cap("C47", "910pF", "LS_INP", "LS_INN", "U15.3")
res("R31", "10k", "LS_INP", "LS_INN", "U15.2")

# ====================================================================== carbon monoxide
group("CO sensor MiCS-5524")
# In the bottom left corner, by a vent, far from the SHT40, the barometer
# and the IMU it would warm. Heater: 74 ohm at 2.4 V, so 27 ohm from 3.3 V
# (32 mA, 76 mW), switched low side by IO21 (pulled off at reset). Sensor:
# Rs from 3.3 V over a 47 k load into IO9 (ADC1), filtered by 100 nF.
part("U16", "Sensor_Gas:MiCS-5524", "MiCS-5524", "Sensor:Sensortech_MiCS_5x7mm_P1.25mm",
     "SGX Sensortech MiCS-5524",
     {"C": "CO_RH1", "F": "CO_RH2", "G": "+3V3", "D": "CO_ADC", "A": "NC", "B": "NC", "E": "NC",
      "H": "NC", "J": "NC", "K": "NC"},
     pcb=(5.2, 43.0, 0, "F"), label=("CO", "E"))
res("R26", "27R", "+3V3", "CO_RH1", "U16.C", "0603")
part("Q2", "Transistor_FET:Si1308EDL", "Si1308EDL", "Package_TO_SOT_SMD:SOT-323_SC-70", "Vishay Si1308EDL-T1-GE3",
     {"1": "CO_HEAT", "2": "GND", "3": "CO_RH2"}, near="U16.F")
res("R27", "100k", "CO_HEAT", "GND", "Q2.1")
res("R28", "47k", "CO_ADC", "GND", "U16.D")
cap("C48", "100nF", "CO_ADC", "GND", "U16.D")

# ====================================================================== microSD
group("microSD")
part("J2", "Connector:Micro_SD_Card_Det_Hirose_DM3AT", "microSD", "Connector_Card:microSD_HC_Hirose_DM3AT-SF-PEJM5",
     "Hirose DM3AT-SF-PEJM5",
     {"1": "SD_DAT2", "2": "SD_CS", "3": "SPI_MOSI", "4": "+3V3", "5": "SPI_SCK", "6": "GND", "7": "SD_MISO",
      "8": "SD_DAT1", "9": "NC", "10": "NC", "11": "GND"},
     # On the left edge under the USB-C, the card going in from the side.
     pcb=(8.7, 25.8, 270, "F"), label=("microSD", "E", 90))
cap("C29", "100nF", "+3V3", "GND", "J2.4")
cap("C30", "10uF", "+3V3", "GND", "J2.4", "0603")
res("R21", "10k", "+3V3", "SD_DAT1", "J2.8")
res("R22", "10k", "+3V3", "SD_DAT2", "J2.1")
res("R23", "10k", "+3V3", "SD_CS", "J2.2")

# ====================================================================== e-paper
group("E-paper")
# The LilyGO's connector and pin order (a 0.5 mm, 24-pin, back-flip, top
# contact FPC) for the panel it ships with, the 2.13" 250x122 GDEY0213B74
# (DEPG0213BN): no power at all while it shows a page. BS1 low for 4-wire
# SPI, and its boost circuit for the panel's gate voltages (68 uH, 0.47 ohm
# sense, three MBR0530).
EPD = {"1": "EPD_VCOM", "2": "EPD_PREVGL", "3": "EPD_VSL", "4": "EPD_PREVGH", "5": "EPD_VSH", "6": "EPD_VPP",
       "7": "EPD_VDD", "8": "GND", "9": "+3V3", "10": "+3V3", "11": "SPI_MOSI", "12": "SPI_SCK", "13": "EPD_CS",
       "14": "EPD_DC", "15": "EPD_RST", "16": "EPD_BUSY", "17": "GND", "18": "NC", "19": "NC", "20": "EPD_VGH",
       "21": "EPD_VGL", "22": "EPD_RESE", "23": "EPD_GDR", "24": "NC", "MP": "GND"}
part("J3", "Connector_Generic_MountingPin:Conn_01x24_MountingPin", "E-paper 24P",
     "Connector_FFC-FPC:Jushuo_AFC07-S24FCA-00_1x24-1MP_P0.50_Horizontal",
     "0.5 mm 24P back-flip FPC, top contact (as the LilyGO's)", EPD,
     # Its mouth turned to the middle of the board, the panel's cable coming
     # in over the board; its pins to the bottom edge, with room behind them.
     pcb=(42.5, 42.75, 180, "F"), label=('E-PAPER 2.13"', "S"))
part("Q1", "Transistor_FET:Si1308EDL", "Si1308EDL", "Package_TO_SOT_SMD:SOT-323_SC-70", "Vishay Si1308EDL-T1-GE3",
     {"1": "EPD_GDR", "2": "EPD_RESE", "3": "EPD_SW"}, near="J3.23")
part("L1", "Device:L", "68uH", "Inductor_SMD:L_Cenker_CKCS3012", "Sunlord SWPA3012S680MT",
     {"1": "+3V3", "2": "EPD_SW"}, near="Q1.3")
res("R24", "0.47R", "EPD_RESE", "GND", "Q1.2", "0603")
res("R25", "10k", "EPD_GDR", "GND", "Q1.1")
part("D3", "Diode:MBR0530", "MBR0530", "Diode_SMD:D_SOD-123", "onsemi MBR0530T1G",
     {"1": "EPD_PREVGH", "2": "EPD_SW"}, near="J3.4")
part("D4", "Diode:MBR0530", "MBR0530", "Diode_SMD:D_SOD-123", "onsemi MBR0530T1G",
     {"1": "EPD_X", "2": "EPD_PREVGL"}, near="J3.2")
part("D5", "Diode:MBR0530", "MBR0530", "Diode_SMD:D_SOD-123", "onsemi MBR0530T1G",
     {"1": "GND", "2": "EPD_X"}, near="D4.1")
cap("C31", "4.7uF", "EPD_SW", "EPD_X", "D4.1", "0805")
for i, (net, pin) in enumerate((("EPD_VCOM", "1"), ("EPD_PREVGL", "2"), ("EPD_VSL", "3"), ("EPD_PREVGH", "4"),
                                ("EPD_VSH", "5"), ("EPD_VPP", "6"), ("EPD_VDD", "7"), ("EPD_VGH", "20"),
                                ("EPD_VGL", "21"))):
    cap("C%d" % (32 + i), "1uF", net, "GND", "J3." + pin)
cap("C41", "1uF", "+3V3", "GND", "J3.9")
cap("C42", "10uF", "+3V3", "GND", "L1.1", "0603")

# ====================================================================== expansion
group("GPIO header, mounting")
# Surface mount: nothing comes through to the holder underneath.
part("J7", "Connector_Generic:Conn_02x04_Odd_Even", "GPIO", "Connector_PinHeader_2.54mm:PinHeader_2x04_P2.54mm_Vertical_SMD",
     "2.54 mm 2x4 SMD pin header",
     {"1": "+3V3", "2": "GND", "3": "IO12", "4": "IO17", "5": "IO18", "6": "IO36", "7": "IO38", "8": "IO42"},
     pcb=(42.0, 29.5, 0, "F"), label=("GPIO", "N"))
# Three M2 holes where nothing is under the board; the SMA jack's nut
# holds the fourth corner to the case.
for ref, x, y in (("H1", 2.6, 2.6), ("H2", 81.6, 21.6), ("H3", 20.6, 20.9)):
    part(ref, "Mechanical:MountingHole", "M2", "MountingHole:MountingHole_2.2mm_M2", "", {}, pcb=(x, y, 0, "F"))

# Words on the silkscreen besides the parts' names: (text, x, y, size, side).
WORDS = [
    ("9-AXIS IMU", 62.25, 30.6, 0.9, "F"),
    ("1=3V3", 42.0, 36.0, 0.7, "F"),
    ("GLYPH v2", 42.0, 12.0, 3.0, "B"),
    ("18650 underneath, + at the USB-C end", 42.0, 20.0, 1.0, "B"),
]

# Nets that only passive pins feed, from outside the sheet or through a
# resistor: a PWR_FLAG tells the electrical check they are supplies.
POWER_FLAGS = ["GND", "VBUS", "BAT", "SYS_ON", "CH_VDD"]

# Net classes (patterns on the schematic's net names). RF: a 0.35 mm line
# with 0.25 mm to the ground pour beside it, over layer 2's ground 0.21 mm
# below (JLCPCB's JLC04161H-7628): about 50 ohm.
NET_CLASSES = {
    # Power: as wide as fits between the BQ25895's 0.5 mm pins (2 A comes
    # through two pins each for SW, SYS and BAT).
    "Power": dict(track=0.45, clearance=0.127, via=(0.8, 0.4),
                  nets=["/VBUS", "/BQ_PMID", "/BQ_SW", "/SYS", "/SYS_ON", "/BAT"]),
    "Supply": dict(track=0.3, clearance=0.15, via=(0.6, 0.3), nets=["/+3V3", "/VCC_RF"]),
    "RF": dict(track=0.35, clearance=0.25, via=(0.6, 0.3), nets=["/RF_ANT"]),
}
