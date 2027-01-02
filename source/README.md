# GLYPH

An off-grid team communicator for the outdoors. An ESP32-S3 handheld with an
e-ink screen, GPS and a LoRa radio, paired with an Android app on your phone.
No SIM card, no mobile signal, no servers.

**Firmware flasher:** [mqr1oo.github.io/GLYPH_](https://mqr1oo.github.io/GLYPH_/)

> This is the source. App releases, the guide and photos are at
> [github.com/Mqr1oo/GLYPH](https://github.com/Mqr1oo/GLYPH).

## Meshtastic compatibility

Use the same LongFast preset, region and frequency slot. Start with a public test
message, then select the node by its full ID under Private. Exchange NodeInfo
before sending a direct message. A missing key never causes a public retry.
For a shared channel, paste a Meshtastic link and select one named channel
(16 or 32 byte key, up to 11 UTF-8 bytes for the name, hashes 0 and 8 reserved).
GLYPH keeps its radio settings and supports one such group at a time.
Team mode is specific to GLYPH. The phone uses the GLYPH Bluetooth protocol.

On firmware 02.01.27 with the updated app, "sent on air" means the local radio
transmitted. "relayed" means another node repeated the packet. "radio ACK"
means a radio replied. None of these indicates that a person read the message.
SOS is a radio message and does not call emergency services.

## What it does

- **Meshtastic, always**: every GLYPH is a node on the default Meshtastic
  channel (LongFast, EU_868 or US). *Public* messages reach everyone there,
  their messages reach you, and private ones work both ways: tap a message in
  the app, or pick someone under *People* on the device. GLYPH introduces
  itself with your name. Your position stays private unless you turn on
  *Show me on their map* (approximate) or send an SOS in Public.
- **Team messages**: AES-256 encrypted with the team key, carried by the same
  mesh, so strangers' Meshtastic nodes extend your range without reading
  anything. A message is marked *heard* once a teammate's unit acknowledges it.
- **Relaying**: every GLYPH passes on what it hears, for anyone, in standby too.
- **Team radar**: every unit's position on the device screen and on the
  phone map. Only messages that decrypt with the team key can place a
  teammate.
- **SOS**: a repeating distress broadcast that keeps going until it is
  cancelled, from the device or from the phone.
- **Private group**: a standard Meshtastic channel with its own key. The app
  shows a QR code; friends join with any Meshtastic device.
- **Safety timer**: say when you will be back. If the time passes and you do
  not answer, GLYPH sends an SOS by itself.
- **Medical card**: blood type, allergies, whom to call. It is the last thing
  GLYPH draws when the battery runs out, and e-paper keeps it with no power.
- **Tracks and routes**: records to the SD card as KML. Draw or calculate a
  route on the phone and send it to the device, where it is drawn over the
  map with the contour lines of the terrain (made by the app from Terrain
  Tiles when the route is sent): dashed ahead, solid where already walked.
- **Live telemetry**: battery, GPS fix and satellites, temperature,
  humidity, and a hardware health check.
- **Updates over Wi-Fi**: the device downloads new firmware itself, checks
  it against the published SHA-256 and only then switches to it. If anything
  interrupts the update, it keeps the firmware it already had.

The e-paper update screen is available **after installing 02.01.27.12**. On the next Wi-Fi update it shows the connection stage, download progress, verification and restart. Keep power and the hotspot on. If Bluetooth disconnects, reconnect and check the version before retrying.

## Using it

1. Install the GLYPH Android app (`mobile/`). It carries everything it
   needs and works with no internet.
2. Tap the logo to pair with the device. A short tour explains the rest.
3. Map tiles you have already viewed stay cached for use offline.
4. Books: Files -> Books sends a novel to the card; on the device, menu ->
   Books, C turns the page, A goes back, B returns to the list.

## Flashing a device

The first flash is done over USB, from the
[flasher page](https://mqr1oo.github.io/GLYPH_/flasher/) in desktop
Chrome or Edge. After that, the device updates itself over Wi-Fi from the
app's **Settings › Firmware** card.

> A device flashed with a build that has only one application partition
> cannot update itself. The app detects this and says so. Flash it once over
> USB with the current build to fix it.

## Building the firmware

The sketch is in [`Arduino/`](Arduino/). The main file is `GLYPH_.ino`, so the
folder has to be named `GLYPH_` when you open it in Arduino IDE.

| Setting | Value |
|---|---|
| Board | ESP32S3 Dev Module (esp32 core **3.3.x**) |
| Flash size | 4 MB |
| Partition scheme | **Minimal SPIFFS (1.9MB APP with OTA)** |
| USB CDC on boot | Enabled |

The partition scheme matters. `Arduino/partitions.csv` lays out the same two
1.9 MB application slots, but Arduino checks the sketch size against the
scheme selected in the menu. Choose the matching one so that check uses the
right limit.

Libraries: RadioLib, SparkFun u-blox GNSS (v2), GxEPD, U8g2_for_Adafruit_GFX,
Adafruit SHT4x / LSM6DS / LIS3MDL, Button2, Arduino_Modulino.
[`ci.yml`](.github/workflows/ci.yml) installs the exact set, and every push is
compiled there.

## Publishing a build

1. Bump `OS_VERSION` in `Arduino/GLYPH_.ino`. It is the build date as
   `DD.MM.YY`, and the app compares versions as dates.
2. In Arduino IDE, use **Sketch › Export Compiled Binary**.
3. Run:
   ```bash
   python flasher/publish.py <sketch>/build/esp32.esp32.esp32s3
   ```
   It copies both images into `flasher/` and writes `firmware.json` (version,
   sizes, SHA-256). It refuses a build without two app slots, or a changed
   image published under an unchanged version.
4. Commit and push to `main`. Cloudflare rebuilds the site
   (`tools/build-site.js`, `wrangler.jsonc`), and phones see the new
   version in the app's **Settings › Firmware** card.

## Project layout

| Path | What it is |
|---|---|
| `Arduino/` | Firmware: radio, mesh, crypto, GPS, e-ink UI, SD, BLE, Wi-Fi update |
| `dashboard/` | The phone app, a PWA on Web Bluetooth and Leaflet: `glyph.html` (markup), `glyph.css`, `glyph.js`, `sw.js` (offline), `vendor/` (Leaflet and the fonts, kept here so nothing loads from a CDN) |
| `flasher/` | USB installer (ESP Web Tools): `index.html`, `flasher.css`, `flasher.js`; the published images and `publish.py` |
| `KML/` | Stand-alone route creator and viewer: `index.html`, `kml.css`, `kml.js` |
| `test/` | Native tests for the pure firmware logic: time, distance, crypto, packets, KML |
| `mobile/` | The Android app (Expo): the web app full screen with native Bluetooth, notifications and file saving. See `mobile/README.md` |
| `dashboard/books/` | Public-domain adventure novels cleaned for the e-ink reader, built by `tools/make_books.py` |
| `privacy.html` | Privacy policy for the store listing |
| `tools/build-site.js` | Builds the public site (the flasher and the privacy policy) that Cloudflare serves |

Run the tests with `./test/run.sh` (needs `g++` and `libmbedtls-dev`).

## License

GPL-3.0. See [LICENSE](LICENSE).


## Offline field tools · 02.01.27.12

### Android and e-paper

Without a Bluetooth link, Home opens offline guides, map downloads and saved tracks. Settings → Safety starts with the medical card on compatible devices. The app reads back the card after saving, and keeps edits visible when verification fails. Open Medical ID on GLYPH to inspect the saved text.

### Rescue on GLYPH

Open **Rescue** (Romanian menu **Salvare**) between Safety and Medical. A goes back, B opens or confirms, C moves to the next item. No phone, SD card or internet needed after installation. Android has an offline button guide in Settings → Safety → Expedition → Rescue on GLYPH.

- **Find Me**. Press B and read the privacy warning. B again starts up to six public Meshtastic broadcasts over 30 minutes. Press B on the active Find Me row to stop. After up to 20 seconds the first attempt includes the latest reliable GPS with UTC and battery, or NO GPS FIX. Later attempts are spaced at five-minute marks. No medical details are sent. Anyone monitoring the public channel may read or forward the location. A compatible nearby radio is required. TX counts local transmissions, never delivery. Radio limits, busy channels and missing fixes can affect results. Stealth, SOS, simulation and firmware updates block or stop Find Me. No emergency service is called.
- **Rescue Mode**. Press B twice for Eco GPS and LoRa listening. Standby starts after 45 seconds of eligible inactivity. Motion, USB, recording, alerts and a connected phone can keep GLYPH awake. Fall sensing pauses during standby. Leave Stealth first. Repeat to restore the previous mode.
- **Last Seen**. B twice starts a local rolling history. Stores up to 12 reliable GPS fixes, at least one minute apart, in RAM. Anyone with the device can open the history. Press C to browse older samples. B twice inside history stops and erases it. A reboot also clears it. This is separate from route recording, Black Box and the standby fix.
- **Medical ID** (Medical Passport). Press C for English, Romanian, French, German, Spanish and Italian labels. Your text stays as entered. B opens the fields, C selects the next field, B edits. Use A/C to browse character groups and actions, B to pick a group then a character. A from the first group reaches CANCEL. Select SAVE and confirm with B. Saved details appear on controlled low-battery shutdown and optionally in standby. Anyone with the device can view or edit the fields.

### Standby and updates

![Medical ID simulation with fictional data](https://raw.githubusercontent.com/Mqr1oo/GLYPH/main/docs/images/standby-medical.png)

Save the medical card in Settings → Safety → Medical card. Enable **Show in standby**, then **Include last GPS**. With both initially off, press C then B on GLYPH's Medical screen for the combined card. Read the prompt if a mode is already active. The last reliable fix from this boot includes a UTC timestamp, estimated accuracy and altitude when available. It may be old. GPS at low-battery shutdown is a separate setting.

The standard e-paper screen captures battery, case temperature and humidity, GPS fix status, SD detection and unread count once on entering standby. These are device readings, not vital signs. Press any button to wake. A reading page stays open. Settings → Safety → Medical card → Show in standby overrides both screens and exposes your card to anyone nearby. Low-battery shutdown still displays a completed card.

Start in Settings → Device → Firmware on a 2.4 GHz network with internet. Once downloading, GLYPH uses Wi-Fi directly. Keep the hotspot running if you use one. Bluetooth shows progress and allows cancellation. Reconnect after restart to check the version. GLYPH does not save the password or schedule unattended installs. Update while idle. The new firmware stops an update for low battery off charge, active safety timers, SOS, impact alerts, track recording or file transfers.



[Download Europe for microSD](https://github.com/Mqr1oo/GLYPH/releases/download/field-02.01.27.4/GLYPH-Europe.zip). Extract GLYPH to the card root. Press B in Map for 5KM or 20KM. W and H mark unverified water points and huts. Regional relief © GEBCO Compilation Group (2025) via GMT, lines from Natural Earth and POIs [© OpenStreetMap contributors](https://www.openstreetmap.org/copyright). To rebuild use Python 3, numpy, Pillow and curl with python tools/europe.py DIRECTORY --download. Verify with python test/atlas.py DIRECTORY/GLYPH-Europe.zip.

Prepare a local vector layer with [the offline converter](flasher/map.html). Copy map.glc to the microSD root before boot. Open Map, use B for zoom and C for KML routes. Choose RETURN to reverse the loaded route. X marks a previous position when GNSS is lost. No phone is required in the field.

Open Field on GLYPH for the SD check, Team test, ACK pin, local fall prompt, return margin and three saved waypoints. In Settings → Safety → Field tools, opt into Eco reserve, last position on the low-battery screen or climate.csv. See [field guide](GHID-TEREN.md) for limits and controls.

[Romania streets](https://github.com/Mqr1oo/GLYPH/releases/download/field-02.01.27.4/GLYPH-Romania.zip) from Geofabrik, (c) OpenStreetMap contributors, ODbL 1.0. Merge GLYPH folders. Press B for 200M or 1KM. Rebuild with osmium and python tools/roads.py romania.osm.pbf GLYPH-Romania.zip.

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
