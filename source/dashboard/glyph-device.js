// glyph-device.js - setting GLYPH up from the phone, its settings, pairing,
// and the live notification feed of the Android app. Loaded after glyph.js,
// whose globals (sendCmd, deviceCaps, isConnected, showToast, ...) it uses.
//
// Firmware 03.10.26.3 and later: a new GLYPH (or one that was reset) starts
// a setup wizard on its screen. The phone shows the same wizard, nicer and
// with a keyboard, and finishes it in one command (CMD_SETUP). The same
// screens edit each setting later from Control > Device.

const SETUP_LANGS = ['Română', 'English', 'Español', 'Français', 'Deutsch', 'Italiano',
                     'Português', 'Polski', 'Nederlands', 'Türkçe', '中文'];
const SETUP_LANG_CODES = ['ro', 'en', 'es', 'fr', 'de', 'it', 'pt', 'pl', 'nl', 'tr', 'zh'];
const NAME_RE = /^[A-Za-z0-9 ._-]{1,16}$/;

let devCfg = null;        // {lang, freq, utc, name} from SYS_CFG
let devStage = null;      // SYS_SETUP: done | lang | freq | name | utc
let devPair = null;       // {required, encrypted, bonds} from SYS_PAIR
let devTrip = null;       // {rec, distM, elapsedS} from SYS_TRIP
let devRoute = null;      // {name, totalM, leftM, offM, file} from SYS_ROUTE; leftM null before a fix
let routeStopTimer = null;
let clockSent = false;
let setupDismissed = false;   // "Later" on this link: do not reopen by itself

// ---------------------------------------------------------------- lines
// Called by handleIncomingData for every line; true when the line was ours.
function deviceLine(val) {
    if (val.startsWith('SYS_LIC:')) { if (!val.startsWith('SYS_LIC:ok|')) showAlert('Update GLYPH', 'Install current firmware by USB to use this older board.'); return true; }
    if (val.startsWith('SYS_SETUP:')) {
        devStage = val.substring(10).trim();
        if (devStage === 'done') { if (setup.waiting) finishSetupDone(); }
        else if (!setup.open && !setupDismissed) openSetup();
        renderDeviceGroup();
        return true;
    }
    if (val.startsWith('SYS_CFG:')) {
        const p = val.substring(8).split('|');
        devCfg = { lang: parseInt(p[0], 10), freq: parseInt(p[1], 10), utc: parseInt(p[2], 10),
                   name: p.slice(3).join('|') };
        if (setup.waiting && setup.only) finishEditDone();
        renderDeviceGroup();
        return true;
    }
    if (val.startsWith('SYS_CFG_ERR:')) {
        const why = { 'BAD NAME': 'GLYPH did not accept that name.', 'BAD LANG': 'GLYPH does not know that language.',
                      'BAD FREQ': 'GLYPH did not accept that radio band.', 'BAD UTC': 'GLYPH did not accept that time zone.',
                      'BAD ARGS': 'GLYPH did not understand the settings.' }[val.substring(12).trim()]
                  || 'GLYPH refused the settings.';
        if (setup.open) setupError(why); else showToast(why, 'error');
        return true;
    }
    if (val.startsWith('SYS_PAIR:')) {
        const p = val.substring(9).split('|').map(n => parseInt(n, 10));
        devPair = { required: p[0] === 1, encrypted: p[1] === 1, bonds: p[2] || 0 };
        renderDeviceGroup();
        return true;
    }
    if (val.startsWith('SYS_TRIP:')) {
        const p = val.substring(9).split('|').map(Number);
        devTrip = p[0] === 1 ? { rec: true, distM: p[1] || 0, elapsedS: p[2] || 0 } : null;
        scheduleLive();
        return true;
    }
    if (val.startsWith('SYS_ROUTE:')) {
        const body = val.substring(10);
        if (!body.trim()) devRoute = null;
        else {
            // name|total|left|off|file. Left and off are empty while GLYPH has
            // no position; the file comes from firmware with "routeclear".
            const p = body.split('|');
            const totalM = Number(p[1]);
            const known = p[2] !== undefined && p[2] !== '';
            devRoute = totalM > 0 ? { name: p[0] || 'Route', totalM,
                                      leftM: known ? Number(p[2]) || 0 : null,
                                      offM: known ? Number(p[3]) || 0 : null,
                                      file: (p[4] || '').trim() || null } : null;
        }
        if (devRoute) syncGlyphRoute(devRoute);
        else if (deviceCaps.has('routeclear')) hideGlyphRoute();
        renderRouteProgress();
        scheduleLive();
        return true;
    }
    if (val === 'SYS_ROUTE_CLEARED') {
        clearTimeout(routeStopTimer);
        devRoute = null;
        hideGlyphRoute();
        renderRouteProgress();
        scheduleLive();
        showToast('Route stopped — GLYPH is ready for a new one', 'success');
        logEvent('file', 'stopped the route on GLYPH');
        return true;
    }
    if (val.startsWith('SYS_HOLD:')) return true;
    if (val === 'SYS_STATE_END') {
        // GLYPH keeps its own clock between GPS fixes; give it the phone's.
        if (deviceCaps.has('clock') && !clockSent) {
            clockSent = true;
            sendCmd('CMD_TIME:' + Math.floor(Date.now() / 1000), { quiet: true });
        }
        return true;
    }
    return false;
}

