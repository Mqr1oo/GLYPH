# GLYPH for Android (Expo)

The store app. It carries the GLYPH web app (`dashboard/`) inside it and
shows it full screen, served from the phone itself on 127.0.0.1
(`modules/glyph-web`), so it never needs the internet or a website. It does
natively what a page cannot:

| Native part | Why |
| --- | --- |
| Bluetooth (`react-native-ble-plx`) | No Android or iOS WebView has Web Bluetooth. `src/bridge.ts` gives the page a `navigator.bluetooth` that forwards every call here, so the web app runs unchanged. |
| Notifications (`expo-notifications`, `modules/glyph-live`) | Messages and SOS arrive with the app in the background; the ongoing trip notification. |
| Offline map (`modules/glyph-web`, `GlyphMaps.kt`) | The whole world to zoom 6 is built in (`maps/world.pmtiles`, `tools/make-maps.py`) and served to the page, which draws it with protomaps-leaflet. Satellite view is online; its areas can be kept for later. |
| Places offline (`dashboard/places`) | Every town in the world for route planning with no signal (`tools/make-places.py`, GeoNames). |
| Firmware over USB-C (`GlyphFlash.kt`) | Installs the firmware carried in the app on a GLYPH plugged into the phone: no computer, no internet. |
| Saving files (`expo-sharing`) | Save KML / export log go to the share sheet. |
| Keep awake (`expo-keep-awake`) | The screen stays on while connected to GLYPH. |

The web app, the books, the places and the firmware travel as asset packs
(`scripts/pack-web.js`), so a change to any of them reaches phones as an
over-the-air update (EAS Update). Changes to native code need a new build
and a new `version` in `app.json`.

## Build

The project is linked to Expo (`extra.eas.projectId` in `app.json`) and to the
GitHub repository, so builds run in the cloud; nothing needs Android Studio.

```bash
npm install
npx tsc --noEmit                         # typecheck
npx eas-cli build -p android --profile preview      # an APK to install on a phone
npx eas-cli build -p android --profile production   # an AAB for Google Play
npx eas-cli build -p android --profile test         # preview APK with WebView inspection, for tests only
```

The `test` profile listens on its own update channel, so updates meant for
phones never reach it, and its page can be inspected over adb.

From the Expo website: **Build from GitHub**, base directory `mobile`.

## Google Play

1. A Google Play developer account (one-time 25 USD) at play.google.com/console.
2. Create the app: name **GLYPH**, package `com.mqr1oo.glyph` (set in `app.json`, cannot change later).
3. Upload the first **production** build (`.aab`) by hand under *Testing → Internal testing*.
   Google requires the first upload to be manual.
4. Store listing: texts in `store/listing.md`, icon `store/play-icon-512.png`,
   feature graphic `store/feature-graphic-1024x500.png`, phone screenshots.
   Privacy policy URL: https://glyph.cinevacuceva256.workers.dev/privacy.html
5. Data safety: no data collected or shared. Permissions: Bluetooth (nearby devices),
   notifications.
6. After that, later builds can be sent with `npx eas-cli submit -p android`
   once a Google service account key is added to the Expo project.

## iPhone

The same code builds for iOS (`eas build -p ios`) and would let GLYPH work on
an iPhone without Bluefy. It needs an Apple Developer account (99 USD a year).
