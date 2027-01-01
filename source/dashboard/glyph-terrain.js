// glyph-terrain.js - the relief on GLYPH's map.
//
// When a route goes to GLYPH, the app draws the contour lines of its area
// first and sends them with it, in the same send, as terrain.glc (the format is described in
// Arduino/glyph_map_core.h). GLYPH draws them dotted under the route, so the
// e-ink map shows the ridges and valleys the way a paper map does.
//
// Heights come from Terrain Tiles (AWS Open Data, Terrarium encoding): free,
// no key. It needs internet once, when the route is sent; GLYPH keeps the
// result. With no internet, or flat ground, nothing is sent and nothing is said.

const TERRAIN_TILES = 'https://s3.amazonaws.com/elevation-tiles-prod/terrarium/';
const TERRAIN_MAX_BYTES = 16384;      // TERRAIN_MAX_BYTES in glyph_config.h
const TERRAIN_GRID = 180;             // height samples along the longer side
const TERRAIN_NICE = [5, 10, 20, 25, 50, 100, 200, 250, 500, 1000];
// GLYPH's map area: 220 x 122 pixels. The relief covers it whole, and its
// lines must stay this many pixels apart or the dots run into grey noise.
const TERRAIN_SCREEN_W = 220, TERRAIN_SCREEN_H = 122;
const TERRAIN_MIN_GAP_PX = 4;

// The route's box with room around it, widened to the shape of GLYPH's map
// area: GLYPH shows the whole route centred, and relief that stopped at the
// route's own box left the sides of the screen empty.
function terrainBox(points) {
    let s = 90, n = -90, w = 180, e = -180;
    for (const p of points) {
        if (p.lat < s) s = p.lat;
        if (p.lat > n) n = p.lat;
        if (p.lng < w) w = p.lng;
        if (p.lng > e) e = p.lng;
    }
    const cos = Math.max(0.2, Math.cos((s + n) / 2 * Math.PI / 180));
    let padLat = Math.max((n - s) * 0.25, 0.012);
    let padLon = Math.max((e - w) * 0.25, 0.012 / cos);
    const aspect = TERRAIN_SCREEN_W / TERRAIN_SCREEN_H;
    const wide = (e - w + 2 * padLon) * cos, tall = n - s + 2 * padLat;
    if (wide < aspect * tall) padLon += (aspect * tall - wide) / cos / 2;
    else padLat += (wide / aspect - tall) / 2;
    return {
        s: Math.max(-85, s - padLat), n: Math.min(85, n + padLat),
        w: Math.max(-180, w - padLon), e: Math.min(180, e + padLon), cos,
    };
}

// Web Mercator, in pixels of the whole world at zoom z.
function terrainWorldPx(lat, lon, z) {
    const size = 256 * Math.pow(2, z);
    const r = lat * Math.PI / 180;
    return {
        x: (lon + 180) / 360 * size,
        y: (1 - Math.log(Math.tan(r) + 1 / Math.cos(r)) / Math.PI) / 2 * size,
    };
}

async function terrainTile(z, x, y) {
    // no-store: straight past the service worker, which would otherwise keep
    // every height tile ever fetched. GLYPH keeps the result, not the tiles.
    const res = await fetch(TERRAIN_TILES + z + '/' + x + '/' + y + '.png', { cache: 'no-store' });
    if (!res.ok) throw new Error('tile ' + res.status);
    const bmp = await createImageBitmap(await res.blob(), { colorSpaceConversion: 'none', premultiplyAlpha: 'none' });
    const c = document.createElement('canvas');
    c.width = 256; c.height = 256;
    const g = c.getContext('2d', { willReadFrequently: true });
    g.drawImage(bmp, 0, 0);
    if (bmp.close) bmp.close();
    const px = g.getImageData(0, 0, 256, 256).data;
    const h = new Float32Array(256 * 256);
    for (let i = 0; i < h.length; i++) h[i] = px[i * 4] * 256 + px[i * 4 + 1] + px[i * 4 + 2] / 256 - 32768;
    return h;
}