function deviceOnConnected() {
    clockSent = false;
    setupDismissed = false;

    scheduleLive(true);
}

function deviceOnDisconnected() {
    devCfg = null; devStage = null; devPair = null; devTrip = null; devRoute = null;
    // The route stays drawn: GLYPH still follows it. It is asked for again
    // on the next link if the phone has no copy.
    glyphRouteAsked = null;
    clearTimeout(routeStopTimer);

    if (setup.open && !setup.only) closeSetup();
    renderDeviceGroup();
    renderRouteProgress();
    scheduleLive(true);
}

// ---------------------------------------------------------------- formatting
function fmtUtc(min) {
    const sign = min < 0 ? '−' : '+';
    const a = Math.abs(min);
    return 'UTC' + sign + Math.floor(a / 60) + ':' + String(a % 60).padStart(2, '0');
}
function fmtDist(m) {
    return m < 1000 ? Math.round(m / 10) * 10 + ' m' : (m / 1000).toFixed(m < 100000 ? 1 : 0) + ' km';
}
function phoneUtc() {
    return Math.round(-new Date().getTimezoneOffset() / 15) * 15;
}
function phoneLang() {
    const l = (navigator.language || 'en').slice(0, 2).toLowerCase();
    const i = SETUP_LANG_CODES.indexOf(l);
    return i >= 0 ? i : 1;
}
function phoneFreq() {
    // The Americas use 915 MHz; Europe, Africa and most of Asia 868.
    let tz = '';
    try { tz = Intl.DateTimeFormat().resolvedOptions().timeZone || ''; } catch (e) {}
    return /^America\//.test(tz) ? 915 : 868;
}

// ---------------------------------------------------------------- wizard
// One overlay for the first setup (all steps, then CMD_SETUP) and for
// changing one setting later (setup.only = that step, then its command).
const setup = { open: false, step: 0, only: null, waiting: false, timer: null,
                name: '', lang: 1, freq: 868, utc: 0 };
const SETUP_STEPS = ['welcome', 'name', 'lang', 'freq', 'utc', 'review'];

function openSetup(only) {
    if (!isConnected) { showToast('Connect to GLYPH first', 'warning'); return; }
    setup.only = only || null;
    setup.waiting = false;
    setup.name = (devCfg && devCfg.name) || '';
    setup.lang = devCfg && devCfg.lang >= 0 ? devCfg.lang : phoneLang();
    setup.freq = devCfg && (devCfg.freq === 868 || devCfg.freq === 915) ? devCfg.freq : phoneFreq();
    setup.utc = devCfg && isFinite(devCfg.utc) && devStage === 'done' ? devCfg.utc : phoneUtc();
    setup.step = only ? SETUP_STEPS.indexOf(only) : 0;
    setup.open = true;
    const el = document.getElementById('setup');
    el.classList.toggle('single', !!only);
    el.classList.add('show');
    el.setAttribute('aria-hidden', 'false');
    renderSetup();
}

