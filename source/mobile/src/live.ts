// What the ongoing notification shows (modules/glyph-live), kept up to date
// from two sources: the device's own lines, which arrive here even while the
// page is paused in the background, and GlyphNative.live() from the page,
// which knows more (the drawn route's name, its own recording). Whichever
// spoke last about a field wins.

import { GlyphLive, type LiveState } from '../modules/glyph-live';

const MIN_GAP_MS = 1000;        // Android drops notification updates that come faster
const TRACK_KEEP = 600;         // points remembered for the picture
const TRACK_SHOWN = 64;
// After the link drops, how long the notification waits for it to come back
// before it goes: longer while a recording or route is under way.
const LOST_GRACE_MS = 2 * 60_000;
const LOST_GRACE_TRIP_MS = 10 * 60_000;

type Point = [number, number];

function metres(a: Point, b: Point) {
  const k = Math.cos((a[0] + b[0]) * Math.PI / 360);
  const dy = (b[0] - a[0]) * 111_320;
  const dx = (b[1] - a[1]) * 111_320 * k;
  return Math.sqrt(dx * dx + dy * dy);
}

// At most `n` points, evenly spread, always keeping the first and the last.
function thin(pts: Point[], n: number): Point[] {
  if (pts.length <= n) return pts;
  const out: Point[] = [];
  for (let i = 0; i < n; i++) out.push(pts[Math.round(i * (pts.length - 1) / (n - 1))]);
  return out;
}

export class Live {
  private s: LiveState = { v: 1, link: 'off' };
  private track: Point[] = [];
  private lastFix: { p: Point; at: number } | null = null;
  private sentAt = 0;
  private pending: ReturnType<typeof setTimeout> | null = null;
  private lostTimer: ReturnType<typeof setTimeout> | null = null;

  get state(): Readonly<LiveState> { return this.s; }
  get available() { return !!GlyphLive; }

  /** The link to GLYPH is up (a new one, or back after a drop). */
  connected(device: string | null) {
    this.clearLost();
    const back = this.s.link === 'reconnecting';
    // Back after a drop: the trip goes on. A new link starts clean.
    this.s = back ? { ...this.s, link: 'connected' } : { v: 1, link: 'connected' };
    if (!back) { this.track = []; this.lastFix = null; }
    if (device) this.s.device = device;
    this.push(true);
  }

  /** The link dropped without being asked to. */
  lost() {
    if (this.s.link !== 'connected') return;
    this.s = { ...this.s, link: 'reconnecting' };
    this.clearLost();
    const busy = this.s.rec || !!this.s.route || this.s.sos;
    this.lostTimer = setTimeout(() => this.off(), busy ? LOST_GRACE_TRIP_MS : LOST_GRACE_MS);
    this.push(true);
  }

  /** Disconnected on purpose, or the page went away: the notification goes. */
  off() {
    this.clearLost();
    if (this.pending) { clearTimeout(this.pending); this.pending = null; }
    const was = this.s.link;
    this.s = { v: 1, link: 'off' };
    this.track = [];
    this.lastFix = null;
    if (was !== 'off') GlyphLive?.stop();
  }

  /** GlyphNative.live(state) from the page. */
  fromPage(p: Partial<LiveState> | null | undefined) {
    if (!p || typeof p !== 'object') return;
    if (p.link === 'off') { this.off(); return; }
    if (this.s.link === 'off' && p.link !== 'connected') return;   // nothing linked: nothing to show
    if (p.link === 'connected' && this.s.link !== 'connected') { this.connected(p.device ?? null); }
    if (p.link === 'reconnecting') { this.lost(); }
    const { v, link, track, ...rest } = p;
    for (const [k, val] of Object.entries(rest)) {
      if (val !== undefined) (this.s as any)[k] = val;
    }
    if (Array.isArray(track)) this.track = track.filter(q => Array.isArray(q) && q.length >= 2).slice(-TRACK_KEEP) as Point[];
    this.push();
  }