// A grid of heights over the box, north row first.
async function terrainGrid(box) {
    const spanX = (box.e - box.w) * box.cos, spanY = box.n - box.s;
    const gw = spanX >= spanY ? TERRAIN_GRID : Math.max(24, Math.round(TERRAIN_GRID * spanX / spanY));
    const gh = spanY >= spanX ? TERRAIN_GRID : Math.max(24, Math.round(TERRAIN_GRID * spanY / spanX));

    // The zoom where the box is about 1.5 height pixels per grid sample, and
    // never more than 16 tiles to fetch.
    let z = Math.ceil(Math.log2(1.5 * gw * 360 / (256 * (box.e - box.w))));
    z = Math.max(6, Math.min(14, z));
    let a, b, tx0, tx1, ty0, ty1;
    for (;;) {
        a = terrainWorldPx(box.n, box.w, z);
        b = terrainWorldPx(box.s, box.e, z);
        tx0 = Math.floor(a.x / 256); tx1 = Math.floor((b.x - 1e-6) / 256);
        ty0 = Math.floor(a.y / 256); ty1 = Math.floor((b.y - 1e-6) / 256);
        if ((tx1 - tx0 + 1) * (ty1 - ty0 + 1) <= 16 || z <= 6) break;
        z--;
    }
    const tiles = new Map();
    const jobs = [];
    for (let ty = ty0; ty <= ty1; ty++) {
        for (let tx = tx0; tx <= tx1; tx++) {
            jobs.push(terrainTile(z, tx, ty).then((h) => tiles.set(tx + ',' + ty, h)));
        }
    }
    await Promise.all(jobs);

    const at = (x, y) => {
        const tx = Math.floor(x / 256), ty = Math.floor(y / 256);
        const t = tiles.get(tx + ',' + ty);
        if (!t) return NaN;
        const ix = Math.min(255, Math.max(0, Math.floor(x - tx * 256)));
        const iy = Math.min(255, Math.max(0, Math.floor(y - ty * 256)));
        return t[iy * 256 + ix];
    };
    const raw = new Float32Array(gw * gh);
    for (let j = 0; j < gh; j++) {
        const lat = box.n - (j / (gh - 1)) * (box.n - box.s);
        for (let i = 0; i < gw; i++) {
            const lon = box.w + (i / (gw - 1)) * (box.e - box.w);
            const p = terrainWorldPx(lat, lon, z);
            // bilinear between the four nearest height pixels
            const x = p.x - 0.5, y = p.y - 0.5;
            const x0 = Math.floor(x), y0 = Math.floor(y), fx = x - x0, fy = y - y0;
            const v = at(x0, y0) * (1 - fx) * (1 - fy) + at(x0 + 1, y0) * fx * (1 - fy)
                    + at(x0, y0 + 1) * (1 - fx) * fy + at(x0 + 1, y0 + 1) * fx * fy;
            raw[j * gw + i] = v;
        }
    }
    // One pass of a 3x3 blur: height data is noisy at this scale, and the
    // noise would draw as jagged wiggles on every line.
    const grid = new Float32Array(gw * gh);
    for (let j = 0; j < gh; j++) {
        for (let i = 0; i < gw; i++) {
            let sum = 0, n = 0;
            for (let dj = -1; dj <= 1; dj++) {
                for (let di = -1; di <= 1; di++) {
                    const ii = i + di, jj = j + dj;
                    if (ii < 0 || jj < 0 || ii >= gw || jj >= gh) continue;
                    const v = raw[jj * gw + ii];
                    if (Number.isFinite(v)) { sum += v; n++; }
                }
            }
            grid[j * gw + i] = n ? sum / n : NaN;
        }
    }
    return { grid, gw, gh };
}

