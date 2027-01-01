# 📖 GLYPH user guide

Everything you need to get from the box to the trail.

- [First start](#first-start)
- [The device](#the-device)
- [Messages](#messages)
- [Routes and maps](#routes-and-maps)
- [Recording a track](#recording-a-track)
- [SOS](#sos)
- [Battery and power modes](#battery-and-power-modes)
- [Updates](#updates)
- [Troubleshooting](#troubleshooting)

---

## First start

1. **Install the app**: download `GLYPH-x.y.z.apk` from
   [Releases](https://github.com/Mqr1oo/GLYPH/releases/latest) and open it on your Android phone.
   Launch online and reopen after the 1.3.2 update downloads. Check for firmware 02.01.27.2.
2. **Install the firmware**: the app opens on the *Install firmware* screen. Plug GLYPH into the
   phone with a USB-C data cable and tap
   **Install**. GLYPH restarts after about a minute.
3. **Set it up**: unplug GLYPH and tap the GLYPH logo at the top of the app. Android asks for a
   **6-digit code**: type the one shown on GLYPH's screen. A new GLYPH then asks, in the app, for a
   name, language, radio band and time zone.
4. **Take the tour**: a short guide points at every part of the app. You can replay it from
   **Settings › App › Show me around again**.

## The device

GLYPH has three buttons, **A**, **B** and **C**. The menus:

| Menu | What it shows |
|---|---|
| **Tactical map** | Your live track, distance and heading, and the route sent from the app. **FIT** shows the whole route, **ZOOM** about 20 m around you |
| **Messenger** | The conversation, in the selected channel |
| **Sensors** | Time, date, position, altitude, satellites, temperature, humidity |
| **Team radar** | Up to 5 teammates and how far away they are |
| **Books** | Novels sent from the app. **C** turns the page, **A** goes back, **B** returns to the list |
| **Settings** | Power mode, language and time zone |

**Shortcuts** (press together):

| Buttons | Action |
|---|---|
| **A + B** | Start or stop recording your track |
| **B + C** | SOS |
| **A + C** | Deep sleep. GLYPH wakes when it is moved or a button is pressed |

## Messages

Use the same region, LongFast and frequency slot. Start with a short public test.

- **Public** reaches the open channel. Other nodes may forward it.
- **Private** sends to one node. Verify its full ID and exchange NodeInfo first.
- **Group** shares one named Meshtastic channel. Keep the link and QR secret.
- **Team** is for GLYPH devices with the same team settings.

A radio ACK does not prove that a person read the message. SOS can reach public radio even when a private conversation is open. Check the recipients before sending. Radio SOS does not contact emergency services.

## Routes and maps

**Plan a route** in the **Map** tab: tap the pencil, choose **Auto route**, type where you start
and where you are going, and pick on foot, by bike or by car. Or choose **Draw** and tap the map.

**Send it to GLYPH**:

- **Send to GLYPH** puts the route in GLYPH's own memory. It is shown on the map right away and stays
  there after sleep, a restart or an update.
- The small **card** button saves it to the memory card only, for later.

**Maps without signal**: the detailed map needs internet the first time you look at a place.
Before you go:

- **Save area** (the map button on the right) keeps what is on the screen.
- **Save for this route** (next to Send to GLYPH) keeps a 2 km band along your route.

Without signal you still see every saved place in detail, and a world map with towns, forests and
borders everywhere else. Saved areas can be deleted in **Settings › App**.

### On the e-paper display

Open [the map converter](https://mqr1oo.github.io/GLYPH_/flasher/map.html) or open source/flasher/map.html locally. Select a small WGS84 GeoJSON export with highway or waterway properties on LineString or MultiLineString features. Copy map.glc (16 KiB maximum) to the card root before boot. This layer is independent of the phone’s map cache.

North is up. Thin solid lines are roads, short dashes are paths and long dashes are waterways. SD indicates visible map lines. B changes zoom. FIT can show the whole area. Use 1KM or 200M to center on your position. X with NO GPS marks a previous fix with age in minutes. C opens the route list. Use B to select a KML, then C and B to select RETURN or FORWARD. No routing around hazards is performed. A+B records a track. The screen keeps up to 350 recent points while recording. Use a card to save KML.

### Field tools

- In Files → Tracks, Backtrack follows recorded points in reverse. Check for gaps before relying on a trail.
- Settings → Field tools has three optional switches. Auto reserve moves from Normal to Eco after one minute at 20% or less while discharging outside SOS. Switch back manually. The battery estimate to 20% needs at least 30 minutes and a four-point drop in the same mode.
- Last GPS on e-ink can show coordinates and UTC at controlled low-battery shutdown. Sudden power loss cannot refresh the panel.
- The climate log writes climate.csv on the card about every five minutes during active use. View Trends in Files → SD card. A dew point spread of 2 °C or less is a rough warning based on air inside the case. It cannot detect water on a surface.

## Recording a track

Press **A + B** on GLYPH, or use **Settings › On GLYPH** in the app. GLYPH records your track to the memory card as
**KML**, and the app draws it live while it is connected. Tracks are in the **Files** tab, where you
can export them. KML files open in Google Earth and most map apps.

## SOS

Hold **B + C** on GLYPH or tap **SOS** and then **Broadcast SOS** in the app. Check the recipients and confirm on the device that transmission has started. A current GPS fix is needed to include coordinates. Without one, GLYPH reports that it has no GPS fix.

**To stop it**, press any button on GLYPH, or stop it from the app.

> ⚠️ GLYPH is not a certified emergency beacon. In a real emergency, also use every other way you
> have to call for help.

## Battery and power modes

| Mode | Bluetooth | GPS | LoRa | Battery* |
|---|---|---|---|---|
| **Normal** | On | Full power | On | ~32 h |
| **Eco** | On while awake | Power save | On | Retest needed |
| **Stealth** | On while awake | No live updates | Off | Retest needed |
| **Deep sleep** (A + C) | Off | Off | Off | ~70 days |

<sub>* Historical estimates for a 3400 mAh 18650 cell. Current firmware has not been endurance tested.</sub>

Change the mode in **Settings › Team and power** or on the device. Eco keeps the connection while awake. Standby can suspend Bluetooth. Stealth stops LoRa and live GNSS readings. Bluetooth may remain connected.

## Updates

- **The app** updates itself: a new version downloads in the background and starts the next time
  you open the app.
- **GLYPH** updates over Wi-Fi: **Settings › Firmware › Update over Wi-Fi**. It checks every update
  before switching to it, and keeps the old firmware if something goes wrong.

## Troubleshooting

| Problem | Try this |
|---|---|
| The app does not find GLYPH | Bluetooth on, the *Nearby devices* permission allowed, and GLYPH in **Normal** mode. Tap the logo again |
| Pairing fails | **Settings › Security › Forget paired phones** on the app side, remove GLYPH from Android's Bluetooth settings, and pair again |
| *GLYPH is not plugged in* when installing | Use a cable that carries data: many USB-C cables only charge |
| Status shows **NO** and a module name | That module does not answer: check its Qwiic plug, then run the [diagnostic](../diagnostic/README.md) |
| GLYPH cannot update over Wi-Fi | The app tells you if its firmware is too old: install once over USB-C |
| No detailed map without signal | Only saved or already viewed places are offline. Save the area or the route before you go |

Still stuck? [Open an issue](https://github.com/Mqr1oo/GLYPH/issues).
