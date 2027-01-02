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
   Launch online and reopen after the 1.3.2 update downloads. Check for firmware 02.01.27.12.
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

Tap the conversation title to choose a recipient. The + button inserts a draft for review. Use the same region, LongFast and frequency slot. Start with a short public test.

- **Public** reaches the open channel. Other nodes may forward it.
- **One person** sends to one node. Verify its full ID and exchange NodeInfo first.
- **Meshtastic group** shares one named Meshtastic channel. Keep the link and QR secret.
- **My team** is for GLYPH devices with the same team settings.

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

### On GLYPH · Field

Open Field (Teren) in the main menu. Press C to advance, B to act and A to exit. To review results on Android, open Settings → Safety.

- Check runs on entry. It checks battery, GPS, LoRa readiness, accelerometer presence and a temporary SD file. B repeats the check.
- Team test sends RADIO TEST without coordinates only when you press B. Allow up to 60 seconds for an ACK from a GLYPH teammate.
- Radio pin is optional. Your own position at a team or direct radio ACK stays in RAM for up to 24 h. A later ACK without a usable fix removes the previous pin. Coverage can change.
- Fall check is off by default. While awake, an impact followed by about 15 seconds of stillness can show a local prompt. B dismisses it. This experimental feature can miss falls and trigger false prompts. It never initiates SOS. The separate safety timer can.
- Return compares minutes until sunset and available battery estimates to elapsed recording time plus 30 minutes. It warns once per recording, including when already at reserve. The [solar estimate](https://gml.noaa.gov/grad/solcalc/solareqns.PDF) needs a current GNSS fix and time. Terrain and weather can shorten daylight. Return time can differ greatly from time spent on the way out.
- Save Car, Shelter or Exit with B at a valid fix. Press B twice to erase an existing pin. Distance and bearing are straight-line estimates. The pins are visible on the map when in frame.

### Field tools

### Android and e-paper

Without a Bluetooth link, Home opens offline guides, map downloads and saved tracks. Settings → Safety starts with the medical card on compatible devices. The app reads back the card after saving, and keeps edits visible when verification fails. Open Medical ID on GLYPH to inspect the saved text.

### Rescue on GLYPH

Open **Rescue** (Romanian menu **Salvare**) between Safety and Medical. A goes back, B opens or confirms, C moves to the next item. No phone, SD card or internet needed after installation. Android has an offline button guide in Settings → Safety → Expedition → Rescue on GLYPH.

- **Find Me**. Press B and read the privacy warning. B again starts up to six public Meshtastic broadcasts over 30 minutes. Press B on the active Find Me row to stop. After up to 20 seconds the first attempt includes the latest reliable GPS with UTC and battery, or NO GPS FIX. Later attempts are spaced at five-minute marks. No medical details are sent. Anyone monitoring the public channel may read or forward the location. A compatible nearby radio is required. TX counts local transmissions, never delivery. Radio limits, busy channels and missing fixes can affect results. Stealth, SOS, simulation and firmware updates block or stop Find Me. No emergency service is called.
- **Rescue Mode**. Press B twice for Eco GPS and LoRa listening. Standby starts after 45 seconds of eligible inactivity. Motion, USB, recording, alerts and a connected phone can keep GLYPH awake. Fall sensing pauses during standby. Leave Stealth first. Repeat to restore the previous mode.
- **Last Seen**. B twice starts a local rolling history. Stores up to 12 reliable GPS fixes, at least one minute apart, in RAM. Anyone with the device can open the history. Press C to browse older samples. B twice inside history stops and erases it. A reboot also clears it. This is separate from route recording, Black Box and the standby fix.
- **Medical ID** (Medical Passport). Press C for English, Romanian, French, German, Spanish and Italian labels. Your text stays as entered. B opens the fields, C selects the next field, B edits. Use A/C to browse character groups and actions, B to pick a group then a character. A from the first group reaches CANCEL. Select SAVE and confirm with B. Saved details appear on controlled low-battery shutdown and optionally in standby. Anyone with the device can view or edit the fields.

### Standby and updates

![Medical ID simulation with fictional data](images/standby-medical.png)

Save the medical card in Settings → Safety → Medical card. Enable **Show in standby**, then **Include last GPS**. With both initially off, press C then B on GLYPH's Medical screen for the combined card. Read the prompt if a mode is already active. The last reliable fix from this boot includes a UTC timestamp, estimated accuracy and altitude when available. It may be old. GPS at low-battery shutdown is a separate setting.

The standard e-paper screen captures battery, case temperature and humidity, GPS fix status, SD detection and unread count once on entering standby. These are device readings, not vital signs. Press any button to wake. A reading page stays open. Settings → Safety → Medical card → Show in standby overrides both screens and exposes your card to anyone nearby. Low-battery shutdown still displays a completed card.

Start in Settings → Device → Firmware on a 2.4 GHz network with internet. Once downloading, GLYPH uses Wi-Fi directly. Keep the hotspot running if you use one. Bluetooth shows progress and allows cancellation. Reconnect after restart to check the version. GLYPH does not save the password or schedule unattended installs. Update while idle. The new firmware stops an update for low battery off charge, active safety timers, SOS, impact alerts, track recording or file transfers.



- In Files → Tracks, Backtrack follows recorded points in reverse. Check for gaps before relying on a trail.
- Settings → Safety → Field tools has three optional switches. Auto reserve moves from Normal to Eco after one minute at 20% or less while discharging outside SOS. Switch back manually. The battery estimate to 20% needs at least 30 minutes and a four-point drop in the same mode.
- Last GPS on e-ink can show coordinates and UTC at controlled low-battery shutdown. Sudden power loss cannot refresh the panel.
- The climate log writes climate.csv on the card about every five minutes during active use. View Trends in Files → SD card. A dew point spread of 2 °C or less is a rough warning based on air inside the case. It cannot detect water on a surface.

## Recording a track

Press **A + B** on GLYPH, or use **Settings › Device › On GLYPH** in the app. GLYPH records your track to the memory card as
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

Change the mode in **Settings › Device › Team and power** or on the device. Eco keeps the connection while awake. Standby can suspend Bluetooth. Stealth stops LoRa and live GNSS readings. Bluetooth may remain connected.

## Updates

- **The app** updates itself: a new version downloads in the background and starts the next time
  you open the app.
- **GLYPH** updates over Wi-Fi: **Settings › Device › Firmware › Update over Wi-Fi**. It checks every update
  before switching to it, and keeps the old firmware if something goes wrong.

## Troubleshooting

| Problem | Try this |
|---|---|
| The app does not find GLYPH | Bluetooth on, the *Nearby devices* permission allowed, and GLYPH in **Normal** mode. Tap the logo again |
| Pairing fails | **Settings › Device › Security › Forget paired phones** on the app side, remove GLYPH from Android's Bluetooth settings, and pair again |
| *GLYPH is not plugged in* when installing | Use a cable that carries data: many USB-C cables only charge |
| Status shows **NO** and a module name | That module does not answer: check its Qwiic plug, then run the [diagnostic](../diagnostic/README.md) |
| No progress after starting an update | Check 2.4 GHz and internet access, keep GLYPH powered and reconnect to verify the version. Firmware 02.01.27.12 shows subsequent Wi-Fi updates on e-paper. |
| GLYPH cannot update over Wi-Fi | The app tells you if its firmware is too old: install once over USB-C |
| No detailed map without signal | Only saved or already viewed places are offline. Save the area or the route before you go |

Still stuck? [Open an issue](https://github.com/Mqr1oo/GLYPH/issues).

## Offline maps on e-paper

Download [Europe](https://github.com/Mqr1oo/GLYPH/releases/download/field-02.01.27.4/GLYPH-Europe.zip) and [Romania streets](https://github.com/Mqr1oo/GLYPH/releases/download/field-02.01.27.4/GLYPH-Romania.zip). Merge both GLYPH folders at the FAT32 card root with 1 GB free. Press B in Map for 200M and 1KM streets without names, 5KM and 20KM main roads and relief, or EUROPE, POLITICAL and CITIES. W and H mark reported water points and huts. Access and water quality are unverified. GEBCO 2025 via GMT, Natural Earth and [(c) OpenStreetMap contributors](https://www.openstreetmap.org/copyright), ODbL 1.0 for OSM data.

In Compass press C, rotate flat clockwise once, press B, then point the top to known north and press B. In Settings > Safety > Medical card enable Show in standby to leave your details visible while idle.

### Field tools in 02.01.27.12

- Field > RADIO PIN enables a temporary map pin at your own position when an acknowledgement arrives. Open Settings > Safety > Last ACK on map. Coverage can change.
- Load a KML on GLYPH to check readability of European GLA cells along the cached route. Field > CHECK repeats the test. Independent GLR streets are outside its scope.
- Field > RETURN estimates minutes to 20% minus elapsed recording time and 30 minutes. Consumption and return time may vary.
- SOS > RO / EN message prepares a bilingual draft. Confirm the recipient, position and UTC time before sending in Messages.
- SOS > Practice simulates an alert on the phone without transmitting. Physical SOS controls and real timers remain live.

### Political map and English guides

Choose Political directly after Map on GLYPH. Countries and Europe are built into firmware. Without a local fix or European KML, PREVIEW centers on Romania without a GPS marker. Press B for Cities from /GLYPH/POL2.GLP.

Files > Books has 24 searchable English emergency guides. Extract [English guides only](https://github.com/Mqr1oo/GLYPH/releases/download/field-02.01.27.12/GLYPH-Guides-EN.zip) to the card root. Look for /books/01 EN First aid.txt. Existing Romanian titles can be moved to your computer. Up to 47 book files are listed. These summaries have sources and have not undergone independent clinical review.

### Expedition instruments

Merge [GLYPH-Field-EN.zip](https://github.com/Mqr1oo/GLYPH/releases/download/field-02.01.27.12/GLYPH-Field-EN.zip) into the microSD root. Keep both GLYPH/ and books/. Includes 17,761 Romanian resource points from [OpenStreetMap contributors](https://www.openstreetmap.org/copyright) via Geofabrik (ODbL) and 24 English emergency guides with sources. Availability, access and water quality are unverified.

- On GLYPH press C in Field to reach Resources, Terrain, experimental DR, Environment, Black Box, Battery and Route. Terrain needs the Europe atlas. Motion estimates are isolated from real GPS and SOS. Never navigate by DR.
- Settings > Safety > Field instruments includes Guardian, radio history, phone GPS via the local browser page, environmental limits and battery estimates. No automatic phone location sharing.
- The rescue screen shows elapsed time and battery. An ACK is not evidence that responders are coming. Test hardware before departure.
