# GLYPH Watch (Wear OS)

The GLYPH app for Wear OS watches. It links straight to GLYPH over
Bluetooth, on a link of its own next to the phone's, so it keeps working
with the phone off or in the pack.

## What it does

- **Team radar**: every teammate GLYPH has heard, placed by distance and
  direction around you. The top of the watch is the way you face (the
  compass is corrected to true north at GLYPH's position).
- **Find a teammate**: one big arrow to walk along, the distance, and a tick
  on the wrist when you face them.
- **Messages**: the team's conversation, who heard your last message, and
  replies: nine short ones or typed/dictated (30 characters, GLYPH's limit).
- **SOS**: hold 3 s to start GLYPH's SOS, 2 s to stop it. A teammate's SOS
  vibrates hard and shows who, where, and the way there.
- **Who hears me?**: a range ping. Each answer says how well it was heard,
  and moves that teammate on the radar.
- **Status**: GLYPH's battery, GPS, team and mode, the route left and how far
  off it, the recording, temperature and humidity, health, card and uptime.
- **Controls**: what the phone app changes, from the wrist: power mode
  (Normal, Eco, Stealth, Repeater), team encryption, track recording,
  GLYPH's A/B/C buttons (tap or hold) and its pages (map, messenger, clock,
  team, power, books).
- **Books**: the books on GLYPH's card. Pick one and it opens on GLYPH; the
  watch shows the same page and turns it with GLYPH.
- **Try the demo**: a demo with a sample team on the first screen, so
  every screen can be tried before linking (and by Play's reviewers). Leave
  it from Status.
- Keeps the link in the background (an ongoing activity on the watch face)
  and notifies new messages.

## Needs

- Wear OS 4 or later (API 33+).
- GLYPH firmware with the watch link (`Arduino/glyph_watch.ino`). With an
  older GLYPH the watch links, finds no watch service and says to update it.
- Pairing: the first time, GLYPH shows a 6-digit code and the watch asks for
  it. GLYPH keeps one phone and one watch paired; Forget on GLYPH (or in the
  phone app) clears both.

## Build

```
cd wear
./gradlew :app:testDebugUnitTest :app:assembleDebug
```

The APK is `app/build/outputs/apk/debug/app-debug.apk`. To put it on a
watch: Settings > Developer options > Wireless debugging on the watch, then
`adb pair` / `adb connect` with the address it shows, and
`adb install -r app-debug.apk`.

### Release (Google Play)

```
./gradlew :app:assembleRelease :app:bundleRelease
```

gives `app/build/outputs/apk/release/app-release.apk` (to install by hand)
and `app/build/outputs/bundle/release/app-release.aab` (to upload to Play).
Both are signed with the upload key named in `wear/keystore.properties`
(`storeFile`, `storePassword`, `keyAlias`, `keyPassword`). That file and the
key stay out of git; without them the release build comes out unsigned.
Raise `versionCode` in `app/build.gradle.kts` for every upload.

The libraries are the newest set that builds with compileSdk 36 and the
Android Gradle plugin 8.12 (Wear Compose 1.6, Compose 1.10). Wear Compose 1.7
needs API 37 and AGP 9.

## Protocol

One line per notification on the watch characteristics
(service `6E400010-B5A3-F393-E0A9-E50E24DCCA9E`, RX `...0011`, TX `...0012`);
the full list is at the top of `Arduino/glyph_watch.ino`. `Model.kt` reads it
and `src/test` checks that.