function closeSetup() {
    setup.open = false;
    setup.waiting = false;
    if (setup.timer) { clearTimeout(setup.timer); setup.timer = null; }
    const el = document.getElementById('setup');
    el.classList.remove('show');
    el.setAttribute('aria-hidden', 'true');
}

function laterSetup() {
    setupDismissed = true;
    closeSetup();
    showToast('You can finish it from Control > Device');
}

function setupBack() {
    if (setup.waiting) return;
    if (setup.only || setup.step === 0) { setup.only ? closeSetup() : laterSetup(); return; }
    setup.step--;
    renderSetup();
}

function setupError(text) {
    setup.waiting = false;
    if (setup.timer) { clearTimeout(setup.timer); setup.timer = null; }
    const n = document.getElementById('setup-error');
    n.textContent = text;
    n.classList.toggle('hidden', !text);
    renderSetupButtons();
}

function setupValid() {
    const s = SETUP_STEPS[setup.step];
    if (s === 'name') return NAME_RE.test(setup.name.trim());
    return true;
}

function setupNext() {
    if (setup.waiting || !setupValid()) return;
    const s = SETUP_STEPS[setup.step];
    if (setup.only) { saveSetupEdit(s); return; }
    if (s === 'review') { sendSetup(); return; }
    setup.step++;
    renderSetup();
}

async function sendSetup() {
    const name = setup.name.trim();
    setupError('');
    setup.waiting = true;
    renderSetupButtons();
    const ok = await sendCmd('CMD_SETUP:' + setup.lang + '|' + setup.freq + '|' + setup.utc + '|' + name, { quiet: true });
    if (!ok) { setupError('Could not reach GLYPH. Check the link and try again.'); return; }
    setup.timer = setTimeout(() => setupError('GLYPH did not answer. Try again.'), 8000);
}

function finishSetupDone() {
    if (setup.timer) { clearTimeout(setup.timer); setup.timer = null; }
    setup.waiting = false;
    const el = document.getElementById('setup');
    el.classList.add('done');
    document.getElementById('setup-done-name').textContent = setup.name.trim();
    // The welcome stays while the overlay fades out, then the steps return.
    setTimeout(() => {
        closeSetup();
        setTimeout(() => el.classList.remove('done'), 400);
    }, 2200);
}

async function saveSetupEdit(step) {
    const cmd = { name: 'CMD_NAME:' + setup.name.trim(), lang: 'CMD_LANG:' + setup.lang,
                  freq: 'CMD_FREQ:' + setup.freq, utc: 'CMD_UTC:' + setup.utc }[step];
    if (!cmd) { closeSetup(); return; }
    setupError('');
    setup.waiting = true;
    renderSetupButtons();
    const ok = await sendCmd(cmd, { quiet: true });
    if (!ok) { setupError('Could not reach GLYPH. Check the link and try again.'); return; }
    setup.timer = setTimeout(() => setupError('GLYPH did not answer. Try again.'), 6000);
}

function finishEditDone() {
    if (setup.timer) { clearTimeout(setup.timer); setup.timer = null; }
    setup.waiting = false;
    closeSetup();
    showToast('Saved on GLYPH', 'success');
}

function renderSetup() {
    const s = SETUP_STEPS[setup.step];
    document.querySelectorAll('#setup .setup-step').forEach(el => {
        el.classList.toggle('active', el.dataset.step === s);
    });
    document.querySelectorAll('#setup-dots i').forEach((d, i) => {
        d.classList.toggle('on', i <= setup.step);
    });
    const name = document.getElementById('setup-name');
    if (s === 'name') {
        name.value = setup.name;
        setTimeout(() => { try { name.focus(); } catch (e) {} }, 250);
    }
    renderSetupLangs();
    renderSetupFreq();
    renderSetupUtc();
    if (s === 'review') {
        document.getElementById('setup-r-name').textContent = setup.name.trim();
        document.getElementById('setup-r-lang').textContent = SETUP_LANGS[setup.lang];
        document.getElementById('setup-r-freq').textContent = setup.freq + ' MHz';
        document.getElementById('setup-r-utc').textContent = fmtUtc(setup.utc);
    }
    setupError('');
}

