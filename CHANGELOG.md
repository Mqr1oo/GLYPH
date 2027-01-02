# What's new in GLYPH

## Firmware 02.01.27.12 and Android 1.3.2 update

- GLYPH shows Wi-Fi update stages, progress and errors on e-paper. This starts with the next update after installing this build.
- The app distinguishes Bluetooth, Wi-Fi, server, flash and download stages. A repeated zero no longer keeps the phone waiting indefinitely.
- Protocol 3 confirms network receipt before starting and supports progress queries. The app preserves the older command format for previous versions.
- After stalled downloads the app tries the other release host first on the next attempt.

[Simulated e-paper update](docs/images/update.png)

## Firmware 02.01.27.11 and Android 1.3.2 update

- Home offers guides, maps and saved tracks while disconnected. Simplified messages, files, maps and settings. Medical ID is first in Safety.
- Rescue uses four icons and a fixed button legend. Medical ID uses one layout across the passport, standby and controlled shutdown, with location visibility controlled separately.
- Changed medical fields are read back before the app confirms a save. Team and power settings wait for device status.
- Wi-Fi checks both release hosts, prefers a version-specific file and leaves the device downloading during a pause in Bluetooth progress reports. New firmware distinguishes Wi-Fi stalls from network join failures.

[Disconnected Home](docs/images/app/home.png) · [Medical form](docs/images/app/medical-form.png) · [Rescue](docs/images/rescue.png)

## Firmware 02.01.27.10 and Android 1.3.2 update

### Rescue on GLYPH

Open **Rescue** (Romanian menu **Salvare**) between Safety and Medical. A goes back, B opens or confirms, C moves to the next item. No phone, SD card or internet needed after installation. Android has an offline button guide in Settings → Safety → Expedition → Rescue on GLYPH.

- **Find Me**. Press B and read the privacy warning. B again starts up to six public Meshtastic broadcasts over 30 minutes. Press B on the active Find Me row to stop. After up to 20 seconds the first attempt includes the latest reliable GPS with UTC and battery, or NO GPS FIX. Later attempts are spaced at five-minute marks. No medical details are sent. Anyone monitoring the public channel may read or forward the location. A compatible nearby radio is required. TX counts local transmissions, never delivery. Radio limits, busy channels and missing fixes can affect results. Stealth, SOS, simulation and firmware updates block or stop Find Me. No emergency service is called.
- **Rescue Mode**. Press B twice for Eco GPS and LoRa listening. Standby starts after 45 seconds of eligible inactivity. Motion, USB, recording, alerts and a connected phone can keep GLYPH awake. Fall sensing pauses during standby. Leave Stealth first. Repeat to restore the previous mode.
- **Last Seen**. B twice starts a local rolling history. Stores up to 12 reliable GPS fixes, at least one minute apart, in RAM. Anyone with the device can open the history. Press C to browse older samples. B twice inside history stops and erases it. A reboot also clears it. This is separate from route recording, Black Box and the standby fix.
- **Medical Passport**. Press C for English, Romanian, French, German, Spanish and Italian labels. Your text stays as entered. B opens the fields, C selects the next field, B edits. Use A/C to browse character groups and actions, B to pick a group then a character. A from the first group reaches CANCEL. Select SAVE and confirm with B. Saved details appear on controlled low-battery shutdown and optionally in standby. Anyone with the device can view or edit the fields.

![Simulated Rescue menu](docs/images/rescue.png)

![Simulated Medical Passport with fictitious details](docs/images/passport.png)

## Firmware 02.01.27.9 and Android 1.3.2 update

Added a standby snapshot and menu categories with an item counter. Wi-Fi updates use larger reads, report crossed progress steps and give priority to active alerts. Android shows average throughput and separates download completion from verification.

Enable Show in standby, then Include last GPS in the medical card settings. Check the UTC time. The position is a snapshot.

![Simulated Medical ID with fictional data](docs/images/standby-medical.png)

[Standard standby simulation](docs/images/standby-private.png)

