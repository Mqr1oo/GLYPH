// Puts the GLYPH web app inside the Android app.
//
// At prebuild, dashboard/ and privacy.html from the repository are copied to
// android/app/src/main/assets/www, where modules/glyph-web serves them on
// 127.0.0.1. The app opens with no internet and never loads the page from the
// site, so a change to the web app reaches phones with the next app build.
//
// The repository is the folder above this Expo project: EAS checks out the
// whole repository and builds in mobile/. For a local build from a copy
// somewhere else, GLYPH_WEB_DIR names the folder that holds dashboard/ and
// privacy.html.
//
// It also puts the offline world map (maps/world.pmtiles, made by
// tools/make-maps.py) in the APK as assets/map/world.pmtiles, stored
// uncompressed: modules/glyph-web reads it in place, a few tiles at a time.

const fs = require('fs');
const path = require('path');
const { AndroidConfig, withAndroidManifest, withAppBuildGradle, withDangerousMod } = require('expo/config-plugins');

const NETWORK_CONFIG = 'network_security_config';

// Plain http only to the app's own server on the phone; everything else
// (map tiles, address search, firmware) stays https.
const RELEASE_NETWORK = `<?xml version="1.0" encoding="utf-8"?>
<!-- Written by plugins/withGlyphWeb.js -->
<network-security-config>
  <base-config cleartextTrafficPermitted="false" />
  <domain-config cleartextTrafficPermitted="true">
    <domain includeSubdomains="false">127.0.0.1</domain>
    <domain includeSubdomains="false">localhost</domain>
  </domain-config>
</network-security-config>
`;

// A debug build also loads its JS from the dev server on the computer over
// plain http. With a network security config in place Android ignores the
// template's usesCleartextTraffic, so the debug variant gets its own.
const DEBUG_NETWORK = `<?xml version="1.0" encoding="utf-8"?>
<!-- Written by plugins/withGlyphWeb.js -->
<network-security-config>
  <base-config cleartextTrafficPermitted="true" />
</network-security-config>
`;

// Left out of the APK: preview pages, tool folders, editor and OS leftovers.
function shipped(name) {
  if (name.startsWith('.') || name.startsWith('_preview')) return false;
  if (/^(thumbs\.db|desktop\.ini)$/i.test(name)) return false;
  return !/(~|\.(swp|swo|tmp|bak|orig))$/i.test(name);
}

function copyTree(from, to) {
  fs.mkdirSync(to, { recursive: true });
  for (const entry of fs.readdirSync(from, { withFileTypes: true })) {
    if (!shipped(entry.name)) continue;
    const src = path.join(from, entry.name);
    const dst = path.join(to, entry.name);
    if (entry.isDirectory()) copyTree(src, dst);
    else if (entry.isFile()) fs.copyFileSync(src, dst);
  }
}

function writeXml(androidRoot, sourceSet, text) {
  const dir = path.join(androidRoot, 'app', 'src', sourceSet, 'res', 'xml');
  fs.mkdirSync(dir, { recursive: true });
  fs.writeFileSync(path.join(dir, NETWORK_CONFIG + '.xml'), text);
}

const withWebFiles = config => withDangerousMod(config, ['android', cfg => {
  const { projectRoot, platformProjectRoot } = cfg.modRequest;
  const root = process.env.GLYPH_WEB_DIR
    ? path.resolve(process.env.GLYPH_WEB_DIR)
    : path.resolve(projectRoot, '..');
  const dashboard = path.join(root, 'dashboard');
  const privacy = path.join(root, 'privacy.html');
  if (!fs.existsSync(path.join(dashboard, 'glyph.html')) || !fs.existsSync(privacy)) {
    throw new Error(
      `withGlyphWeb: no GLYPH web app in ${root} (it needs dashboard/glyph.html and privacy.html). ` +
      'Build from the repository, or set GLYPH_WEB_DIR to the folder that holds them.');
  }

  const www = path.join(platformProjectRoot, 'app', 'src', 'main', 'assets', 'www');
  fs.rmSync(www, { recursive: true, force: true });   // nothing stale from an earlier prebuild
  copyTree(dashboard, path.join(www, 'dashboard'));
  fs.copyFileSync(privacy, path.join(www, 'privacy.html'));

  const world = path.join(projectRoot, 'maps', 'world.pmtiles');
  const mapDir = path.join(platformProjectRoot, 'app', 'src', 'main', 'assets', 'map');
  fs.rmSync(mapDir, { recursive: true, force: true });
  if (fs.existsSync(world)) {
    fs.mkdirSync(mapDir, { recursive: true });
    fs.copyFileSync(world, path.join(mapDir, 'world.pmtiles'));
  } else {
    // The app still works: the map falls back to online tiles.
    console.warn(`withGlyphWeb: no ${world}; this build has no offline world map. Run tools/make-maps.py.`);
  }

  writeXml(platformProjectRoot, 'main', RELEASE_NETWORK);
  writeXml(platformProjectRoot, 'debug', DEBUG_NETWORK);
  return cfg;
}]);

const withNetworkConfig = config => withAndroidManifest(config, cfg => {
  const app = AndroidConfig.Manifest.getMainApplicationOrThrow(cfg.modResults);
  app.$['android:networkSecurityConfig'] = `@xml/${NETWORK_CONFIG}`;
  return cfg;
});

// A compressed asset cannot be opened as a file, only streamed from the
// start; the map is read at random offsets.
const NO_COMPRESS = "noCompress 'pmtiles'   // plugins/withGlyphWeb.js";
const withMapsUncompressed = config => withAppBuildGradle(config, cfg => {
  let gradle = cfg.modResults.contents;
  if (!gradle.includes(NO_COMPRESS)) {
    if (!/androidResources\s*\{/.test(gradle)) {
      throw new Error('withGlyphWeb: app/build.gradle has no androidResources block to add the map to');
    }
    gradle = gradle.replace(/androidResources\s*\{/, match => `${match}\n        ${NO_COMPRESS}`);
  }
  cfg.modResults.contents = gradle;
  return cfg;
});

module.exports = function withGlyphWeb(config) {
  return withMapsUncompressed(withNetworkConfig(withWebFiles(config)));
};
