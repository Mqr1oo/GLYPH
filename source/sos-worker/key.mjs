// The satellite key for a team, the value of the Worker's GLYPH_SAT_KEY
// secret. It is made from the team name exactly as the firmware makes it
// (glyph_crypto.ino getAESKey, then glyph_sat_core.h satDeriveKey).
//
//   node key.mjs "TEAM NAME"            the key
//   node key.mjs "TEAM NAME" --sample   also a sealed test SOS, to try the
//                                       Worker with curl before any GLYPH sends
import crypto from 'node:crypto';

const team = process.argv[2];
if (!team) {
  console.error('usage: node key.mjs "TEAM NAME" [--sample]');
  process.exit(1);
}

function satKey(teamName) {
  const teamKey = crypto.pbkdf2Sync(teamName || 'ALPHA', 'GLYPH-LoRa-KDF-v2', 20000, 32, 'sha256');
  return crypto.createHmac('sha256', teamKey).update('GLYPH-SAT-1').digest().subarray(0, 16);
}

const key = satKey(team);
console.log('GLYPH_SAT_KEY', key.toString('hex'));

if (process.argv.includes('--sample')) {
  const r = Buffer.alloc(16);
  r.writeInt32LE(Math.round(45.427500e6), 0);    // a test point in the Carpathians
  r.writeInt32LE(Math.round(25.391000e6), 4);
  r.writeUInt16LE(1, 8);
  r.writeUInt8(1, 10);                           // SOS
  r.writeUInt8(0x80 | 64, 11);                   // GPS fix, 64 %
  r.write('GLY1', 12, 'ascii');
  const c = crypto.createCipheriv('aes-128-ecb', key, null);
  c.setAutoPadding(false);
  console.log('sample SOS ', Buffer.concat([c.update(r), c.final()]).toString('hex'));
}
