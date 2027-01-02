// FIX: versiunea veche folosea un cache fara versiune si strategie "cache-first"
// pentru TOT. Odata instalata, aplicatia servea la infinit din cache si
// utilizatorii nu mai primeau niciodata o actualizare.
// Acum: numele cache-ului e versionat, cache-urile vechi se sterg la activate,
// HTML-ul si fisierele aplicatiei merg network-first (cu fallback pe cache
// offline); doar bibliotecile de pe CDN merg cache-first.

const CACHE_VERSION = 'v29';
const CACHE_NAME = 'GLYPH-' + CACHE_VERSION;

const ASSETS = [
  './',
  './glyph.html',
  // The page is split into markup, styles and code; offline it needs all of
  // them, plus the button photo the guided tour shows.
  './glyph.css',
  './glyph.js',
  './buttons.jpg',
  './manifest.json',
  './icon-192.png',
  './logo.svg',      // logo-ul, scos din pagina intr-un fisier separat
  './icon-512.png',  // FIX: lipsea din lista, iconul mare nu era disponibil offline
  './glyph-books.js',
  './glyph-terrain.js',
  './glyph-device.js',
  './glyph-people.js',
  './field.js',
  './expedition.js',
  './atlas-view.js',
  './guides-en.json',
  './political0.glp',
  './political1.glp',
  './political2.glp',
  './phone-gps.html',
  './glyph-group.js',
  './glyph-safety.js',
  './vendor/toqr/toqr.js',
  './contours.svg',
  './vendor/protomaps-leaflet/protomaps-leaflet.js',
  './places/places.txt',
  '../privacy.html',
  './books/index.json',   // the books it lists are added at install, see below

  // The map library and the fonts live next to the app now, not on a CDN, so
  // the first launch with no signal has everything. Map tiles are the only
  // thing that still needs the network, and the ones already seen are kept.
  './vendor/leaflet/leaflet.js',
  './vendor/leaflet/leaflet.css',
  './vendor/leaflet/images/layers.png',
  './vendor/leaflet/images/layers-2x.png',
  './vendor/leaflet/images/marker-icon.png',
  './vendor/leaflet/images/marker-icon-2x.png',
  './vendor/leaflet/images/marker-shadow.png',
  './vendor/fonts/fonts.css',
  './vendor/fonts/inter-latin.woff2',
  './vendor/fonts/inter-latin-ext.woff2',
  './vendor/fonts/jetbrains-mono-latin.woff2',
  './vendor/fonts/jetbrains-mono-latin-ext.woff2'
];

// The library books are part of the app too: with no signal a book still has
// to reach GLYPH. Their names come from books/index.json, the list the page
// shows, so adding a book never needs a change here.
function addLibraryBooks(cache) {
  return cache.match('./books/index.json')
    .then((r) => (r ? r.json() : null))
    .then((lib) => Promise.all(((lib && lib.books) || []).map((b) =>
      cache.add('./books/' + encodeURIComponent(b.file)).catch(() => null))))
    .catch(() => null);
}

self.addEventListener('install', (e) => {
  e.waitUntil(
    caches.open(CACHE_NAME)
      // addAll pica in intregime daca un singur fisier lipseste -> punem fiecare separat
      .then((cache) => Promise.all(
        ASSETS.map((url) => cache.add(url).catch(() => null))
      ).then(() => addLibraryBooks(cache)))
  );
});

self.addEventListener('activate', (e) => {
  e.waitUntil(
    caches.keys()
      .then((keys) => Promise.all(
        // TILE_CACHE are versiunea lui si supravietuieste actualizarilor
        // aplicatiei: altfel fiecare update ar arunca harta descarcata.
        keys.filter((k) => k.startsWith('GLYPH-') && k !== CACHE_NAME && k !== TILE_CACHE && k !== SAVED_TILE_CACHE)
          .map((k) => caches.delete(k))
      ))
      .then(() => self.clients.claim())
  );
});

// Permite paginii sa forteze activarea imediata a unei versiuni noi.
self.addEventListener('message', (e) => {
  if (e.data && e.data.type === 'SKIP_WAITING') self.skipWaiting();
});

