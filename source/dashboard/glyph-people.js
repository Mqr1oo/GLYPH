// glyph-people.js - the people GLYPH hears on Meshtastic: the radar and the
// list on the Status tab, their dots on the map, and the switch that shows
// this GLYPH on theirs. Loaded after glyph.js, whose globals it uses.
//
// Firmware 01.01.27 and later ("mt" in SYS_CAPS):
//   SYS_NODE:!id|name|short|snr|seconds ago|has key|hops|lat|lon
//   SYS_MTPOS:0|1   whether GLYPH tells the public channel where it is

const people = new Map();          // id -> {id, name, short, snr, at, key, hops, lat, lon}
const peopleMarkers = {};
const PEOPLE_FRESH_MS = 15 * 60 * 1000;
let peopleDrawTimer = null;

// True when the line was ours.
function peopleLine(val) {
    if (val.startsWith('SYS_MTPOS:')) {
        document.getElementById('sw-mtpos').checked = val.substring(10) === '1';
        return true;
    }
    if (val.startsWith('SYS_MTNET:')) {
        document.getElementById('sw-mtnet').checked = val.substring(10) === '1';
        return true;
    }
    if (val === 'SYS_NODES_END') { renderPeople(); return true; }
    if (!val.startsWith('SYS_NODE:')) return false;
    const p = val.substring(9).split('|');
    if (p.length < 7 || !/^![a-f0-9]{8}$/i.test(p[0])) return true;
    const lat = parseFloat(p[7]), lon = parseFloat(p[8]);
    people.set(p[0], {
        id: p[0], name: p[1] || p[0], short: p[2] || p[0].slice(-4), snr: parseFloat(p[3]) || 0,
        at: Date.now() - (parseInt(p[4], 10) || 0) * 1000, key: p[5] === '1',
        hops: parseInt(p[6], 10) || 0,
        lat: isNaN(lat) ? null : lat, lon: isNaN(lon) ? null : lon
    });
    clearTimeout(peopleDrawTimer);              // a burst of lines draws once
    peopleDrawTimer = setTimeout(renderPeople, 120);
    return true;
}

// The firmware said what it can do: show the cards and ask who is around.
function peopleCaps() {
    const on = deviceCaps.has('mt');
    document.getElementById('card-people').classList.toggle('hidden', !on);
    document.getElementById('card-mtpos').classList.toggle('hidden', !on);
    document.getElementById('row-mtnet').classList.toggle('hidden', !deviceCaps.has('mtnet'));
    if (on) setTimeout(() => sendCmd('CMD_NODES', { quiet: true }), 1500);
}

function toggleMtPosition(input) {
    const on = input.checked;
    input.checked = !on;                        // GLYPH answers with SYS_MTPOS
    sendCmd('CMD_MTPOS:' + (on ? 1 : 0));
}

function toggleMtNet(input) {
    const on = input.checked;
    input.checked = !on;                        // GLYPH answers with SYS_MTNET
    sendCmd('CMD_MTNET:' + (on ? 1 : 0));
}

function personWhere(p) {
    if (p.lat === null || !lastDeviceFix) return null;
    const rad = Math.PI / 180, a = lastDeviceFix;
    const y = Math.sin((p.lon - a.lng) * rad) * Math.cos(p.lat * rad);
    const x = Math.cos(a.lat * rad) * Math.sin(p.lat * rad)
            - Math.sin(a.lat * rad) * Math.cos(p.lat * rad) * Math.cos((p.lon - a.lng) * rad);
    const h = Math.sin((p.lat - a.lat) * rad / 2) ** 2
            + Math.cos(a.lat * rad) * Math.cos(p.lat * rad) * Math.sin((p.lon - a.lng) * rad / 2) ** 2;
    return { km: 12742 * Math.asin(Math.sqrt(h)), bearing: (Math.atan2(y, x) / rad + 360) % 360 };
}

function agoText(ms) {
    const s = Math.max(0, Math.round(ms / 1000));
    return s < 60 ? 'now' : s < 3600 ? Math.round(s / 60) + ' min ago' : Math.round(s / 3600) + ' h ago';
}