function renderSetupButtons() {
    const s = SETUP_STEPS[setup.step];
    const next = document.getElementById('setup-next');
    next.disabled = setup.waiting || !setupValid();
    next.classList.toggle('busy', setup.waiting);
    next.textContent = setup.waiting ? 'Saving…'
        : setup.only ? 'Save'
        : s === 'welcome' ? 'Get started'
        : s === 'review' ? 'Finish setup' : 'Continue';
    const back = document.getElementById('setup-back');
    back.textContent = setup.only ? 'Cancel' : setup.step === 0 ? 'Later' : 'Back';
    back.disabled = setup.waiting;
}

function onSetupName(input) {
    setup.name = input.value;
    const ok = NAME_RE.test(setup.name.trim());
    const hint = document.getElementById('setup-name-hint');
    hint.textContent = !setup.name.trim() ? 'Up to 16 letters, digits, spaces, . _ -'
        : ok ? setup.name.trim().length + ' / 16'
        : 'Only letters A-Z, digits, spaces and . _ - (up to 16)';
    hint.classList.toggle('bad', !!setup.name.trim() && !ok);
    renderSetupButtons();
}

function renderSetupLangs() {
    const box = document.getElementById('setup-langs');
    if (!box.childElementCount) {
        box.innerHTML = SETUP_LANGS.map((l, i) =>
            '<button type="button" class="pick" data-v="' + i + '" onclick="pickSetup(\'lang\',' + i + ')">'
          + '<span>' + l + '</span><svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.6" '
          + 'stroke-linecap="round" stroke-linejoin="round"><path d="M5 12.5l4.5 4.5L19 7.5"/></svg></button>').join('');
    }
    box.querySelectorAll('.pick').forEach(b => b.classList.toggle('on', +b.dataset.v === setup.lang));
}

function renderSetupFreq() {
    document.querySelectorAll('#setup-freqs .band').forEach(b =>
        b.classList.toggle('on', +b.dataset.v === setup.freq));
}

function renderSetupUtc() {
    document.getElementById('setup-utc').textContent = fmtUtc(setup.utc);
    const phone = phoneUtc();
    const btn = document.getElementById('setup-utc-phone');
    btn.textContent = setup.utc === phone ? 'Same as this phone' : 'Use this phone’s (' + fmtUtc(phone) + ')';
    btn.disabled = setup.utc === phone;
    renderSetupButtons();
}

function pickSetup(kind, v) {
    setup[kind] = v;
    if (kind === 'lang') renderSetupLangs();
    if (kind === 'freq') renderSetupFreq();
    renderSetupButtons();
}

function stepUtc(d) {
    setup.utc = Math.max(-720, Math.min(840, setup.utc + d * 15));
    renderSetupUtc();
}

function phoneUtcSetup() {
    setup.utc = phoneUtc();
    renderSetupUtc();
}

// ---------------------------------------------------------------- Control > Device
function renderDeviceGroup() {
    const group = document.getElementById('card-device');
    if (!group) return;
    const known = !!devCfg;
    group.classList.toggle('hidden', !known && !devPair);
    if (known) {
        document.getElementById('dev-name').textContent = devCfg.name || 'not set';
        document.getElementById('dev-lang').textContent = SETUP_LANGS[devCfg.lang] || '?';
        document.getElementById('dev-freq').textContent = devCfg.freq ? devCfg.freq + ' MHz' : '?';
        document.getElementById('dev-utc').textContent = isFinite(devCfg.utc) ? fmtUtc(devCfg.utc) : '?';
    }
    document.getElementById('btn-dev-setup').classList.toggle('hidden', !devStage || devStage === 'done');

    const pair = document.getElementById('dev-pair-sub');
    const sw = document.getElementById('sw-pair');
    const forget = document.getElementById('btn-dev-forget');
    const row = document.getElementById('row-pair');
    row.classList.toggle('hidden', !devPair);
    forget.classList.toggle('hidden', !devPair);
    document.getElementById('card-pair').classList.toggle('hidden', !devPair);
    if (devPair) {
        sw.checked = devPair.required;
        pair.textContent = devPair.required
            ? (devPair.encrypted ? 'On · this link is encrypted' : 'On · a code is asked the first time')
            : 'Off · any phone nearby can connect';
        pair.className = 'sub' + (devPair.required && devPair.encrypted ? ' good' : devPair.required ? '' : ' warn');
    }
}

