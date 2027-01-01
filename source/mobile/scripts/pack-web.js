#!/usr/bin/env node
// Packs the GLYPH web app (dashboard/ and privacy.html from the repository)
// into web/app.glyphpack, web/books.glyphpack and web/places.glyphpack, and
// the published firmware (flasher/firmware.bin and .json) into
// web/firmware.glyphpack.
//
// App.tsx requires the packs as assets, so they ship inside every build
// AND inside every EAS Update: a change to the web app reaches phones over
// the air, without a store release. The books and the places are packs of
// their own because they are most of the size and rarely change; an update
// downloads only the pack whose content changed. modules/glyph-web serves the files
// to the WebView from the packs.
//
// Runs on every npm install (postinstall), so EAS Build, EAS Update and a
// local checkout all have fresh packs. GLYPH_WEB_DIR names another folder
// holding dashboard/ and privacy.html.
//
// Format: "GLYPHPK1", a 4-byte big-endian index length, the index as JSON
// ({"files": {"dashboard/glyph.html": [offset, length], ...}}, offsets from
// the end of the index), then the file bytes.

const fs = require('fs');
const path = require('path');

const ROOT = process.env.GLYPH_WEB_DIR
  ? path.resolve(process.env.GLYPH_WEB_DIR)
  : path.resolve(__dirname, '..', '..');
const OUT = path.resolve(__dirname, '..', 'web');

// Left out: preview pages, tool folders, editor and OS leftovers (the same
// rule as plugins/withGlyphWeb.js).
function shipped(name) {
  if (name.startsWith('.') || name.startsWith('_preview')) return false;
  if (/^(thumbs\.db|desktop\.ini)$/i.test(name)) return false;
  return !/(~|\.(swp|swo|tmp|bak|orig))$/i.test(name);
}

function walk(dir, rel, out) {
  for (const e of fs.readdirSync(dir, { withFileTypes: true }).sort((a, b) => a.name.localeCompare(b.name))) {
    if (!shipped(e.name)) continue;
    const abs = path.join(dir, e.name);
    const r = rel + '/' + e.name;
    if (e.isDirectory()) walk(abs, r, out);
    else if (e.isFile()) out.push([r, abs]);
  }
}

function writePack(file, entries) {
  const files = {};
  const chunks = [];
  let offset = 0;
  for (const [rel, abs] of entries) {
    const data = fs.readFileSync(abs);
    files[rel] = [offset, data.length];
    chunks.push(data);
    offset += data.length;
  }
  const index = Buffer.from(JSON.stringify({ files }), 'utf8');
  const head = Buffer.alloc(12);
  head.write('GLYPHPK1', 0, 'ascii');
  head.writeUInt32BE(index.length, 8);
  const pack = Buffer.concat([head, index, ...chunks]);
  // Unchanged content keeps the file untouched, so Metro's hash (and an
  // update's asset) stays the same.
  if (fs.existsSync(file) && fs.readFileSync(file).equals(pack)) return [pack.length, false];
  fs.writeFileSync(file, pack);
  return [pack.length, true];
}

function main() {
  const dashboard = path.join(ROOT, 'dashboard');
  const privacy = path.join(ROOT, 'privacy.html');
  if (!fs.existsSync(path.join(dashboard, 'glyph.html')) || !fs.existsSync(privacy)) {
    console.error(`pack-web: no GLYPH web app in ${ROOT} (dashboard/glyph.html and privacy.html). ` +
      'Run from the repository, or set GLYPH_WEB_DIR.');
    process.exit(1);
  }
  const all = [];
  walk(dashboard, 'dashboard', all);
  all.push(['privacy.html', privacy]);
  // The published firmware, which the app installs over a USB cable.
  const firmware = ['flasher/firmware.bin', 'flasher/firmware.json']
    .map(rel => [rel, path.join(ROOT, rel)]).filter(([, abs]) => fs.existsSync(abs));

  const isBook = ([rel]) => rel.startsWith('dashboard/books/') && rel !== 'dashboard/books/index.json';
  // The world's towns, for finding a place offline (tools/make-places.py).
  const isPlaces = ([rel]) => rel.startsWith('dashboard/places/');
  const isApp = e => !isBook(e) && !isPlaces(e);
  fs.mkdirSync(OUT, { recursive: true });
  for (const [name, entries] of [['app', all.filter(isApp)], ['books', all.filter(isBook)],
                                 ['places', all.filter(isPlaces)], ['firmware', firmware]]) {
    const [size, changed] = writePack(path.join(OUT, name + '.glyphpack'), entries);
    console.log(`pack-web: ${name}.glyphpack ${entries.length} files, ${(size / 1024).toFixed(0)} KB${changed ? '' : ' (unchanged)'}`);
  }
}

main();
