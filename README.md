<div align="center">

<img src="docs/images/icon.png" width="104" alt="GLYPH logo"/>

# GLYPH

### Off-grid messenger, GPS navigator and team radar in your pocket

No SIM card. No mobile signal. No servers.<br/>
GLYPH units talk to each other over LoRa radio, and the phone app turns yours into a full map and chat screen.

<p>
  <a href="https://github.com/Mqr1oo/GLYPH/releases/latest"><img src="https://img.shields.io/github/v/release/Mqr1oo/GLYPH?sort=semver&style=for-the-badge&label=App&color=0A84FF" alt="Latest release"/></a>
  <img src="https://img.shields.io/badge/Firmware-02.01.27.12-30D158?style=for-the-badge" alt="Firmware 02.01.27.12"/>
  <img src="https://img.shields.io/badge/Android-7%2B-3DDC84?style=for-the-badge&logo=android&logoColor=white" alt="Android"/>
  <img src="https://img.shields.io/badge/ESP32--S3-LoRa_SX1262-E7352C?style=for-the-badge&logo=espressif&logoColor=white" alt="ESP32-S3 with LoRa"/>
  <img src="https://img.shields.io/badge/Assembly-No_soldering-FF9F0A?style=for-the-badge" alt="No soldering"/>
</p>

