// Satellite watch, once a week (.github/workflows/sat-watch.yml): has a LoRa
// satellite appeared that listens to the ground? That is what a free SOS by
// satellite would need (sos-worker/README.md). The source is SatNOGS DB, the
// open catalogue of amateur satellites: every LoRa transmitter with an uplink
// frequency, alive and active. Each new one opens a GitHub issue that
// mentions the owner, so GitHub sends an email; the issue is also the memory,
// so a satellite is reported once.
//
//   node tools/sat-watch.mjs           check (without GITHUB_TOKEN: only print)
//   node tools/sat-watch.mjs --test    also open a test issue, to see the email arrive

const REPO = process.env.REPO || 'Mqr1oo/GLYPH_';
const OWNER = REPO.split('/')[0];
const TOKEN = process.env.GITHUB_TOKEN;
const TEST = process.argv.includes('--test');

// Already listening when the watch started (2026-10-13), and not relays.
const KNOWN = {
  o3ogjufCfA27bbjNZs3DAT: 'Pleiades-Squared: doar beacon',
  L3N5yP3faeoiTTqjV7jyUW: 'UTNH-Sat: doar raspunde la ping',
};
const RELAY = /store|forward|s&f|digi|repeat|relay|message|bbs|mailbox/i;

const mhz = (hz) => (hz / 1e6).toFixed(3);

async function getJson(url, init = {}) {
  const r = await fetch(url, init);
  if (!r.ok) throw new Error(`${url}: HTTP ${r.status}`);
  return r.json();
}

function gh(path, init = {}) {
  return getJson(`https://api.github.com/repos/${REPO}${path}`, {
    ...init,
    headers: {
      authorization: `Bearer ${TOKEN}`,
      accept: 'application/vnd.github+json',
      'content-type': 'application/json',
      'user-agent': 'glyph-sat-watch',
    },
  });
}

async function openIssue(title, body) {
  if (!TOKEN) {
    console.log(`[no GITHUB_TOKEN, not opened] ${title}\n${body}\n`);
    return;
  }
  const issue = await gh('/issues', { method: 'POST', body: JSON.stringify({ title, body }) });
  console.log('opened', issue.html_url);
}

const all = await getJson('https://db.satnogs.org/api/transmitters/?format=json');
const listening = all.filter((t) => t.alive && t.status === 'active' && t.uplink_low
  && /lora/i.test(`${t.mode} ${t.uplink_mode || ''}`));
console.log(`SatNOGS: ${all.length} transmitters, ${listening.length} LoRa with an uplink`);

let reported = '';
if (TOKEN) {
  const issues = await gh('/issues?state=all&per_page=100&creator=github-actions%5Bbot%5D');
  reported = issues.map((i) => i.body || '').join('\n');
}

for (const t of listening) {
  if (KNOWN[t.uuid] || reported.includes(t.uuid)) continue;
  const sats = await getJson(`https://db.satnogs.org/api/satellites/?format=json&sat_id=${t.sat_id}`);
  const sat = sats[0] || {};
  const name = sat.name || t.sat_id;
  const relay = RELAY.test(t.description || '');
  const ours = t.uplink_low >= 863e6 && t.uplink_low <= 870e6;
  const lines = [
    `@${OWNER} un satelit LoRa nou asculta de la sol.`,
    '',
    `**${name}**${sat.norad_cat_id ? ` (NORAD ${sat.norad_cat_id})` : ''}, ${sat.status || 'stare necunoscuta'}`,
    `- ce scrie la el: ${t.description || '-'}`,
    `- primeste pe ${mhz(t.uplink_low)} MHz (${t.uplink_mode || t.mode}), emite pe ${t.downlink_low ? mhz(t.downlink_low) + ' MHz' : '-'}`,
    `- serviciu: ${t.service || '-'}, coordonare IARU: ${t.iaru_coordination || '-'}`,
    '',
    relay
      ? 'Descrierea vorbeste de retransmitere sau store-and-forward: poate fi satelitul asteptat pentru SOS gratuit prin satelit.'
      : 'Descrierea nu spune ca retransmite mesaje (poate doar comenzi sau ping), dar merita citit.',
    ours
      ? 'Asculta pe 868 MHz, banda lui GLYPH.'
      : 'Nu e pe 868 MHz: ar cere un GLYPH pe alta banda, iar pe 430-440 MHz licenta de radioamator.',
    '',
    `Detalii: https://db.satnogs.org/satellite/${t.sat_id}`,
    '',
    `<sub>sat-watch ${t.uuid}</sub>`,
  ];
  await openIssue(`Satelit LoRa nou care asculta: ${name}${relay ? ' (retransmite?)' : ''}`, lines.join('\n'));
}

if (TEST) {
  await openIssue('Satellite watch e pornit (issue de proba)', [
    `@${OWNER} daca ai primit emailul asta, notificarile merg.`,
    '',
    'In fiecare luni dimineata se verifica SatNOGS DB: orice satelit LoRa nou care asculta de la sol deschide un issue ca acesta, si primesti email.',
    '',
    `Acum: ${listening.length} sateliti LoRa asculta, niciunul nu retransmite mesaje.`,
    ...Object.values(KNOWN).map((k) => `- ${k}`),
    '',
    'Poti inchide issue-ul asta.',
  ].join('\n'));
}