// Cache separat pentru imaginile hartii, cu plafon: tile-urile pe care le-ai
// vazut deja se afiseaza si fara semnal. Sunt tinute deoparte de fisierele
// aplicatiei fiindca se strang cu miile si trebuie sa poata fi taiate singure
// fara sa atinga aplicatia.
// v2: tiles are fetched with CORS now. v1 held opaque copies, which a CORS
// request cannot use, so it is dropped on activate.
// The page uses both names too (glyph.js, OFFLINE MAPS): keep them in step.
const TILE_CACHE = 'GLYPH-tiles-v2';
// A detailed map tile is 2-100 KB, a satellite one 35-120 KB: 4000 tiles
// is roughly 100 MB of map, more where satellite was looked at.
const TILE_CACHE_MAX = 4000;
// Areas saved on purpose from the map ("Save this area for offline") live in
// a cache of their own, filled by the page and never trimmed here: browsing
// the map can push out tiles that were merely seen, never a saved area. The
// page limits the size of each area and the Files tab clears them.
const SAVED_TILE_CACHE = 'GLYPH-tiles-saved-v1';

function isTileRequest(url) {
  if (url.hostname === 'tiles.openfreemap.org') return /\.pbf$/.test(url.pathname);
  return /(^|\.)(mt\d\.google\.com|tile\.openstreetmap\.org)$/.test(url.hostname);
}