function personSub(p) {
    const w = personWhere(p), parts = [];
    if (w) {
        const dir = ['N', 'NE', 'E', 'SE', 'S', 'SW', 'W', 'NW'][Math.round(w.bearing / 45) % 8];
        parts.push((w.km < 10 ? w.km.toFixed(1) : Math.round(w.km)) + ' km ' + dir);
    }
    parts.push(p.hops ? 'through ' + p.hops + (p.hops === 1 ? ' relay' : ' relays') : 'heard directly');
    parts.push(agoText(Date.now() - p.at));
    return parts.join(' · ');
}

// Someone with a position sits in their true direction, farther out the
// farther they are (each ring ten times the one inside it). Someone without
// one is a hollow dot at a fixed angle: nearer the middle, the better heard.
function radarPoint(p) {
    const w = personWhere(p);
    let angle, r;
    if (w) {
        angle = w.bearing;
        r = 22 + Math.min(1, Math.max(0, (Math.log10(Math.max(w.km, .1)) + 1) / 3)) * 68;
    } else {
        angle = parseInt(p.id.slice(-4), 16) % 360;
        r = 30 + Math.min(1, Math.max(0, (10 - p.snr) / 30)) * 58;
    }
    const a = (angle - 90) * Math.PI / 180;
    return { x: 100 + r * Math.cos(a), y: 100 + r * Math.sin(a), known: !!w };
}

function renderPeople() {
    const list = [...people.values()].sort((a, b) => b.at - a.at);
    const now = Date.now();
    const fresh = list.filter(p => now - p.at < PEOPLE_FRESH_MS).length;
    document.getElementById('people-count').textContent = list.length ? fresh + ' now' : '';

    document.getElementById('people-dots').innerHTML = list.slice(0, 16).map(p => {
        const c = radarPoint(p);
        return `<g class="pdot${c.known ? '' : ' guess'}${now - p.at > PEOPLE_FRESH_MS ? ' old' : ''}">`
            + `<circle cx="${c.x.toFixed(1)}" cy="${c.y.toFixed(1)}" r="4.5"/>`
            + `<text x="${c.x.toFixed(1)}" y="${(c.y < 32 ? c.y + 14 : c.y - 8).toFixed(1)}">${escapeHtml(p.short)}</text></g>`;
    }).join('');

    const box = document.getElementById('people-list');
    box.textContent = '';
    if (!list.length) {
        box.innerHTML = '<div class="people-empty">Nobody heard yet. A node speaks up every few hours, '
            + 'or as soon as someone writes.</div>';
    }
    list.slice(0, 12).forEach(p => {
        const b = document.createElement('button');
        b.className = 'action';
        const bars = p.snr > 0 ? 4 : p.snr > -7 ? 3 : p.snr > -14 ? 2 : 1;
        b.innerHTML = `<span class="bars b${bars}" aria-hidden="true"><i></i><i></i><i></i><i></i></span>`
            + `<span>${escapeHtml(p.name)}<span class="sub">${escapeHtml(p.id)} · ${escapeHtml(personSub(p))}</span></span>`;
        b.setAttribute('aria-label', 'Private message to ' + p.name);
        b.addEventListener('click', () => { switchTab('tab-comms'); startDirectMessage(p.id); });
        box.appendChild(b);
    });
    if (fieldEl('people-dialog').open) drawContacts();
    if (directId) syncComposer();
    drawPeopleOnMap(list);
}

function drawPeopleOnMap(list) {
    if (typeof map === 'undefined' || !map) return;
    list.forEach(p => {
        if (p.lat === null) return;
        const old = Date.now() - p.at > PEOPLE_FRESH_MS;
        const icon = L.divIcon({ className: '', iconSize: [13, 26], iconAnchor: [6.5, 6.5],
            html: `<div class="person-pin${old ? ' old' : ''}"><i></i><span>${escapeHtml(p.short)}</span></div>` });
        if (peopleMarkers[p.id]) peopleMarkers[p.id].setLatLng([p.lat, p.lon]).setIcon(icon);
        else peopleMarkers[p.id] = L.marker([p.lat, p.lon], { icon, title: p.name }).addTo(map);
        peopleMarkers[p.id].bindPopup(escapeHtml(p.name) + '<br>' + escapeHtml(personSub(p))
            + '<br><small>People on Meshtastic often share only an approximate place.</small>');
    });
}

// Ages and distances move on by themselves; the map may be opened later.
setInterval(() => { if (people.size && !document.hidden) renderPeople(); }, 30000);
