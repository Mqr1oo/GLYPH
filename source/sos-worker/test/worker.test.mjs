// The Worker end to end, with Telegram and Twilio replaced by a recorder.
import test from 'node:test';
import assert from 'node:assert/strict';
import worker from '../src/index.js';

const SEALED = 'a53958aa36da41d1b248470d064e4439';
const ENV = {
  GLYPH_SAT_KEY: 'b9fd66a3c3f8e7e9cee6890cd0dec318',
  WEBHOOK_TOKEN: 'secret-token',
  TELEGRAM_BOT_TOKEN: '123:abc',
  TELEGRAM_CHAT_ID: '-1001',
};

function recordFetch(ok = true) {
  const calls = [];
  globalThis.fetch = async (url, init) => { calls.push({ url: String(url), init }); return new Response('{}', { status: ok ? 200 : 500 }); };
  return calls;
}

const post = (body, token = 'secret-token', type = 'application/json') =>
  new Request(`https://glyph-sos.example/?token=${token}`, {
    method: 'POST',
    headers: { 'content-type': type },
    body: type === 'application/json' ? JSON.stringify(body) : new URLSearchParams(body),
  });

test('a RockBLOCK form webhook becomes a Telegram alert', async () => {
  const calls = recordFetch();
  const res = await worker.fetch(post({ imei: '300434060000123', data: SEALED, transmit_time: '26-10-13 09:41:50',
    iridium_latitude: '45.1', iridium_longitude: '-73.6', iridium_cep: '4' }, 'secret-token', 'application/x-www-form-urlencoded'), ENV);
  assert.equal(res.status, 200);
  assert.equal(calls.length, 1);
  assert.match(calls[0].url, /api\.telegram\.org\/bot123:abc\/sendMessage$/);
  const sent = JSON.parse(calls[0].init.body);
  assert.equal(sent.chat_id, '-1001');
  assert.match(sent.text, /SOS from GLYPH[\s\S]*45\.123456, -73\.654321[\s\S]*via Iridium/);
});

test('JSON with payload_hex works too, and SMS goes out when Twilio is set', async () => {
  const calls = recordFetch();
  const env = { ...ENV, TWILIO_ACCOUNT_SID: 'AC1', TWILIO_AUTH_TOKEN: 't', TWILIO_FROM: '+100', SOS_SMS_TO: '+401,+402' };
  const res = await worker.fetch(post({ payload_hex: SEALED }), env);
  assert.equal(res.status, 200);
  assert.equal(calls.filter((c) => c.url.includes('twilio')).length, 2);
});

test('wrong token, foreign data and a failed delivery', async () => {
  let calls = recordFetch();
  assert.equal((await worker.fetch(post({ payload_hex: SEALED }, 'nope'), ENV)).status, 403);
  assert.equal((await worker.fetch(post({ payload_hex: '00'.repeat(16) }), ENV)).status, 200);
  assert.equal(calls.length, 0, 'nothing is sent for data that is not a GLYPH report');
  calls = recordFetch(false);
  assert.equal((await worker.fetch(post({ payload_hex: SEALED }), ENV)).status, 502, 'the network is asked to try again');
});