## Firmware 02.01.27.8 and Android 1.3.2 update

Fixed the blank political map on e-paper. The header now draws first. Use the Political item directly after Map on GLYPH. The phone retains the offline English guide library and SD downloads.

## Firmware 02.01.27.7 and Android 1.3.2 update

### Political map and English guides

Choose Political directly after Map on GLYPH. Countries and Europe are built into firmware. Without a local fix or European KML, PREVIEW centers on Romania without a GPS marker. Press B for Cities from /GLYPH/POL2.GLP. On Android use Map > Political for all three offline views.

Files > Books has 24 searchable English emergency guides. Extract [English guides only](https://github.com/Mqr1oo/GLYPH/releases/download/field-02.01.27.7/GLYPH-Guides-EN.zip) to the card root. Look for /books/01 EN First aid.txt. Existing Romanian titles can be moved to your computer. Up to 47 book files are listed. These summaries have sources and have not undergone independent clinical review.

## Firmware 02.01.27.6 and Android 1.3.2 update

### Expedition instruments

Merge [GLYPH-Field.zip](https://github.com/Mqr1oo/GLYPH/releases/download/field-02.01.27.6/GLYPH-Field.zip) into the microSD root. Keep both GLYPH/ and books/. Includes 17,761 Romanian resource points from [OpenStreetMap contributors](https://www.openstreetmap.org/copyright) via Geofabrik (ODbL) and eight short Romanian reference texts with sources. Availability, access and water quality are unverified.

- On GLYPH press C in Field to reach Resources, Terrain, experimental DR, Environment, Black Box, Battery and Route. Terrain needs the Europe atlas. Motion estimates are isolated from real GPS and SOS. Never navigate by DR.
- Settings > Safety > Field instruments includes Guardian, radio history, phone GPS via the local browser page, environmental limits and battery estimates. No automatic phone location sharing.
- The rescue screen shows elapsed time and battery. An ACK is not evidence that responders are coming. Test hardware before departure.

## Firmware 02.01.27.5 and Android 1.3.2 update

### Field tools in 02.01.27.5

- Field > RADIO PIN enables a temporary map pin at your own position when an acknowledgement arrives. Open Settings > Safety > Last ACK on map. Coverage can change.
- Load a KML on GLYPH to check readability of European GLA cells along the cached route. Field > CHECK repeats the test. Independent GLR streets are outside its scope.
- Field > RETURN estimates minutes to 20% minus elapsed recording time and 30 minutes. Consumption and return time may vary.
- SOS > RO / EN message prepares a bilingual draft. Confirm the recipient, position and UTC time before sending in Messages.
- SOS > Practice simulates an alert on the phone without transmitting. Physical SOS controls and real timers remain live.

## Firmware 02.01.27.4 and Android 1.3.2 update

### Offline maps on e-paper

Download [Europe](https://github.com/Mqr1oo/GLYPH/releases/download/field-02.01.27.4/GLYPH-Europe.zip) and [Romania streets](https://github.com/Mqr1oo/GLYPH/releases/download/field-02.01.27.4/GLYPH-Romania.zip). Merge both GLYPH folders at the FAT32 card root with 1 GB free. Press B in Map for 200M and 1KM streets without names, 5KM and 20KM main roads and relief, or EUROPE, POLITICAL and CITIES. W and H mark reported water points and huts. Access and water quality are unverified. GEBCO 2025 via GMT, Natural Earth and [(c) OpenStreetMap contributors](https://www.openstreetmap.org/copyright), ODbL 1.0 for OSM data.

In Compass press C, rotate flat clockwise once, press B, then point the top to known north and press B. In Settings > Safety > Medical card enable Show in standby to leave your details visible while idle.

## Firmware 02.01.27.3 and Android 1.3.2 update

- Field menu with offline departure checks, a manual team test, ACK position, return warning, local fall prompt and three waypoint slots.
- One recipient picker and quick drafts. Files split into Tracks, Maps, SD card and Books. Settings split into Device, Safety and App.
- Dashboard delivered over the air. Android and Watch base APKs unchanged.

## Firmware 02.01.27.2 and Royal Blue for Android 1.3.2

- Standalone SD vector map and offline GeoJSON converter, last fix marker and KML return on e-paper.
- Backtrack, battery reserve, optional last position at shutdown and climate trends.
- Updated Android dashboard delivered over the air. Phone and watch base APKs unchanged.

## Firmware 02.01.27 and Android 1.3.2 update

- [Open source](source/) and installation without activation.
- Choose a private channel in a Meshtastic channel set.
- Track radio responses separately for each message.
- Advertise only fresh GPS fixes to Meshtastic.

Downloads are in [Releases](https://github.com/Mqr1oo/GLYPH/releases). The app updates
itself once it is installed, and GLYPH updates itself over Wi-Fi from **Control › Firmware**.

---

## App 1.3 · Firmware 04.10.26 · October 2026

### 🗺️ Maps
- **A detailed dark map of the whole world**: streets, hiking trails, forest tracks, peaks with
  their height, rivers, lakes, huts and borders, easy on the eyes at night.
- **Save area**: keep what you see on screen for use with no signal.
- **Save for this route**: keep a 2 km band along your route, in one tap.
- With no signal you still get a world map with towns, forests and borders, and every place you
  have already looked at.
- Two looks: the dark map and satellite.
- **Find places worldwide, offline**: every town and village with 500 people or more is built
  into the app. Peaks, huts and streets are found online.

### 🧭 Routes
- **Bike and walking routes stay on land**: they no longer cross the sea by ferry when there is
  a way around.
- A smaller route panel that leaves the map in view. Once a route is found, the form folds into
  one line.
- **Send to GLYPH** now loads the route into the device's **internal memory**: no memory card
  needed. The small card button saves it to the memory card only.

### 📟 Firmware 04.10.26
- Routes can live in GLYPH's own memory (up to 40 KB, about 1,500 points). The route list shows
  them as **MEM**.

### 🔌 Setup
- **Install firmware over USB-C, from the phone.** It is the app's first screen: plug GLYPH into
  your phone, enter the access code that came with it, and tap Install. No computer, no internet.
  Also under **Control › App**.

### ✨ Look and feel
- Comms: Public and Secure get their own row, with icons, and a clearer empty chat.
- Control: one line says when GLYPH is not connected, instead of a label on every section.
- The guided tour always keeps its card on screen.
- The map credits fold into a small **i** in the corner.

---

## App 1.2 · Firmware 03.10.26 · October 2026

- **Encrypted Bluetooth with a pairing code**: one phone at a time, and only yours.
- **Set GLYPH up from the phone**: name, language, radio band and time zone.
- **Updates over the air**: the app gets new features without a new download.
- **Live trip notification** on Android, with distance and time while you record.
- A clock that works before the first GPS fix.
- New SOS and sleep screens, fewer screen refreshes and a lower power draw.
- Bluetooth stays up through standby. LoRa keeps listening.

## App 1.1 · Firmware 01.10.26 – 03.10.26.2 · October 2026

- **The Android app**: native Bluetooth, notifications and saving files. Works with no internet.
- A new iPhone-style design with a floating tab bar.
- **Books**: send novels to GLYPH and read them on the e-ink screen.
- **Updates over Wi-Fi**: GLYPH downloads new firmware itself, checks it, and keeps the old
  firmware if anything goes wrong.
- Save map areas for offline use.
- Route fit, route list and a clearer battery warning on the device.

## Firmware up to 07.09.26 · August – September 2026

- **Mesh**: messages hop through other units, up to 3 relays, and are marked delivered once a
  teammate's unit confirms them.
- The team channel moves to AES-256-GCM.
- A hardware health check: the device says which module does not answer.

## First release · April 2026

- E-ink tactical map with GPS breadcrumbs and KML routes on the memory card.
- Encrypted LoRa messenger, team radar for 5 teammates, SOS.
- Sensor screen, three power modes, 11 languages and time zones.