function togglePairing(input) {
    const on = input.checked;
    input.checked = !on;   // the device answers with SYS_PAIR; until then nothing changed
    showConfirm(on ? 'Turn pairing on?' : 'Turn pairing off?',
        on ? 'GLYPH will ask for a 6-digit code the next time a phone connects, and encrypt the link. '
           + 'Only one phone stays paired.<br><br>The link restarts now.'
           : 'Any phone nearby can then connect to GLYPH and read it, unencrypted. '
           + 'Keep it on unless an old phone cannot pair.<br><br>The link restarts now.',
        () => sendCmd('CMD_PAIR:' + (on ? 'ON' : 'OFF')));
}

function forgetPhones() {
    showConfirm('Forget paired phones?',
        'GLYPH forgets every phone it trusts and disconnects. To connect again, pair with the code on its screen.'
      + '<br><br>Also remove GLYPH from this phone’s Bluetooth settings, or the next pairing fails.',
        () => {
            sendCmd('CMD_FORGET');
            setTimeout(() => showPairHelp('forgot'), 600);
        });
}

// ---------------------------------------------------------------- pairing
const inApp = () => !!(window.GlyphNative && window.GlyphNative.isApp);

function openBtSettings() {
    if (window.GlyphNative && window.GlyphNative.openBluetoothSettings) window.GlyphNative.openBluetoothSettings();
}

// Why a link failed for security, and what to do. kind: 'stale' (the phone
// has an old pairing GLYPH no longer knows), 'forgot' (after Forget).
function showPairHelp(kind) {
    const where = inApp()
        ? 'Open Bluetooth settings, tap GLYPH, choose <b>Forget</b>, then come back and connect.'
        : 'In Android Bluetooth settings, tap GLYPH and choose <b>Forget</b> (on a computer: remove the device), then connect again.';
    const title = kind === 'forgot' ? 'Now remove GLYPH here too' : 'Pair GLYPH again';
    const text = (kind === 'forgot'
        ? 'GLYPH no longer trusts any phone. '
        : 'GLYPH did not accept this phone’s pairing: it was reset, forgotten, or paired with another phone since. ')
      + where + '<br><br>When asked, type the 6-digit code shown on GLYPH.';
    document.getElementById('modal-title').innerText = title;
    document.getElementById('modal-text').innerHTML = text;
    const btns = document.getElementById('modal-buttons');
    if (inApp()) {
        btns.innerHTML = '<button class="m-btn cancel" onclick="closeAlert()">Not now</button>'
                       + '<button class="m-btn ok" onclick="closeAlert();openBtSettings()">Bluetooth settings</button>';
    } else {
        btns.innerHTML = '<button class="m-btn ok" onclick="closeAlert()">OK</button>';
    }
    document.getElementById('custom-modal').classList.add('show');
}

// The Android app pairs before the link is used, and says how it goes.
window.addEventListener('glyph-pairing', e => {
    const st = e.detail && e.detail.state;
    const banner = document.getElementById('pair-banner');
    if (st === 'start') {
        banner.classList.add('show');
    } else {
        banner.classList.remove('show');
        if (st === 'bonded') showToast('Paired · the link is encrypted', 'success');
    }
});

