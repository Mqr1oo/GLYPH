"""GLYPH carrier board, v1: the one description both the schematic and the
board are made from (make_schematic.py, make_pcb.py).

What it is: one board under the LilyGO T3-S3 E-Paper that carries what
GLYPH has as Qwiic modules today, so the build needs one cable instead of
five and four modules:

  - GNSS        u-blox SAM-M10Q (the SparkFun board's SAM-M8Q, newer), I2C 0x42
  - IMU         ST LSM6DSOX accelerometer + gyro, I2C 0x6A
  - compass     ST LIS3MDL magnetometer, I2C 0x1C
  - climate     Sensirion SHT40 temperature + humidity, I2C 0x44
  - buttons     A, B, C on an NXP PCF8574T port expander, I2C 0x20
                (replaces the Arduino Modulino Buttons; firmware reads it)
  - power       18650 holder underneath, an on/off switch, and the battery
                lead to the LilyGO (which charges it)

The LilyGO connects through its Qwiic port (3.3 V, GND, SDA 43, SCL 44)
and its battery connector. A second Qwiic port is for anything added later.

Each part: reference, symbol, value, footprint, manufacturer part,
schematic position (mm, A3), board position (mm from the board's top left,
rotation, side) and, per pin number, the net ('NC' for an unused pin).
"""

BOARD_W, BOARD_H = 86.0, 48.0

