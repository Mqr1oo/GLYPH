#!/usr/bin/env node
// Builds the public website into _site/. The site only installs firmware:
// the flasher (flasher/, with the published firmware the phone app updates
// GLYPH from) and the privacy policy Google Play links to. The web app is
// not published; it ships inside the phone app. Nothing else in the
// repository is published.
//
// Cloudflare serves _site/ (wrangler.jsonc runs this script before every
// deploy), so the repository itself can stay private. The list below is an
// allow-list on purpose: a new file is not public until it is added here.

const fs = require('fs');
const path = require('path');

const ROOT = path.resolve(__dirname, '..');
const OUT = path.join(ROOT, '_site');

const PUBLIC = ['flasher', 'privacy.html',
  // The logo and icon the two pages show.
  'dashboard/logo.svg', 'dashboard/icon-192.png'];
// Tools that live next to what they publish but are not part of the site.
const SKIP = new Set(['flasher/publish.py']);

// Left out: preview pages, editor and OS leftovers (the same rule as
// mobile/scripts/pack-web.js, which packs the web app into the phone app).
function shipped(name) {
  if (name.startsWith('.') || name.startsWith('_preview')) return false;
  if (/^(thumbs\.db|desktop\.ini)$/i.test(name)) return false;
  return !/(~|\.(swp|swo|tmp|bak|orig))$/i.test(name);
}

let files = 0, bytes = 0;
function copy(rel) {
  if (SKIP.has(rel) || !shipped(path.basename(rel))) return;
  const src = path.join(ROOT, rel);
  const dst = path.join(OUT, rel);
  const st = fs.statSync(src);
  if (st.isDirectory()) {
    fs.mkdirSync(dst, { recursive: true });
    for (const name of fs.readdirSync(src).sort()) copy(rel + '/' + name);
  } else if (st.isFile()) {
    fs.mkdirSync(path.dirname(dst), { recursive: true });
    fs.copyFileSync(src, dst);
    files++; bytes += st.size;
  }
}

fs.rmSync(OUT, { recursive: true, force: true });
fs.mkdirSync(OUT, { recursive: true });
for (const rel of PUBLIC) copy(rel);

// A distinct path per firmware avoids a stale CDN response during rollout.
// Keep the original URL available for older clients.
const manifest = JSON.parse(fs.readFileSync(path.join(OUT, 'flasher/firmware.json'), 'utf8'));
const image = fs.readFileSync(path.join(OUT, 'flasher/firmware.app.bin'));
const digest = require('crypto').createHash('sha256').update(image).digest('hex');
if (digest !== manifest.app_sha256 || image.length !== manifest.app_size) {
  throw new Error('Firmware image and release metadata disagree');
}
fs.writeFileSync(path.join(OUT, digest.slice(0, 12) + '.bin'), image);
files++; bytes += image.length;

// The phone app serves its copy of the web app from 127.0.0.1 and reads the
// published firmware from here, so the site must allow other origins.
// firmware.json says what is published: always ask, never trust a cache.
fs.writeFileSync(path.join(OUT, '_headers'), [
  '/*',
  '  Access-Control-Allow-Origin: *',
  '/flasher/firmware.json',
  '  Cache-Control: no-cache',
  ''
].join('\n'));

// Files are served at their exact names (wrangler.jsonc: html_handling
// "none"). Cloudflare's default turns glyph.html into a redirect to /glyph,
// and the web app's service worker cannot answer a page load with a cached
// redirect, so the site would stop opening offline. A folder still shows
// its index.html, and the front page is the flasher. The site used to live
// at mqr1oo.github.io/GLYPH_/: a link that kept the old path still lands on
// the right page.
const folders = PUBLIC.filter(rel => fs.existsSync(path.join(OUT, rel, 'index.html')));
fs.writeFileSync(path.join(OUT, '_redirects'), [
  '/GLYPH_/* /:splat 301',
  '/ /flasher/ 302',
  ...folders.flatMap(dir => [`/${dir} /${dir}/ 301`, `/${dir}/ /${dir}/index.html 200`]),
  ''
].join('\n'));

console.log(`build-site: ${files} files, ${(bytes / 1048576).toFixed(1)} MB in _site/`);
