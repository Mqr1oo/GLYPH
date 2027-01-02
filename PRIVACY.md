# Privacy

**GLYPH app** · updated 2 January 2027

## Field tools

Car, Shelter and Exit pins remain in device storage until erased. The optional ACK position stays in RAM for up to 24 hours. Fall checks run locally. The manual team test transmits RADIO TEST without attached coordinates.

The SD map converter processes files locally. GLYPH may show an old fix on the map when GPS drops. With Last GPS on e-ink enabled, coordinates and UTC may remain visible after low-battery shutdown. Anyone holding the device can read them. The optional climate.csv stores environmental and battery readings without coordinates.

## The short version

No account or activation is required. Public Meshtastic traffic can be relayed by other nodes and gateways. A shared channel key allows group members to read group traffic. Direct messages use the recipient node key. Treat channel links and QR codes as secrets.

## Bluetooth

The app uses Bluetooth only to talk to your own GLYPH device: to send and receive messages, routes,
books and settings, and to read its battery, position and sensors.

## Location

The position shown in the app comes from the GPS inside GLYPH. The app does not track your phone.
On older Android versions the system may ask for location access because it is required to scan for
Bluetooth devices; the app does not read or store the phone's location.

## What stays on your phone

- Messages, recorded tracks and an event log, in the app's local storage.
- Your settings.
- The Wi-Fi network GLYPH updates its firmware from, with its password only if you ask the app to remember it.
- Map areas you saved for offline use.

Uninstalling the app or clearing its data removes all of it.

## Online services the app may contact

- **OpenFreeMap** (openfreemap.org), for the detailed map when you look at it or save it with
  internet. The outline map of the whole world is inside the app and needs no connection.
- **Google's map tile servers**, for satellite images, when you choose the satellite view with internet.
- **OpenStreetMap Nominatim**, when a place is not a town in the list inside the app (a street, a peak,
  a hut), and the **OSRM** routing services (FOSSGIS for walking and cycling), when you ask for an
  automatic route. Only the text you typed or the two points are sent.
- **Terrain Tiles** on AWS Open Data, for the heights of a route's area when you send it to GLYPH
  with internet; the app turns them into the contour lines on GLYPH's map.
- **Expo** (expo.dev), to check for and download app updates. The check sends the app's version,
  the phone's system (Android) and a random number made when the app is installed, which is not
  linked to you or your phone and is not shared with us.
- **The GLYPH server**, when you update GLYPH's firmware over Wi-Fi.

These services receive your IP address like any website does. Apart from what is listed above, GLYPH
sends them nothing.

Map data © OpenStreetMap contributors (OpenFreeMap, OpenMapTiles, Protomaps); places © GeoNames
(CC BY 4.0); heights: Terrain Tiles by Mapzen and others (SRTM, GMTED, NED, ETOPO1 and more).

## Notifications

Notifications are created on your phone from what your GLYPH reports. No push service is used.

## Contact

Questions or requests: [open an issue](https://github.com/Mqr1oo/GLYPH/issues) or write to
glyph.system@gmail.com.

Anyone nearby can read the medical card on e-paper during opt-in standby or after a controlled low-battery shutdown with saved details. The image may persist without power. Include last GPS can add the last reliable coordinates, UTC time, accuracy and available altitude to the standby card. This fix is held in RAM for display. Low-battery location display is controlled separately. Last Seen is opt-in and holds up to 12 positions in RAM until stopped or rebooted. Anyone holding GLYPH can view these fixes or edit the passport. Find Me is a separate opt-in public radio broadcast of battery and available coordinates with UTC. Other radios can retain or forward these broadcasts. The passport and history are not sent by Find Me.

The optional radio pin shares your position at acknowledgement with the paired phone until disconnect. The board keeps it in RAM for up to 24 hours. Help drafts include location when available. Sending to a public channel shares that information publicly.

Optional Black Box stores up to 1440 unencrypted location, motion, radio event and environment records on microSD. Disable and remove GLBOX.LOG to erase them. Optional radio history stores up to 100 transmit positions on this phone until turned off. Guardian selections and the last disconnected position are in memory. Phone GPS opens a local browser page. Copying a reading places it in the system clipboard. Battery estimates and environmental thresholds are stored on GLYPH.