// OpenFreeMap puts its weekly build in the address (/planet/20260927_.../).
// A tile is kept under one address whatever the build, so a tile saved one
// week still answers the next. The page (glyph.js, tileKey) does the same.
function tileKey(url) {
  return String(url).replace(/^(https:\/\/tiles\.openfreemap\.org\/planet\/)[^/]+\//, '$1_/');
}

// Taierea se face rar si la coada: primele intrate, primele iesite. Listing
// thousands of keys after every tile made panning stutter, so it runs once
// every TRIM_EVERY new tiles.
const TRIM_EVERY = 50;
let tilesSinceTrim = 0;

async function trimTileCache() {
  const cache = await caches.open(TILE_CACHE);
  const keys = await cache.keys();
  if (keys.length <= TILE_CACHE_MAX) return;
  const excess = keys.length - TILE_CACHE_MAX;
  for (let i = 0; i < excess; i++) await cache.delete(keys[i]);
}

function keepViewedTile(req, res) {
  return caches.open(TILE_CACHE)
    .then((cache) => cache.put(tileKey(req.url), res))
    .then(() => {
      if (++tilesSinceTrim < TRIM_EVERY) return;
      tilesSinceTrim = 0;
      return trimTileCache();
    })
    .catch(() => {});
}

// A tile from either cache, the saved areas first. ignoreVary: the page saves
// areas with a plain fetch while the map asks with an <img>, and the address
// alone says which tile it is.
async function cachedTile(url) {
  const key = tileKey(typeof url === 'string' ? url : url.url);
  for (const name of [SAVED_TILE_CACHE, TILE_CACHE]) {
    const cache = await caches.open(name);
    const hit = await cache.match(key, { ignoreVary: true });
    if (hit) return hit;
  }
  return undefined;
}

async function tileResponse(req) {
  const hit = await cachedTile(req);
  if (hit) return hit;
  try {
    const res = await fetch(req);
    // Only real tiles are kept: an error page saved here would stand in for
    // the tile for good. An opaque reply (a request made without CORS)
    // cannot be checked, so it is kept as before.
    if (res.ok || res.type === 'opaque') keepViewedTile(req, res.clone());
    return res;
  } catch (err) {
    // No signal. Tiles seen before the map switched to high-density ones
    // were stored without "&scale=2"; a softer tile beats a grey square.
    const plain = req.url.replace(/&scale=2(?=&|$)/, '');
    if (plain !== req.url) {
      const old = await cachedTile(plain);
      if (old) return old;
    }
    return Response.error();
  }
}

// Network first, but never wait long for it. With no signal at all fetch
// fails at once; with one bar on a ridge it can hang for a minute, and the app
// sat on a blank screen. After NET_WAIT_MS the saved copy answers instead, and
// the network reply, if it ever comes, still refreshes the cache for next time.
const NET_WAIT_MS = 3000;

function networkFirst(req, fallback) {
  // no-cache: ask the server every time (a cheap 304 when nothing changed).
  // Through the HTTP cache, a page published a minute ago kept coming back
  // old for up to ten minutes, which looked like the update had not worked.
  let fresh = req;
  try { fresh = new Request(req, { cache: 'no-cache' }); } catch (e) { fresh = req; }
  const network = fetch(fresh).then((res) => {
    if (res.ok) {
      const copy = res.clone();
      caches.open(CACHE_NAME).then((c) => c.put(req, copy)).catch(() => {});
    }
    return res;
  });
  network.catch(() => {});   // a late failure after the cache answered is fine
  const saved = () => caches.match(req).then((r) => r || (fallback ? caches.match(fallback) : undefined));
  const timer = new Promise((resolve) => setTimeout(resolve, NET_WAIT_MS))
    .then(saved)
    .then((r) => r || network);
  return Promise.race([network.catch(() => saved().then((r) => r || timer)), timer])
    .then((r) => r || Response.error())
    .catch(() => Response.error());
}

self.addEventListener('fetch', (e) => {
  const req = e.request;

  if (req.method !== 'GET') return;

  // Firmware files and anything the page asked for without a cache go
  // straight to the network. Served cache-first, a just-published
  // firmware.json stayed stale: the app showed the old version and handed the
  // device the OLD SHA-256 for the NEW image, so the update was refused.
  if (req.cache === 'no-store' || /\/flasher\//.test(req.url)) return;

  // --- imaginile hartii: din cache daca exista, altfel de pe retea si retinute ---
  let reqUrl = null;
  try { reqUrl = new URL(req.url); } catch (err) { reqUrl = null; }

  if (reqUrl && isTileRequest(reqUrl)) {
    e.respondWith(tileResponse(req));
    return;
  }

  // The app's offline maps (/map/<id>.pmtiles): already on the phone, read
  // in byte ranges, which a cache cannot hold. Straight through.
  if (reqUrl && reqUrl.origin === self.location.origin && /^\/map\/[^/]+\.pmtiles$/.test(reqUrl.pathname)) return;

  const isDocument =
    req.mode === 'navigate' ||
    (req.headers.get('accept') || '').includes('text/html');

  if (isDocument) {
    // Network-first: userul primeste mereu ultima versiune cand are internet.
    e.respondWith(networkFirst(req, './glyph.html'));
    return;
  }

  // The app's own files (styles, code, icons): network first, cache when
  // offline. Now that the page is split, cache-first here would pair a fresh
  // glyph.html with the previous glyph.js after every update.
  if (reqUrl && reqUrl.origin === self.location.origin) {
    e.respondWith(networkFirst(req));
    return;
  }

  // Libraries from a CDN (Leaflet), versioned in their URL: cache-first,
  // refreshed in the background.
  e.respondWith(
    caches.match(req).then((cached) => {
      const network = fetch(req)
        .then((res) => {
          const copy = res.clone();
          caches.open(CACHE_NAME).then((c) => c.put(req, copy)).catch(() => {});
          return res;
        })
        .catch(() => cached);
      return cached || network;
    })
  );
});

self.addEventListener('notificationclick', function (event) {
  event.notification.close();
  const tab = event.notification.data && event.notification.data.tab;
  event.waitUntil(
    clients.matchAll({ type: 'window', includeUncontrolled: true }).then((windowClients) => {
      for (const client of windowClients) {
        if (client.url && 'focus' in client) {
          if (tab) client.postMessage({ type: 'open-tab', tab });
          return client.focus();
        }
      }
      // FIX: deschidea '/', care nu e neaparat aplicatia (ex. GitHub Pages
      // serveste proiectul dintr-un subfolder). Acum deschide pagina corecta.
      if (clients.openWindow) return clients.openWindow('./glyph.html');
    })
  );
});
