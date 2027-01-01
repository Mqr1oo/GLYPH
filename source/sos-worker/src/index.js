// GLYPH SOS by satellite: the satellite network's webhook calls this Worker
// with the 16 bytes a GLYPH sent; it opens them (src/sat.js) and sends the
// alert to Telegram, and by SMS (Twilio) when that is set up.
//
//   POST /?token=WEBHOOK_TOKEN
//     RockBLOCK (Iridium) webhook, JSON or form: imei, data (hex),
//     transmit_time, iridium_latitude, iridium_longitude, iridium_cep
//     or any sender: {"payload_hex": "..."}
//
// Secrets (wrangler secret put NAME):
//   GLYPH_SAT_KEY        32 hex digits; node key.mjs "TEAM NAME" prints it
//   WEBHOOK_TOKEN        any long random text; also goes in the webhook URL
//   TELEGRAM_BOT_TOKEN   from @BotFather
//   TELEGRAM_CHAT_ID     the group or person to alert; several, comma-separated
// Optional, for SMS:
//   TWILIO_ACCOUNT_SID, TWILIO_AUTH_TOKEN, TWILIO_FROM, SOS_SMS_TO (comma-separated)
// Optional: DEVICE_NAME, a name to show in alerts ("Ana's GLYPH").
import { hexToBytes, openReport, formatAlert, formatSms } from './sat.js';

const enc = new TextEncoder();

function sameText(a, b) {
  const x = enc.encode(String(a)), y = enc.encode(String(b));
  if (x.length !== y.length) return false;
  if (crypto.subtle.timingSafeEqual) return crypto.subtle.timingSafeEqual(x, y);
  let d = 0;
  for (let i = 0; i < x.length; i++) d |= x[i] ^ y[i];
  return d === 0;
}

async function readFields(request) {
  const type = request.headers.get('content-type') || '';
  if (type.includes('application/json')) return await request.json();
  return Object.fromEntries(await request.formData());
}

async function sendTelegram(env, text) {
  const chats = String(env.TELEGRAM_CHAT_ID || '').split(',').map((s) => s.trim()).filter(Boolean);
  if (!env.TELEGRAM_BOT_TOKEN || !chats.length) return null;
  const results = await Promise.all(chats.map((chat_id) =>
    fetch(`https://api.telegram.org/bot${env.TELEGRAM_BOT_TOKEN}/sendMessage`, {
      method: 'POST',
      headers: { 'content-type': 'application/json' },
      body: JSON.stringify({ chat_id, text }),
    }).then((r) => r.ok, () => false)));
  return results.some(Boolean);
}

async function sendSms(env, text) {
  const to = String(env.SOS_SMS_TO || '').split(',').map((s) => s.trim()).filter(Boolean);
  if (!env.TWILIO_ACCOUNT_SID || !env.TWILIO_AUTH_TOKEN || !env.TWILIO_FROM || !to.length) return null;
  const auth = 'Basic ' + btoa(`${env.TWILIO_ACCOUNT_SID}:${env.TWILIO_AUTH_TOKEN}`);
  const url = `https://api.twilio.com/2010-04-01/Accounts/${env.TWILIO_ACCOUNT_SID}/Messages.json`;
  const results = await Promise.all(to.map((To) =>
    fetch(url, {
      method: 'POST',
      headers: { authorization: auth, 'content-type': 'application/x-www-form-urlencoded' },
      body: new URLSearchParams({ To, From: env.TWILIO_FROM, Body: text }),
    }).then((r) => r.ok, () => false)));
  return results.some(Boolean);
}

export default {
  async fetch(request, env) {
    if (request.method !== 'POST') return new Response('GLYPH SOS webhook\n', { status: 405 });
    const token = new URL(request.url).searchParams.get('token') || '';
    if (!env.WEBHOOK_TOKEN || !sameText(token, env.WEBHOOK_TOKEN)) return new Response('forbidden\n', { status: 403 });

    let f;
    try { f = await readFields(request); } catch { return new Response('bad body\n', { status: 400 }); }
    const block = hexToBytes(f.payload_hex ?? f.data);
    const key = hexToBytes(env.GLYPH_SAT_KEY);
    const report = block && block.length === 16 ? await openReport(key, block) : null;
    // Answered 200 all the same: the network retries anything else, and
    // retrying won't make a foreign or damaged message readable.
    if (!report) {
      console.log('not a GLYPH report', f.imei || '', String(f.payload_hex ?? f.data ?? '').slice(0, 64));
      return new Response('ignored\n');
    }

    const estimate = f.iridium_latitude != null
      ? { lat: Number(f.iridium_latitude), lon: Number(f.iridium_longitude), cepKm: Number(f.iridium_cep) }
      : null;
    const via = {
      device: env.DEVICE_NAME,
      name: f.imei ? 'Iridium' : f.network,
      imei: f.imei,
      time: f.transmit_time,
      estimate,
    };
    const tg = await sendTelegram(env, formatAlert(report, via));
    const sms = report.type === 'checkin' ? null : await sendSms(env, formatSms(report));
    console.log('report', report.type, '#' + report.counter, 'telegram', tg, 'sms', sms);

    // Nothing delivered: say so, and the network tries again later.
    if (tg === null && sms === null) return new Response('no alert channel set up\n', { status: 500 });
    if (tg !== true && sms !== true) return new Response('delivery failed\n', { status: 502 });
    return new Response('ok\n');
  },
};