**[Source](source/)** | **[Download APK](https://github.com/Mqr1oo/GLYPH/releases/latest)** &nbsp;·&nbsp;
**[Firmware](firmware/README.md)** &nbsp;·&nbsp;
**[✨ What's new](CHANGELOG.md)** &nbsp;·&nbsp;
**[🛠️ Build your own](#-build-your-own)**

<br/>

<img src="docs/images/device.jpg" width="88%" alt="A GLYPH unit: a blue 3D-printed handheld with an e-ink screen and an antenna"/>

</div>

**Meshtastic** | [Current firmware](https://mqr1oo.github.io/GLYPH_/flasher/) and [compatibility guide](source/README.md#meshtastic-compatibility).
Use Android 1.3.2. Open it online once and relaunch after the update downloads. Confirm firmware **02.01.27.12** before installing via USB. No activation is needed on the current version.

---

## 🧭 What is GLYPH?

GLYPH is a pocket-sized handheld for places where phones stop working: mountains, forests,
festivals, boats, or a city after a blackout. Every unit has an **e-ink screen**, a **GPS**, a
**LoRa radio** and a battery that lasts for days. Units find each other on their own, pass messages
along for one another, and show where your team is, all without any network.

Pair it with your phone and you get a modern app on top: a detailed map of the whole world,
routes you plan at home and follow on the trail, a chat that looks like any messenger, and every
setting of the device in one place.

<table>
<tr>
<td width="33%" valign="top">

### 💬 Message without signal
Chat on the public LongFast channel, send a private message to a Meshtastic node, or share a group by QR code.
Messages hop through other units (mesh), and you see when a teammate's unit has received yours.

</td>
<td width="33%" valign="top">

### 🗺️ Navigate anywhere
Plan a hike, ride or drive in the app, send it to GLYPH and follow it on the e-ink map.
Every track you walk is recorded to the memory card as KML.

</td>
<td width="33%" valign="top">

### 👥 See your team
Team radar shows how far away each teammate is, on the device and on the phone map. **SOS** sends a radio alert with your coordinates when a fresh fix is available. Check the audience shown in the app.

</td>
</tr>
<tr>
<td valign="top">

### 🔋 Days on one charge
E-ink only uses power when the screen changes. Three power modes, from full features
to radio silence, plus a deep sleep that lasts for months.

</td>
<td valign="top">

### 🔌 Built in 30 minutes
Standard plug-in modules and a 3D-printed case. **No soldering, no tools**, no electronics
experience needed.

</td>
<td valign="top">

### 🔄 Always up to date
GLYPH updates itself over Wi-Fi, and the app installs firmware over a USB-C cable
straight from your phone. No computer needed.

</td>
</tr>
</table>

---

## 📱 The app

The GLYPH app for Android does the heavy lifting the small screen can't: maps, route planning,
long conversations and settings. It works fully offline once it is installed.

<p align="center">
  <img src="docs/images/app/gps.png" width="24%" alt="GNSS position and course"/>
  <img src="docs/images/app/dm.png" width="24%" alt="Meshtastic private chat"/>
  <img src="docs/images/app/files.png" width="24%" alt="Saved maps and files"/>
  <img src="docs/images/app/settings.png" width="24%" alt="Settings"/>
</p>

Screenshots use simulated readings. [Offline grid](docs/images/app/map.png) · [Emergency panel](docs/images/app/sos.png)

| Tab | What it does |
|---|---|
| 🗺️ **Map** | A **detailed dark map of the whole world**: streets, hiking trails, forest tracks, peaks with their height, rivers and huts. Plan routes on foot, by bike or by car (they avoid ferries and stay on land), or draw your own. Send a route to GLYPH's **internal memory** with one tap, or to its memory card. |
| 📦 **Offline maps** | **Save area** keeps what you see on screen for use with no signal. **Save for this route** keeps a 2 km band along your route. Without signal you still get a world map with towns, forests and borders. |
| 💬 **Messages** | Tap the conversation title to choose a person, your GLYPH team, a Meshtastic group or the public channel. The + button inserts a draft. |
| 📊 **Home** | Position, course, altitude, satellite count, estimated sunset, weather sensors and safety timer. |
| 📁 **Files** | Tracks recorded by the phone and the device, KML import and export, and **books** you can send to GLYPH to read on the e-ink screen. |
| ⚙️ **Settings** | Name, language (11), radio band and time zone, encrypted pairing, team channel, power mode, alerts, range check, diagnostics and firmware updates. |

The app connects over Bluetooth, keeps the link in the background, and shows your trip in a live
notification. It has no account, no ads and no tracking. See the [privacy policy](PRIVACY.md).

---

## 📟 On the device

<p align="center">
  <img src="docs/images/map.jpg" width="32%" alt="Tactical map with the recorded track"/>
  <img src="docs/images/messenger.jpg" width="32%" alt="Secure messenger on e-ink"/>
  <img src="docs/images/radar.jpg" width="32%" alt="Team radar"/>
</p>

- **Tactical map**: your live track, distance, heading, and a route sent from the app drawn on top. FIT shows the whole route, ZOOM about 20 m around you.
- **Messenger**: read and write with the three buttons, or from the app.
- **Sensors**: time, date, position, altitude, satellites, temperature and humidity.
- **Team radar**: up to 5 teammates, with their distance from their last message.
- **Books**: read novels sent from the app. C turns the page.
- **Settings**: power mode, 11 languages and your time zone, or set it all up from the phone.

### Button shortcuts

| Press together | What it does |
|---|---|
| **A + B** | Start or stop recording your track |
| **B + C** | Hold to send a radio SOS. Check the device for confirmation |
| **A + C** | Deep sleep. GLYPH wakes when it is moved or a button is pressed |

---

## 🔗 How it works

<p align="center">
  <img src="docs/images/how-it-works.svg" width="100%" alt="Your phone talks to your GLYPH over Bluetooth; GLYPH units talk to each other over LoRa and relay messages for one another; a teammate's phone connects to their GLYPH the same way"/>
</p>

- Messages travel over **LoRa**. Terrain, coverage and radio settings affect delivery. SOS does not call emergency services.
- Each message can be **relayed by up to 3 other units** (4 for an SOS), so the team stays in touch around ridges and buildings.
- **Private** sends to a Meshtastic node ID. **Group** uses a shared Meshtastic channel key. **Team** is for GLYPH devices.
- The phone link uses **Bluetooth with a pairing code**, encrypted, one phone at a time.

---

## 🚀 Getting started

1. **Get a GLYPH**: [build one](#-build-your-own) in about 30 minutes, or wait for the kit (see [Roadmap](#-roadmap)).
2. **Install the app**: download `GLYPH-x.y.z.apk` from [Releases](https://github.com/Mqr1oo/GLYPH/releases/latest) and open it on your Android phone. Allow installs from your browser if Android asks.
3. **Install the firmware**: the app's first screen does it over a **USB-C cable**, with no computer and no internet.
4. **Pair**: tap the GLYPH logo in the app and enter the code shown on the device. A short tour shows you around.
5. **Go outside.** From then on GLYPH updates itself over Wi-Fi, and the app updates itself too.

---

## 🛠️ Build your own

Every part connects with **Qwiic** plug-in cables. Nothing to solder.

<p align="center">
  <img src="docs/images/qwiic.jpg" width="70%" alt="The parts of GLYPH laid out: case, lid, buttons cover, battery, radio board, GPS, IMU, sensor and buttons"/>
</p>

| Part | What it does |
|---|---|
| **LilyGO T3-S3 E-Paper** (868 or 915 MHz) | ESP32-S3 brain, LoRa SX1262 radio and 2.13" e-ink screen |
| **SparkFun GNSS SAM-M8Q** (Qwiic) | GPS |
| **Adafruit LSM6DSOX + LIS3MDL** (Qwiic) | 9-axis motion sensor and compass |
| **Adafruit SHT40** (Qwiic) | Temperature and humidity |
| **Arduino Modulino Buttons** (Qwiic) | The three buttons |
| **5 × Qwiic cables** (5 cm) | Connect everything |
| **18650 Li-ion cell** (3400 mAh) + holder | Power |
| **microSD card** (8–16 GB) | Tracks, messages and logs |

The full parts list, print settings and the diagnostic are in [`hardware/`](hardware/README.md).
Parts cost about **160–190 €**. The case is printed in **PETG-CF** with **TPU** button caps,
tuned for Bambu Lab printers with an AMS. Pick 868 MHz in Europe and 915 MHz in the Americas and Australia.

### Battery life

| Mode | Bluetooth | GPS | LoRa | Battery* |
|---|---|---|---|---|
| 🎯 **Normal** | On | Full power | On | ~32 h |
| 🌲 **Eco** | On while awake | Power save | On | Retest needed |
| 🥷 **Stealth** | On while awake | No live updates | Off | Retest needed |
| 💤 **Deep sleep** | Off | Off | Off | ~70 days |

<sub>* Historical estimates for a 3400 mAh 18650 cell. Current firmware has not been endurance tested.</sub>

---

## Offline maps on e-paper

Download [Europe](https://github.com/Mqr1oo/GLYPH/releases/download/field-02.01.27.4/GLYPH-Europe.zip) and [Romania streets](https://github.com/Mqr1oo/GLYPH/releases/download/field-02.01.27.4/GLYPH-Romania.zip). Merge both GLYPH folders at the FAT32 card root with 1 GB free. Press B in Map for 200M and 1KM streets without names, 5KM and 20KM main roads and relief, or EUROPE, POLITICAL and CITIES. W and H mark reported water points and huts. Access and water quality are unverified. GEBCO 2025 via GMT, Natural Earth and [(c) OpenStreetMap contributors](https://www.openstreetmap.org/copyright), ODbL 1.0 for OSM data.

In Compass press C, rotate flat clockwise once, press B, then point the top to known north and press B. In Settings > Safety > Medical card enable Show in standby to leave your details visible while idle.

### Political map and English guides

![GLYPH e-paper rendering simulation without GPS](docs/images/political-epaper.png)

Simulated 250 x 122 panel. Fonts and status readings are illustrative.

Choose Political directly after Map on GLYPH. Countries and Europe are built into firmware. Without a local fix or European KML, PREVIEW centers on Romania without a GPS marker. Press B for Cities from /GLYPH/POL2.GLP.

Files > Books has 24 searchable English emergency guides. Extract [English guides only](https://github.com/Mqr1oo/GLYPH/releases/download/field-02.01.27.12/GLYPH-Guides-EN.zip) to the card root. Look for /books/01 EN First aid.txt. Existing Romanian titles can be moved to your computer. Up to 47 book files are listed. These summaries have sources and have not undergone independent clinical review.

### Expedition instruments

Merge [GLYPH-Field-EN.zip](https://github.com/Mqr1oo/GLYPH/releases/download/field-02.01.27.12/GLYPH-Field-EN.zip) into the microSD root. Keep both GLYPH/ and books/. Includes 17,761 Romanian resource points from [OpenStreetMap contributors](https://www.openstreetmap.org/copyright) via Geofabrik (ODbL) and 24 English emergency guides with sources. Availability, access and water quality are unverified.

- On GLYPH press C in Field to reach Resources, Terrain, experimental DR, Environment, Black Box, Battery and Route. Terrain needs the Europe atlas. Motion estimates are isolated from real GPS and SOS. Never navigate by DR.
- Settings > Safety > Field instruments includes Guardian, radio history, phone GPS via the local browser page, environmental limits and battery estimates. No automatic phone location sharing.
- The rescue screen shows elapsed time and battery. An ACK is not evidence that responders are coming. Test hardware before departure.

### Field tools in 02.01.27.5

### Android and e-paper

Without a Bluetooth link, Home opens offline guides, map downloads and saved tracks. Settings → Safety starts with the medical card on compatible devices. The app reads back the card after saving, and keeps edits visible when verification fails. Open Medical ID on GLYPH to inspect the saved text.

### Rescue on GLYPH

Open **Rescue** (Romanian menu **Salvare**) between Safety and Medical. A goes back, B opens or confirms, C moves to the next item. No phone, SD card or internet needed after installation. Android has an offline button guide in Settings → Safety → Expedition → Rescue on GLYPH.

- **Find Me**. Press B and read the privacy warning. B again starts up to six public Meshtastic broadcasts over 30 minutes. Press B on the active Find Me row to stop. After up to 20 seconds the first attempt includes the latest reliable GPS with UTC and battery, or NO GPS FIX. Later attempts are spaced at five-minute marks. No medical details are sent. Anyone monitoring the public channel may read or forward the location. A compatible nearby radio is required. TX counts local transmissions, never delivery. Radio limits, busy channels and missing fixes can affect results. Stealth, SOS, simulation and firmware updates block or stop Find Me. No emergency service is called.
- **Rescue Mode**. Press B twice for Eco GPS and LoRa listening. Standby starts after 45 seconds of eligible inactivity. Motion, USB, recording, alerts and a connected phone can keep GLYPH awake. Fall sensing pauses during standby. Leave Stealth first. Repeat to restore the previous mode.
- **Last Seen**. B twice starts a local rolling history. Stores up to 12 reliable GPS fixes, at least one minute apart, in RAM. Anyone with the device can open the history. Press C to browse older samples. B twice inside history stops and erases it. A reboot also clears it. This is separate from route recording, Black Box and the standby fix.
- **Medical ID** (Medical Passport). Press C for English, Romanian, French, German, Spanish and Italian labels. Your text stays as entered. B opens the fields, C selects the next field, B edits. Use A/C to browse character groups and actions, B to pick a group then a character. A from the first group reaches CANCEL. Select SAVE and confirm with B. Saved details appear on controlled low-battery shutdown and optionally in standby. Anyone with the device can view or edit the fields.

### Standby and updates

![Medical ID simulation with fictional data](docs/images/standby-medical.png)

Save the medical card in Settings → Safety → Medical card. Enable **Show in standby**, then **Include last GPS**. With both initially off, press C then B on GLYPH's Medical screen for the combined card. Read the prompt if a mode is already active. The last reliable fix from this boot includes a UTC timestamp, estimated accuracy and altitude when available. It may be old. GPS at low-battery shutdown is a separate setting.

The standard e-paper screen captures battery, case temperature and humidity, GPS fix status, SD detection and unread count once on entering standby. These are device readings, not vital signs. Press any button to wake. A reading page stays open. Settings → Safety → Medical card → Show in standby overrides both screens and exposes your card to anyone nearby. Low-battery shutdown still displays a completed card.

Start in Settings → Device → Firmware on a 2.4 GHz network with internet. Once downloading, GLYPH uses Wi-Fi directly. Keep the hotspot running if you use one. Bluetooth shows progress and allows cancellation. Reconnect after restart to check the version. GLYPH does not save the password or schedule unattended installs. Update while idle. The new firmware stops an update for low battery off charge, active safety timers, SOS, impact alerts, track recording or file transfers.



- Field > RADIO PIN enables a temporary map pin at your own position when an acknowledgement arrives. Open Settings > Safety > Last ACK on map. Coverage can change.
- Load a KML on GLYPH to check readability of European GLA cells along the cached route. Field > CHECK repeats the test. Independent GLR streets are outside its scope.
- Field > RETURN estimates minutes to 20% minus elapsed recording time and 30 minutes. Consumption and return time may vary.
- SOS > RO / EN message prepares a bilingual draft. Confirm the recipient, position and UTC time before sending in Messages.
- SOS > Practice simulates an alert on the phone without transmitting. Physical SOS controls and real timers remain live.

## Field tools · 02.01.27.12

Open Field on GLYPH for the pre-trip check, team test, local fall prompt, ACK pin, return margin and saved waypoints. [Device settings](docs/images/app/device.png) · [Recipient menu](docs/images/app/picker.png)

### Offline field tools

[Prepare an e-paper map](https://mqr1oo.github.io/GLYPH_/flasher/map.html) · [Field guide in Romanian](source/GHID-TEREN.md) · [Backtrack preview](docs/images/app/return.png) · [Climate preview](docs/images/app/climate.png)

## 📂 What's in this repository

| Folder | What it is |
|---|---|
| [`app/`](app/README.md) | The Android app: download, features, permissions |
| [`firmware/`](firmware/README.md) | The firmware: how it is installed and updated, versions |
| [`hardware/`](hardware/README.md) | Parts list, radio band, printing, assembly checks and the [build guide (PDF)](docs/GLYPH-build-guide.pdf) |
| [`diagnostic/`](diagnostic/README.md) | ✅ Open-source sketch that tests every module after assembly |
| [`docs/`](docs/guide.md) | The user guide, photos and screenshots |
| [`CHANGELOG.md`](CHANGELOG.md) | What changed in each version |
| [`PRIVACY.md`](PRIVACY.md) | The app's privacy policy |

---

## 🗺️ Roadmap

- [x] Encrypted mesh messaging, team radar and SOS
- [x] Android app that works fully offline, with updates over the air
- [x] Detailed world map, offline areas and routes
- [x] Firmware install from the phone over USB-C
- [x] Firmware updates over Wi-Fi
- [ ] Ready-to-print model and a complete kit on **MakerWorld**
- [ ] GLYPH on **Google Play**
- [ ] iPhone app

⭐ **Star this repository** to follow along.

---

## Open source

[Source and build instructions](source/README.md) include [firmware](source/Arduino/),
[Android](source/mobile/), [dashboard](source/dashboard/), [Wear OS](source/wear/)
and [hardware](source/hardware/). No activation or account is required.
Third-party components retain their own licenses.

---

## 🤝 Feedback and support

- Found a bug or have an idea? [Open an issue](https://github.com/Mqr1oo/GLYPH/issues).
- Found a security problem? Please report it privately, as described in [Security.md](Security.md).

## 📄 License

© 2026 Mqr1oo. GPL-3.0. See [LICENSE](LICENSE).

<div align="center">
<br/>

**Built for hikers, climbers, sailors, search teams and everyone who goes where the signal doesn't.**

*When every other network is gone, GLYPH still talks.*

</div>