// Marching squares for one height: segments between cell edges, joined into
// lines. A crossing is named by its edge, so the two cells sharing an edge
// meet at exactly the same point and the lines join without gaps.
function terrainLevel(grid, gw, gh, level) {
    const pts = new Map();          // edge key -> [x, y]
    const adj = new Map();          // edge key -> neighbour keys
    const v = (i, j) => grid[j * gw + i];
    const cross = (key, x0, y0, v0, x1, y1, v1) => {
        if (!pts.has(key)) {
            const t = (level - v0) / (v1 - v0);
            pts.set(key, [x0 + (x1 - x0) * t, y0 + (y1 - y0) * t]);
        }
        return key;
    };
    const link = (k1, k2) => {
        if (!adj.has(k1)) adj.set(k1, []);
        if (!adj.has(k2)) adj.set(k2, []);
        adj.get(k1).push(k2);
        adj.get(k2).push(k1);
    };
    for (let j = 0; j < gh - 1; j++) {
        for (let i = 0; i < gw - 1; i++) {
            const a = v(i, j), b = v(i + 1, j), c = v(i + 1, j + 1), d = v(i, j + 1);
            if (!(Number.isFinite(a) && Number.isFinite(b) && Number.isFinite(c) && Number.isFinite(d))) continue;
            const idx = (a >= level ? 8 : 0) | (b >= level ? 4 : 0) | (c >= level ? 2 : 0) | (d >= level ? 1 : 0);
            if (idx === 0 || idx === 15) continue;
            const T = () => cross('h' + i + ',' + j, i, j, a, i + 1, j, b);
            const R = () => cross('v' + (i + 1) + ',' + j, i + 1, j, b, i + 1, j + 1, c);
            const B = () => cross('h' + i + ',' + (j + 1), i, j + 1, d, i + 1, j + 1, c);
            const L = () => cross('v' + i + ',' + j, i, j, a, i, j + 1, d);
            const centre = (a + b + c + d) / 4 >= level;
            switch (idx) {
                case 1: case 14: link(L(), B()); break;
                case 2: case 13: link(B(), R()); break;
                case 3: case 12: link(L(), R()); break;
                case 4: case 11: link(T(), R()); break;
                case 6: case 9:  link(T(), B()); break;
                case 7: case 8:  link(L(), T()); break;
                case 5:  if (centre) { link(L(), T()); link(B(), R()); } else { link(L(), B()); link(T(), R()); } break;
                case 10: if (centre) { link(T(), R()); link(L(), B()); } else { link(L(), T()); link(B(), R()); } break;
            }
        }
    }
    // Walk the graph: open lines from their ends first, then the closed rings.
    const used = new Set();
    const lines = [];
    const walk = (start) => {
        const line = [pts.get(start)];
        used.add(start);
        let cur = start;
        for (;;) {
            const next = (adj.get(cur) || []).find((k) => !used.has(k));
            if (next === undefined) break;
            used.add(next);
            line.push(pts.get(next));
            cur = next;
        }
        // a ring: close it on its first point
        if (line.length > 2 && (adj.get(cur) || []).includes(start)) line.push(line[0]);
        return line;
    };
    for (const [k, n] of adj) if (n.length === 1 && !used.has(k)) lines.push(walk(k));
    for (const k of adj.keys()) if (!used.has(k)) lines.push(walk(k));
    return lines;
}

// Douglas-Peucker, in grid cells.
function terrainSimplify(line, tol) {
    if (line.length < 3) return line;
    const keep = new Uint8Array(line.length);
    keep[0] = keep[line.length - 1] = 1;
    const stack = [[0, line.length - 1]];
    while (stack.length) {
        const [s, e] = stack.pop();
        const [x1, y1] = line[s], [x2, y2] = line[e];
        const dx = x2 - x1, dy = y2 - y1, len = Math.hypot(dx, dy);
        let best = -1, bestD = tol;
        for (let i = s + 1; i < e; i++) {
            const [x, y] = line[i];
            const d = len > 1e-9 ? Math.abs(dy * x - dx * y + x2 * y1 - y2 * x1) / len : Math.hypot(x - x1, y - y1);
            if (d > bestD) { bestD = d; best = i; }
        }
        if (best > 0) { keep[best] = 1; stack.push([s, best], [best, e]); }
    }
    return line.filter((_, i) => keep[i]);
}

function terrainLength(line) {
    let l = 0;
    for (let i = 1; i < line.length; i++) l += Math.hypot(line[i][0] - line[i - 1][0], line[i][1] - line[i - 1][1]);
    return l;
}