// ---------------------------------------------------------------- route on the map
function renderRouteProgress() {
    const el = document.getElementById('route-left');
    if (!el) return;
    if (!devRoute) { el.classList.add('hidden'); return; }
    el.classList.remove('hidden');
    if (devRoute.leftM === null) {
        // No position on GLYPH yet: the route and its whole length.
        el.querySelector('.v').textContent = fmtDist(devRoute.totalM);
        el.querySelector('.k').textContent = devRoute.name;
    } else {
        el.querySelector('.v').textContent = fmtDist(devRoute.leftM);
        el.querySelector('.k').textContent = devRoute.offM >= 30
            ? fmtDist(devRoute.offM) + ' off route' : 'Left on ' + devRoute.name;
    }
    document.getElementById('route-stop').classList.toggle('hidden', !deviceCaps.has('routeclear'));
}

// The x on the route card: GLYPH stops following it and takes it off its
// map, so a new route can start.
function stopGlyphRoute() {
    if (!devRoute || !isConnected) return;
    const mem = devRoute.file && devRoute.file.startsWith('mem:');
    showConfirm('Stop this route?',
        'GLYPH stops following <b>' + escapeHtml(devRoute.name) + '</b> and takes it off its map'
        + (mem ? ' and out of its memory' : '') + '. You can send a new route right after.',
        () => {
            sendCmd('CMD_ROUTE_CLEAR');
            clearTimeout(routeStopTimer);
            routeStopTimer = setTimeout(() => showToast('GLYPH did not answer. Try again.', 'warning'), 6000);
        }, 'Stop route');
}

// ---------------------------------------------------------------- live notification
// The Android app shows an ongoing notification for the trip; the page tells
// it what it knows, at most once a second.
let liveTimer = null, liveSentAt = 0;

function scheduleLive(now) {
    const n = window.GlyphNative;
    if (!n || !n.features || !n.features.live) return;
    if (liveTimer) return;
    const wait = now ? 0 : Math.max(0, liveSentAt + 1000 - Date.now());
    liveTimer = setTimeout(sendLive, wait);
}

function sendLive() {
    liveTimer = null;
    liveSentAt = Date.now();
    const link = isConnected ? 'connected' : (reconnectTimer && !userDisconnected) ? 'reconnecting' : 'off';
    if (link === 'off') { window.GlyphNative.live({ v: 1, link }); return; }
    const pts = activeSession ? activeSession.points : [];
    const step = Math.max(1, Math.ceil(pts.length / 64));
    const track = [];
    for (let i = 0; i < pts.length; i += step) track.push([pts[i][0], pts[i][1]]);
    if (pts.length > 1 && (pts.length - 1) % step) track.push([pts[pts.length - 1][0], pts[pts.length - 1][1]]);
    const rec = !!activeSession || !!(devTrip && devTrip.rec);
    window.GlyphNative.live({
        v: 1, link,
        device: bleDevice && bleDevice.name || null,
        battery: lastBatteryPct,
        charging: !!isCharging,
        fix: !!lastDeviceFix,
        pos: lastDeviceFix ? [lastDeviceFix.lat, lastDeviceFix.lng] : null,
        rec,
        recStartedAt: devTrip ? Date.now() - devTrip.elapsedS * 1000 : (activeSession ? activeSession.startedAt : null),
        distM: devTrip ? devTrip.distM : (activeSession ? Math.round(sessionDistanceKm(pts) * 1000) : null),
        route: devRoute,
        sos: sosState > 0,
        track
    });
}

// Buttons on the notification. Stop recording / Stop SOS were already sent
// by the app (handled); the page only catches up. Disconnect is ours to do.
window.addEventListener('glyph-native-action', e => {
    const d = e.detail || {};
    if (d.action === 'disconnect') {
        userDisconnected = true;
        stopReconnect();
        if (bleDevice && bleDevice.gatt.connected) bleDevice.gatt.disconnect();
        scheduleLive(true);
    } else if (d.action === 'open' && d.tab) {
        switchTab(d.tab);
    } else if (d.action === 'stop-rec') {
        showToast('Recording stopped');
    } else if (d.action === 'stop-sos') {
        showToast('SOS stopped');
    }
});
