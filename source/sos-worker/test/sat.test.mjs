// node --test sos-worker/test
// The same bytes as test/test_main.cpp (testSatReport), so the firmware and
// this Worker can't drift apart without one of the two failing.
import test from 'node:test';
import assert from 'node:assert/strict';
import { hexToBytes, openReport, formatAlert, formatSms } from '../src/sat.js';

const KEY = hexToBytes('b9fd66a3c3f8e7e9cee6890cd0dec318');   // team "ALPHA"
const SEALED = 'a53958aa36da41d1b248470d064e4439';

test('opens the report the firmware seals', async () => {
  const r = await openReport(KEY, hexToBytes(SEALED));
  assert.deepEqual(r, { lat: 45.123456, lon: -73.654321, counter: 7, type: 'sos', battery: 87, fix: true });
});

test('a changed bit or another key is refused', async () => {
  for (let bit = 0; bit < 128; bit += 13) {
    const b = hexToBytes(SEALED);
    b[bit >> 3] ^= 1 << (bit & 7);
    assert.equal(await openReport(KEY, b), null);
  }
  const other = KEY.slice();
  other[0] ^= 1;
  assert.equal(await openReport(other, hexToBytes(SEALED)), null);
  assert.equal(await openReport(KEY, hexToBytes('00')), null);
  assert.equal(hexToBytes('zz'), null);
});

test('the alert carries the position and a map link', async () => {
  const r = await openReport(KEY, hexToBytes(SEALED));
  const text = formatAlert(r, { name: 'Iridium', imei: '300434060000123', time: '26-10-13 09:41:50',
    estimate: { lat: 45.1, lon: -73.6, cepKm: 4 } });
  assert.match(text, /^🆘 SOS from GLYPH/);
  assert.match(text, /Position: 45\.123456, -73\.654321/);
  assert.match(text, /maps\.google\.com\/\?q=45\.123456,-73\.654321/);
  assert.match(text, /within about 4 km/);
  assert.match(text, /IMEI …0123/);
  assert.match(formatSms(r), /^GLYPH SOS: 45\.123456,-73\.654321 /);
});