// Contours at a round interval: about twenty levels at most, and never so
// close that, on GLYPH's 220-pixel-wide map, two lines on a typical slope
// (the median steepness) sit less than TERRAIN_MIN_GAP_PX apart.
// Every fifth line is an index contour. Coarser until the file fits.
function terrainContours(grid, gw, gh) {
    let lo = Infinity, hi = -Infinity;
    for (const v of grid) if (Number.isFinite(v)) { if (v < lo) lo = v; if (v > hi) hi = v; }
    if (!Number.isFinite(lo) || hi - lo < 15) return null;       // flat: nothing worth drawing

    const slopes = [];
    for (let j = 0; j + 1 < gh; j += 2) {
        for (let i = 0; i + 1 < gw; i += 2) {
            const a = grid[j * gw + i], b = grid[j * gw + i + 1], c = grid[(j + 1) * gw + i];
            if (Number.isFinite(a) && Number.isFinite(b) && Number.isFinite(c)) slopes.push(Math.hypot(b - a, c - a));
        }
    }
    slopes.sort((x, y) => x - y);
    const perCell = slopes.length ? slopes[Math.floor(slopes.length * 0.5)] : 0;   // metres per grid cell
    const pxPerCell = TERRAIN_SCREEN_W / (gw - 1);
    const minStep = Math.max((hi - lo) / 20, TERRAIN_MIN_GAP_PX * perCell / pxPerCell);
    let ni = TERRAIN_NICE.findIndex((n) => n >= minStep);
    if (ni < 0) ni = TERRAIN_NICE.length - 1;
    let tol = 0.6;
    for (let attempt = 0; attempt < 12; attempt++) {
        const step = TERRAIN_NICE[ni];
        const out = [];
        let bytes = 22;
        for (let level = Math.ceil(lo / step) * step; level <= hi; level += step) {
            for (const raw of terrainLevel(grid, gw, gh, level)) {
                if (terrainLength(raw) < 5) continue;                  // specks
                const line = terrainSimplify(raw, tol);
                if (line.length < 2 || line.length > 65535) continue;
                out.push({ level, index: level % (step * 5) === 0, line });
                bytes += 5 + 4 * line.length;
            }
        }
        if (bytes <= TERRAIN_MAX_BYTES) return { lines: out, step };
        if (tol < 1.4) tol *= 1.5;
        else if (ni < TERRAIN_NICE.length - 1) { ni++; tol = 0.6; }
        else return null;
    }
    return null;
}

function terrainEncode(box, c, gw, gh) {
    let size = 22;
    for (const l of c.lines) size += 5 + 4 * l.line.length;
    const buf = new ArrayBuffer(size);
    const dv = new DataView(buf);
    [71, 76, 67, 49].forEach((ch, i) => dv.setUint8(i, ch));       // "GLC1"
    dv.setFloat32(4, box.s, true);
    dv.setFloat32(8, box.w, true);
    dv.setFloat32(12, box.n, true);
    dv.setFloat32(16, box.e, true);
    dv.setUint16(20, c.lines.length, true);
    // The box GLYPH reads back is the float32 one: quantize against it.
    const s = dv.getFloat32(4, true), w = dv.getFloat32(8, true);
    const n = dv.getFloat32(12, true), e = dv.getFloat32(16, true);
    const q = (v) => Math.max(0, Math.min(65535, Math.round(v * 65535)));
    let at = 22;
    for (const l of c.lines) {
        dv.setUint8(at, l.index ? 1 : 0);
        dv.setInt16(at + 1, Math.max(-32768, Math.min(32767, Math.round(l.level))), true);
        dv.setUint16(at + 3, l.line.length, true);
        at += 5;
        for (const [gx, gy] of l.line) {
            const lon = box.w + gx / (gw - 1) * (box.e - box.w);
            const lat = box.n - gy / (gh - 1) * (box.n - box.s);
            dv.setUint16(at, q((lon - w) / (e - w)), true);
            dv.setUint16(at + 2, q((lat - s) / (n - s)), true);
            at += 4;
        }
    }
    return new Uint8Array(buf);
}

// The relief for a route, made before the route leaves so both go to GLYPH
// in one send (glyph.js, sendRouteToDevice). Resolves to
//   { bytes, label }   the file and what the progress bar says,
//   { flat: true }     nothing worth drawing,
//   { offline: true }  no heights (no internet, or too slow).
const TERRAIN_MAKE_TIMEOUT_MS = 15000;

async function makeTerrainForRoute(points) {
    if (!points || points.length < 2) return { flat: true };
    const work = (async () => {
        const box = terrainBox(points);
        const { grid, gw, gh } = await terrainGrid(box);
        const c = terrainContours(grid, gw, gh);
        if (!c || !c.lines.length) return { flat: true };
        const bytes = terrainEncode(box, c, gw, gh);
        return {
            bytes,
            label: 'Relief · ' + c.lines.length + ' lines every ' + c.step + ' m · '
                + Math.max(1, Math.round(bytes.length / 1024)) + ' KB',
        };
    })().catch((e) => {
        console.log('[terrain] skipped:', e && e.message);
        return { offline: true };
    });
    const late = new Promise((resolve) => setTimeout(() => resolve({ offline: true }), TERRAIN_MAKE_TIMEOUT_MS));
    return Promise.race([work, late]);
}