  /** One line from the device (already decoded and trimmed). */
  fromLine(line: string) {
    if (this.s.link === 'off') return;
    const s = this.s;
    const colon = line.indexOf(':');
    const key = colon > 0 ? line.slice(0, colon) : line;
    const val = colon > 0 ? line.slice(colon + 1).trim() : '';
    switch (key) {
      case 'SYS_BATT': { const n = parseInt(val, 10); if (!isNaN(n)) s.battery = n; break; }
      case 'SYS_CHG': s.charging = val === '1'; break;
      case 'SYS_SATS': { const n = parseInt(val, 10); if (!isNaN(n)) s.sats = n; break; }
      case 'SYS_GPS': this.gps(val); break;
      case 'SYS_REC': this.rec(val === '1', null); break;
      case 'SYS_TRIP': {
        const [r, d, t] = val.split('|').map(Number);
        this.rec(r === 1, r === 1 && isFinite(t) ? Date.now() - t * 1000 : null);
        if (r === 1 && isFinite(d)) s.distM = d;
        break;
      }
      case 'SYS_ROUTE': {
        if (!val) { s.route = null; break; }
        const [name, total, left, off] = val.split('|');
        const totalM = Number(total);
        if (!isFinite(totalM) || totalM <= 0) break;
        // Left is empty while GLYPH has no position yet: the whole route is left.
        s.route = { name: name || 'Route', totalM, leftM: left ? Number(left) || 0 : totalM, offM: Number(off) || 0 };
        break;
      }
      case 'SYS_SOS': s.sos = (parseInt(val, 10) || 0) > 0; break;
      default: {
        if (line.startsWith('SYS_') || line.startsWith('[TX') || line.startsWith('[SYS]')) return;
        // A message heard on the radio: "[time] NAME: text".
        const m = line.match(/^\[[^\]]*\]\s*([^:]{1,24}):\s*(.+)$/);
        if (!m) return;
        s.lastMsg = { from: m[1].trim(), text: m[2].slice(0, 120), at: Date.now() };
      }
    }
    this.push();
  }

  private rec(on: boolean, startedAt: number | null) {
    const s = this.s;
    if (on && !s.rec) {
      s.rec = true;
      s.recStartedAt = startedAt ?? Date.now();
      s.distM = 0;
      this.track = s.pos ? [s.pos as Point] : [];
    } else if (on && startedAt) {
      // The device's own clock of the recording: steadier than ours.
      if (!s.recStartedAt || Math.abs(s.recStartedAt - startedAt) > 5000) s.recStartedAt = startedAt;
    } else if (!on && s.rec) {
      s.rec = false;
      s.recStartedAt = null;
      s.speedKmh = null;
    }
  }

  private gps(val: string) {
    const s = this.s;
    if (val.includes('NO FIX')) { s.fix = false; s.speedKmh = null; return; }
    const [lat, lng] = val.split(',').map(Number);
    if (!isFinite(lat) || !isFinite(lng) || Math.abs(lat) > 90 || Math.abs(lng) > 180) return;
    const p: Point = [lat, lng];
    const now = Date.now();
    s.fix = true;
    s.pos = p;
    if (this.lastFix) {
      const dt = (now - this.lastFix.at) / 1000;
      const d = metres(this.lastFix.p, p);
      if (dt >= 2) {
        // Under 3 m in a telemetry tick is GPS wander, not walking.
        const v = d < 3 ? 0 : (d / dt) * 3.6;
        s.speedKmh = s.speedKmh == null ? v : s.speedKmh * 0.6 + v * 0.4;
      }
    }
    this.lastFix = { p, at: now };
    if (s.rec) {
      const last = this.track[this.track.length - 1];
      if (!last || metres(last, p) >= 4) {
        this.track.push(p);
        if (this.track.length > TRACK_KEEP) this.track.splice(0, this.track.length - TRACK_KEEP);
      }
    }
  }

  private clearLost() {
    if (this.lostTimer) { clearTimeout(this.lostTimer); this.lostTimer = null; }
  }

  // Paced: at most one update a second, the latest state always gets out.
  private push(now = false) {
    if (!GlyphLive || this.s.link === 'off') return;
    const wait = now ? 0 : Math.max(0, this.sentAt + MIN_GAP_MS - Date.now());
    if (wait === 0) {
      if (this.pending) { clearTimeout(this.pending); this.pending = null; }
      this.send();
    } else if (!this.pending) {
      this.pending = setTimeout(() => { this.pending = null; this.send(); }, wait);
    }
  }

  private send() {
    if (!GlyphLive || this.s.link === 'off') return;
    this.sentAt = Date.now();
    try {
      GlyphLive.update({ ...this.s, track: thin(this.track, TRACK_SHOWN) });
    } catch { /* the notification is a convenience: never let it break the link */ }
  }
}