PARTS = [
    # ---------------------------------------------------------------- GNSS
    # SAM-M10Q: u-blox's successor to the SAM-M8Q, same 15.5 mm package and
    # pads, about half the price and half the current. V_BCKP on 3.3 V: no
    # backup cell, so a fix after a power-off is a cold start.
    dict(ref="U1", sym="RF_GPS:SAM-M8Q", value="SAM-M10Q", fp="RF_GPS:ublox_SAM-M8Q",
         mpn="u-blox SAM-M10Q-00B", sch=(60, 70), pcb=(15.0, 12.5, 0, "F"),
         pins={"1": "GND", "2": "+3V3", "3": "+3V3", "4": "GND", "5": "GND", "6": "GND",
               "7": "NC", "8": "NC", "9": "SDA", "10": "GND", "11": "GND", "12": "SCL",
               "13": "NC", "14": "NC", "15": "GND", "16": "GND", "17": "+3V3", "18": "NC",
               "19": "NC", "20": "GND"}),
    dict(ref="C2", sym="Device:C", value="100nF", fp="Capacitor_SMD:C_0603_1608Metric",
         mpn="CL10B104KB8NNNC", sch=(40, 50), pcb=(18.5, 2.0, 0, "F"),
         pins={"1": "+3V3", "2": "GND"}),

    # ---------------------------------------------------------------- IMU
    # LSM6DSOX, pin for pin the LSM6DSL (the symbol used). SA0 low: 0x6A,
    # as the Adafruit board the firmware was written for.
    dict(ref="U2", sym="Sensor_Motion:LSM6DSL", value="LSM6DSOX",
         fp="Package_LGA:LGA-14_3x2.5mm_P0.5mm_LayoutBorder3x4y",
         mpn="ST LSM6DSOXTR", sch=(140, 70), pcb=(34.0, 16.5, 0, "F"),
         pins={"1": "GND", "2": "GND", "3": "GND", "4": "NC", "5": "+3V3", "6": "GND",
               "7": "GND", "8": "+3V3", "9": "NC", "10": "NC", "11": "NC", "12": "+3V3",
               "13": "SCL", "14": "SDA"}),
    dict(ref="C3", sym="Device:C", value="100nF", fp="Capacitor_SMD:C_0603_1608Metric",
         mpn="CL10B104KB8NNNC", sch=(120, 45), pcb=(31.0, 13.0, 90, "F"),
         pins={"1": "+3V3", "2": "GND"}),
    dict(ref="C4", sym="Device:C", value="100nF", fp="Capacitor_SMD:C_0603_1608Metric",
         mpn="CL10B104KB8NNNC", sch=(128, 45), pcb=(37.0, 13.0, 90, "F"),
         pins={"1": "+3V3", "2": "GND"}),

    # ---------------------------------------------------------------- compass
    # SA1 low: 0x1C. C1 wants 100 nF to ground (its internal regulator).
    dict(ref="U3", sym="Sensor_Magnetic:LIS3MDL", value="LIS3MDL", fp="Package_LGA:LGA-12_2x2mm_P0.5mm",
         mpn="ST LIS3MDLTR", sch=(140, 125), pcb=(43.0, 16.5, 0, "F"),
         pins={"1": "SCL", "2": "GND", "3": "GND", "4": "MAG_C1", "5": "+3V3", "6": "+3V3",
               "7": "NC", "8": "NC", "9": "GND", "10": "+3V3", "11": "SDA", "12": "GND"}),
    dict(ref="C5", sym="Device:C", value="100nF", fp="Capacitor_SMD:C_0603_1608Metric",
         mpn="CL10B104KB8NNNC", sch=(165, 135), pcb=(43.0, 20.5, 0, "F"),
         pins={"1": "MAG_C1", "2": "GND"}),
    dict(ref="C6", sym="Device:C", value="1uF", fp="Capacitor_SMD:C_0603_1608Metric",
         mpn="CL10A105KB8NNNC", sch=(120, 100), pcb=(46.0, 13.0, 90, "F"),
         pins={"1": "+3V3", "2": "GND"}),

    # ---------------------------------------------------------------- climate
    # At the board's edge, away from the chips that warm up.
    dict(ref="U4", sym="Sensor_Humidity:SHT4x", value="SHT40",
         fp="Sensor_Humidity:Sensirion_DFN-4_1.5x1.5mm_P0.8mm_SHT4x_NoCentralPad",
         mpn="Sensirion SHT40-AD1B-R3", sch=(220, 70), pcb=(26.0, 44.5, 0, "F"),
         pins={"1": "SDA", "2": "SCL", "3": "+3V3", "4": "GND"}),
    dict(ref="C7", sym="Device:C", value="100nF", fp="Capacitor_SMD:C_0603_1608Metric",
         mpn="CL10B104KB8NNNC", sch=(235, 55), pcb=(29.5, 44.5, 90, "F"),
         pins={"1": "+3V3", "2": "GND"}),

    # ---------------------------------------------------------------- buttons
    # A0..A2 low: 0x20. The PCF8574's ports pull up weakly by themselves; a
    # pressed button reads 0. P3..P7 are spare.
    dict(ref="U5", sym="Interface_Expansion:PCF8574T", value="PCF8574T",
         fp="Package_SO:SOIC-16W_7.5x10.3mm_P1.27mm",
         mpn="NXP PCF8574T/3", sch=(220, 125), pcb=(58.0, 18.5, 0, "F"),
         pins={"1": "GND", "2": "GND", "3": "GND", "4": "BTN_A", "5": "BTN_B", "6": "BTN_C",
               "7": "NC", "8": "GND", "9": "NC", "10": "NC", "11": "NC", "12": "NC",
               "13": "NC", "14": "SCL", "15": "SDA", "16": "+3V3"}),
    dict(ref="C8", sym="Device:C", value="100nF", fp="Capacitor_SMD:C_0603_1608Metric",
         mpn="CL10B104KB8NNNC", sch=(240, 100), pcb=(65.5, 13.0, 90, "F"),
         pins={"1": "+3V3", "2": "GND"}),
    dict(ref="SW2", sym="Switch:SW_Push", value="A", fp="Button_Switch_SMD:SW_SPST_PTS645Sx43SMTR92",
         mpn="C&K PTS645SM43SMTR92", sch=(270, 115), pcb=(38.0, 40.0, 0, "F"),
         pins={"1": "BTN_A", "2": "GND"}),
    dict(ref="SW3", sym="Switch:SW_Push", value="B", fp="Button_Switch_SMD:SW_SPST_PTS645Sx43SMTR92",
         mpn="C&K PTS645SM43SMTR92", sch=(270, 130), pcb=(53.0, 40.0, 0, "F"),
         pins={"1": "BTN_B", "2": "GND"}),
    dict(ref="SW4", sym="Switch:SW_Push", value="C", fp="Button_Switch_SMD:SW_SPST_PTS645Sx43SMTR92",
         mpn="C&K PTS645SM43SMTR92", sch=(270, 145), pcb=(68.0, 40.0, 0, "F"),
         pins={"1": "BTN_C", "2": "GND"}),

    # ---------------------------------------------------------------- I2C + power in
    dict(ref="J1", sym="Connector_Generic:Conn_01x04", value="To LilyGO Qwiic",
         fp="Connector_JST:JST_SH_SM04B-SRSS-TB_1x04-1MP_P1.00mm_Horizontal",
         mpn="JST SM04B-SRSS-TB", sch=(60, 150), pcb=(36.0, 3.6, 180, "F"),
         pins={"1": "GND", "2": "+3V3", "3": "SDA", "4": "SCL"}),
    dict(ref="J2", sym="Connector_Generic:Conn_01x04", value="Qwiic (spare)",
         fp="Connector_JST:JST_SH_SM04B-SRSS-TB_1x04-1MP_P1.00mm_Horizontal",
         mpn="JST SM04B-SRSS-TB", sch=(60, 175), pcb=(48.0, 3.6, 180, "F"),
         pins={"1": "GND", "2": "+3V3", "3": "SDA", "4": "SCL"}),
    dict(ref="R1", sym="Device:R", value="4.7k", fp="Resistor_SMD:R_0603_1608Metric",
         mpn="0603WAF4701T5E", sch=(90, 150), pcb=(31.5, 8.5, 90, "F"),
         pins={"1": "+3V3", "2": "SDA"}),
    dict(ref="R2", sym="Device:R", value="4.7k", fp="Resistor_SMD:R_0603_1608Metric",
         mpn="0603WAF4701T5E", sch=(98, 150), pcb=(40.5, 8.5, 90, "F"),
         pins={"1": "+3V3", "2": "SCL"}),
    dict(ref="C1", sym="Device:C", value="10uF", fp="Capacitor_SMD:C_0805_2012Metric",
         mpn="CL21A106KAYNNNC", sch=(106, 165), pcb=(44.0, 8.5, 90, "F"),
         pins={"1": "+3V3", "2": "GND"}),

    # ---------------------------------------------------------------- battery
    dict(ref="BT1", sym="Device:Battery_Cell", value="18650", fp="Battery:BatteryHolder_MPD_BH-18650-PC",
         mpn="MPD BH-18650-PC", sch=(170, 170), pcb=(79.5, 30.0, 0, "B"),
         pins={"1": "VBAT", "2": "GND"}),
    dict(ref="SW1", sym="Switch:SW_SPDT", value="ON/OFF", fp="Button_Switch_SMD:SW_SPDT_PCM12",
         mpn="C&K PCM12SMTR", sch=(200, 160), pcb=(82.6, 12.0, 90, "F"),
         pins={"1": "VBAT_SW", "2": "VBAT", "3": "NC"}),
    dict(ref="J3", sym="Connector_Generic:Conn_01x02", value="Battery to LilyGO",
         fp="Connector_JST:JST_PH_S2B-PH-SM4-TB_1x02-1MP_P2.00mm_Horizontal",
         mpn="JST S2B-PH-SM4-TB", sch=(240, 165), pcb=(66.0, 5.3, 180, "F"),
         pins={"1": "VBAT_SW", "2": "GND"}),

    # ---------------------------------------------------------------- mounting
    dict(ref="H1", sym="Mechanical:MountingHole", value="M2.5", fp="MountingHole:MountingHole_2.7mm_M2.5",
         mpn="", sch=(300, 40), pcb=(3.5, 3.5, 0, "F"), pins={}),
    dict(ref="H2", sym="Mechanical:MountingHole", value="M2.5", fp="MountingHole:MountingHole_2.7mm_M2.5",
         mpn="", sch=(310, 40), pcb=(82.5, 3.5, 0, "F"), pins={}),
    dict(ref="H3", sym="Mechanical:MountingHole", value="M2.5", fp="MountingHole:MountingHole_2.7mm_M2.5",
         mpn="", sch=(320, 40), pcb=(3.5, 44.5, 0, "F"), pins={}),
    dict(ref="H4", sym="Mechanical:MountingHole", value="M2.5", fp="MountingHole:MountingHole_2.7mm_M2.5",
         mpn="", sch=(330, 40), pcb=(82.5, 44.5, 0, "F"), pins={}),
]

# Nets that only passive pins drive: a PWR_FLAG tells the checks they are
# power coming from outside (the LilyGO's 3.3 V, the cell).
POWER_FLAGS = [("+3V3", (330, 120)), ("GND", (345, 120)), ("VBAT", (360, 120))]

POWER_NETS = {"+3V3", "GND", "VBAT", "VBAT_SW"}
