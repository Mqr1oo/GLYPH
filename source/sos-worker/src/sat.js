// Opening the 16-byte report a GLYPH sends through a satellite modem. The
// firmware side is Arduino/glyph_sat_core.h: 12 bytes of report (little-endian)
// plus the check bytes "GLY1", encrypted as one AES-128 block.

export const TYPES = { 1: 'sos', 2: 'ok', 3: 'cancel', 4: 'checkin' };
const CHECK = [0x47, 0x4c, 0x59, 0x31];   // "GLY1"
const FIX_BIT = 0x80;

export function hexToBytes(hex) {
  const clean = String(hex || '').trim().toLowerCase();
  if (!/^([0-9a-f]{2})*$/.test(clean)) return null;
  const out = new Uint8Array(clean.length / 2);
  for (let i = 0; i < out.length; i++) out[i] = parseInt(clean.substr(i * 2, 2), 16);
  return out;
}

// WebCrypto has no bare AES (ECB). One block is decrypted with CBC and a zero
// IV instead: a second block is appended that decrypts to a full block of
// padding, so CBC accepts the data and hands back exactly D(block).
async function decryptBlock(keyBytes, block) {
  const key = await crypto.subtle.importKey('raw', keyBytes, { name: 'AES-CBC' }, false, ['encrypt', 'decrypt']);
  const iv = new Uint8Array(16);
  const x = new Uint8Array(16);
  for (let i = 0; i < 16; i++) x[i] = block[i] ^ 16;
  const tail = new Uint8Array(await crypto.subtle.encrypt({ name: 'AES-CBC', iv }, key, x)).slice(0, 16);
  const both = new Uint8Array(32);
  both.set(block);
  both.set(tail, 16);
  return new Uint8Array(await crypto.subtle.decrypt({ name: 'AES-CBC', iv }, key, both));
}

// The report, or null when the 16 bytes weren't sealed with this key or were
// changed on the way.
export async function openReport(keyBytes, block) {
  if (!keyBytes || keyBytes.length !== 16 || !block || block.length !== 16) return null;
  const plain = await decryptBlock(keyBytes, block);
  for (let i = 0; i < 4; i++) if (plain[12 + i] !== CHECK[i]) return null;
  const v = new DataView(plain.buffer, plain.byteOffset, 12);
  const battery = v.getUint8(11);
  return {
    lat: v.getInt32(0, true) / 1e6,
    lon: v.getInt32(4, true) / 1e6,
    counter: v.getUint16(8, true),
    type: TYPES[v.getUint8(10)] || 'unknown',
    battery: battery & 0x7f,
    fix: (battery & FIX_BIT) !== 0,
  };
}

const HEADLINE = {
  sos: '🆘 SOS from GLYPH',
  ok: '✅ GLYPH: I\'m OK',
  cancel: '↩️ GLYPH: SOS cancelled, it was a mistake',
  checkin: '📍 GLYPH check-in',
  unknown: 'GLYPH report',
};

// via: { name, imei, time, estimate: {lat, lon, cepKm} } from the modem's
// network, all optional.
export function formatAlert(r, via = {}) {
  const lat = r.lat.toFixed(6), lon = r.lon.toFixed(6);
  const lines = [HEADLINE[r.type] || HEADLINE.unknown];
  if (via.device) lines.push(via.device);
  lines.push(r.fix ? `Position: ${lat}, ${lon}` : `Last known position (no GPS fix now): ${lat}, ${lon}`);
  lines.push(`https://maps.google.com/?q=${lat},${lon}`);
  if (via.estimate && Number.isFinite(via.estimate.lat) && Number.isFinite(via.estimate.lon)) {
    const cep = Number.isFinite(via.estimate.cepKm) ? ` (within about ${via.estimate.cepKm} km)` : '';
    lines.push(`${via.name || 'Satellite network'} places the sender at ${via.estimate.lat}, ${via.estimate.lon}${cep}`);
  }
  lines.push(`Battery ${r.battery}% · report #${r.counter}`);
  const sent = [via.time && `${via.time} UTC`, via.name && `via ${via.name}`, via.imei && `IMEI …${String(via.imei).slice(-4)}`]
    .filter(Boolean).join(' · ');
  if (sent) lines.push(sent);
  return lines.join('\n');
}

// Short, plain text for an SMS.
export function formatSms(r) {
  const lat = r.lat.toFixed(6), lon = r.lon.toFixed(6);
  const what = { sos: 'SOS', ok: 'I am OK', cancel: 'SOS cancelled', checkin: 'Check-in' }[r.type] || 'Report';
  return `GLYPH ${what}: ${lat},${lon}${r.fix ? '' : ' (last known)'} https://maps.google.com/?q=${lat},${lon} bat ${r.battery}%`;
}
