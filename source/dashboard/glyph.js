// glyph.js - the app: Bluetooth link, telemetry, messages, map and routes,
// files, firmware updates, the guided tour. Loaded at the end of
// dashboard/glyph.html; the page only holds the markup.

function switchTab(tabId, btnElement) {
    document.querySelectorAll('.tab-pane').forEach(el => el.classList.remove('active'));
    document.querySelectorAll('.nav-btn').forEach(el => el.classList.remove('active'));
    const pane = document.getElementById(tabId);
    if (!pane) return;
    pane.classList.add('active');

    // Butonul poate lipsi cand functia e chemata din cod, nu dintr-un click:
    // atunci il gasim dupa tab-ul pe care il deschide, ca bara de jos sa
    // ramana corecta in loc sa arunce eroare.
    const btn = btnElement || document.querySelector('.nav-btn[onclick*="' + tabId + '"]');
    document.querySelectorAll('.nav-btn').forEach(el => el.removeAttribute('aria-current'));
    if (btn) { btn.classList.add('active'); btn.setAttribute('aria-current', 'page'); }
    positionNavPill();

    if (tabId === 'tab-comms') {
        const box = document.getElementById('chat-box');
        box.scrollTop = box.scrollHeight;
    }

    // Leaflet isi masoara containerul la initializare. Daca tab-ul e ascuns
    // in acel moment, harta iese de dimensiune zero si ramane gri - de aceea
    // se initializeaza abia la prima deschidere, si se remasoara la fiecare.
    if (tabId === 'tab-map') initMapIfNeeded();
    if (tabId === 'tab-files') {
        if (!isConnected && document.querySelector('#files-seg .active')?.dataset.view === 'card') setFilesView('phone');
        renderSessions();
    }
}

// The pill under the active tab. Measured, not computed from an index, so
// it follows the real button whatever the screen width or label length.
function positionNavPill() {
    const pill = document.getElementById('nav-pill');
    const btn = document.querySelector('.nav-btn.active');
    if (!pill || !btn) return;
    pill.style.width = btn.offsetWidth + 'px';
    pill.style.transform = 'translateX(' + btn.offsetLeft + 'px)';
}
window.addEventListener('resize', positionNavPill);
document.addEventListener('DOMContentLoaded', positionNavPill);
if (document.readyState !== 'loading') positionNavPill();

function showAlert(title, text) {
    document.getElementById('modal-title').innerText = title;
    document.getElementById('modal-text').innerHTML = text;
    const btns = document.getElementById('modal-buttons');
    btns.innerHTML = `<button class="m-btn ok" onclick="closeAlert()">OK</button>`;
    document.getElementById('custom-modal').classList.add('show');
}

function showConfirm(title, text, confirmCallback, okLabel) {
    document.getElementById('modal-title').innerText = title;
    document.getElementById('modal-text').innerHTML = text;
    const btns = document.getElementById('modal-buttons');
    btns.innerHTML = `
        <button class="m-btn cancel" onclick="closeAlert()">Cancel</button>
        <button class="m-btn ok" id="confirm-btn"></button>
    `;
    document.getElementById('confirm-btn').innerText = okLabel || 'Confirm';
    document.getElementById('confirm-btn').onclick = () => {
        closeAlert();
        confirmCallback();
    };
    document.getElementById('custom-modal').classList.add('show');
}

function closeAlert() { document.getElementById('custom-modal').classList.remove('show'); }

// FIX (securitate): mesajele primite pe LoRa erau injectate in pagina cu
// innerHTML. Oricine din raza radio putea trimite un mesaj continand
// <img src=x onerror=...> si executa cod in aplicatia ta. Acum se escapeaza.
function escapeHtml(str) {
    return String(str)
        .replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;')
        .replace(/"/g, '&quot;').replace(/'/g, '&#39;');
}

const MAX_CHAT_MESSAGES = 300; // FIX: chat-ul crestea la infinit (memorie)

let lastHealthState = 'OK';
let isSecureMode = false;
let currentTeam = 'ALPHA';
try {
    for (const key of ['glyph_license_code','glyph_license_chips','glyph_unlocked_v2']) localStorage.removeItem(key);
} catch {}
let isCharging = false;
let lastBatteryPct = null;
let sdPresent = true;
// What the connected firmware says it can do (SYS_CAPS). Empty for older builds.
let deviceCaps = new Set();
const BATTERY_ALERT_PCT = 20;
let recentTxMessages = []; 

const bleServiceUUID = '6e400001-b5a3-f393-e0a9-e50e24dcca9e';
const bleWriteUUID   = '6e400002-b5a3-f393-e0a9-e50e24dcca9e';
const bleNotifyUUID  = '6e400003-b5a3-f393-e0a9-e50e24dcca9e';

let bleDevice, bleServer, rxChar, txChar, isConnected = false;
let wakeLock = null;

async function requestWakeLock() {
    if (window.GlyphNative && window.GlyphNative.keepAwake) { window.GlyphNative.keepAwake(true); return; }
    if ('wakeLock' in navigator) {
        try { wakeLock = await navigator.wakeLock.request('screen'); } catch (e) {}
    }
}
// FIX: browserul elibereaza singur wakeLock cand ecranul se stinge si il pune
// pe null. Conditia veche cerea wakeLock !== null, deci nu se re-obtinea NICIODATA.
document.addEventListener('visibilitychange', () => {
    if (isConnected && document.visibilityState === 'visible') requestWakeLock();
});

document.getElementById('btn-connect').addEventListener('click', async () => {
    if (isConnected) {
        // The logo sits under the thumb, so a stray tap must not drop the
        // link mid-recording. Disconnecting is deliberate; connecting is not
        // worth a question.
        showConfirm('Disconnect', 'Stop talking to GLYPH?'
            + (activeSession ? '<br><br>The device keeps recording on its own card, '
                             + 'and the track is completed when you reconnect.' : ''),
            () => {
                userDisconnected = true;
                stopReconnect();
                if (bleDevice) bleDevice.gatt.disconnect();
            });
        return;
    }

    // Reincercare manuala in timp ce reconectarea automata astepta.
    if (reconnectTimer) { stopReconnect(); }
    userDisconnected = false;

    if (!navigator.bluetooth) {
        showAlert("Bluetooth not available here", "Use the GLYPH app, or Chrome on Android. On iPhone, open this page in Bluefy.");
        return;
    }

    // The first connection is the moment notifications start to matter:
    // that is when the browser asks, not on page load.
    maybeAskNotifyOnConnect();

    try {
        bleDevice = await navigator.bluetooth.requestDevice({
            filters: [{ namePrefix: 'GLYPH' }],
            optionalServices: [bleServiceUUID]
        });

        bleDevice.addEventListener('gattserverdisconnected', onDisconnected);
        bleServer = await bleDevice.gatt.connect();
        const service = await bleServer.getPrimaryService(bleServiceUUID);

        txChar = await service.getCharacteristic(bleWriteUUID);
        rxChar = await service.getCharacteristic(bleNotifyUUID);

        await rxChar.startNotifications();
        rxChar.addEventListener('characteristicvaluechanged', handleIncomingData);

        onConnected();
    } catch (error) {
        if (error.name === 'NotAllowedError') {
            showAlert("Permission Denied", "Please allow 'Nearby Devices' permission in Chrome settings.");
        } else if (error.name === 'SecurityError') {
            // GLYPH wants an encrypted link and the pairing failed or is stale.
            if (bleDevice && bleDevice.gatt.connected) bleDevice.gatt.disconnect();
            showPairHelp('stale');
        } else if (error.name !== 'NotFoundError') {
            showAlert("Connection Error", error.message);
        }
    }
});

function onConnected() {
    isConnected = true;
    lastReading = null; updateField();
    stopReconnect();
    document.getElementById('link-text').innerText = 'Connected';
    const btn = document.getElementById('btn-connect');
    btn.classList.add('linked');
    btn.classList.remove('busy');


    requestWakeLock();
    setControlsEnabled(true);
    alertOnce('link', false, '');
    logEvent('link', 'connected');

    // Cerem starea imediat, in loc sa asteptam ciclul de telemetrie: altfel
    // butonul SECURE si numele echipei arata gresit primele 5 secunde.
    setTimeout(() => sendCmd('CMD_STATE'), 400);
    // Firmware-ul nou raspunde la CMD_STATE cu SYS_VER. Daca nu vine,
    // aparatul e pe o compilare care nu stie comenzile noi.
    armLegacyProbe();
    if (typeof deviceOnConnected === 'function') deviceOnConnected();
}

// =====================================================================
// RECONECTARE AUTOMATA
//
// O iesire din raza de 30 de secunde insemna pana acum o gaura in traseu
// si o reconectare de mana. Obiectul BluetoothDevice ramane valid dupa
// deconectare, deci putem reincerca gatt.connect() fara sa mai cerem
// utilizatorului sa aleaga aparatul din lista.
//
// Pauza creste (2, 4, 8, 15, 30 secunde) si se opreste acolo: la fiecare
// incercare radioul telefonului se trezeste, si o reincercare pe secunda
// ar goli bateria fara sa ajute cu nimic.
// =====================================================================
let reconnectTimer = null;
let reconnectStep = 0;
let userDisconnected = false;
const RECONNECT_DELAYS = [2000, 4000, 8000, 15000, 30000];

function stopReconnect() {
    if (reconnectTimer) { clearTimeout(reconnectTimer); reconnectTimer = null; }
    reconnectStep = 0;
    const el = document.getElementById('link-text');
    if (el) el.classList.remove('retrying');
    const lb = document.getElementById('btn-connect');
    if (lb) lb.classList.remove('busy');
}

function scheduleReconnect() {
    if (userDisconnected || !bleDevice || reconnectTimer) return;
    const delay = RECONNECT_DELAYS[Math.min(reconnectStep, RECONNECT_DELAYS.length - 1)];
    reconnectStep++;
    document.getElementById('link-text').innerText =
        'Reconnecting… (' + Math.round(delay / 1000) + 's)';
    document.getElementById('link-text').classList.add('retrying');
    document.getElementById('btn-connect').classList.add('busy');

    reconnectTimer = setTimeout(async () => {
        reconnectTimer = null;
        if (userDisconnected || isConnected) return;
        try {
            bleServer = await bleDevice.gatt.connect();
            const service = await bleServer.getPrimaryService(bleServiceUUID);
            txChar = await service.getCharacteristic(bleWriteUUID);
            rxChar = await service.getCharacteristic(bleNotifyUUID);
            await rxChar.startNotifications();
            rxChar.addEventListener('characteristicvaluechanged', handleIncomingData);
            stopReconnect();
            onConnected();
            showToast('Reconnected to GLYPH', 'success');
            // The phone recorded nothing while the link was down. The
            // device's card did, so ask for its copy and close the hole.
            if (activeSession) setTimeout(requestGapFill, 1200);
        } catch (e) {
            // A pairing GLYPH no longer accepts will not fix itself by retrying.
            if (e && e.name === 'SecurityError') {
                userDisconnected = true;
                stopReconnect();
                document.getElementById('link-text').innerText = 'Disconnected';
                if (bleDevice && bleDevice.gatt.connected) bleDevice.gatt.disconnect();
                showPairHelp('stale');
                return;
            }
            scheduleReconnect();
        }
    }, delay);
}

function onDisconnected() {
    kitDisconnected();
    isConnected = false;
    // FIX: rxChar/txChar ramaneau setate dupa deconectare, deci sendCmd()
    // credea ca mai e conectat si arunca exceptii in loc sa avertizeze userul.
    txChar = null;
    rxChar = null;
    bleServer = null;
    document.getElementById('link-text').innerText = 'Disconnected';
    const btn = document.getElementById('btn-connect');
    btn.classList.remove('linked', 'busy');
    if (wakeLock) { wakeLock.release(); wakeLock = null; }
    if (window.GlyphNative && window.GlyphNative.keepAwake) window.GlyphNative.keepAwake(false);


    lastBatteryPct = null;
    isCharging = false;
    renderBattPill(null);
    document.getElementById('val-time').innerText = "--:--";
    setGpsText('Offline', true);
    document.getElementById('val-sats').innerText = "0";
    setFixText('offline', '');
    setFwText(null);
    document.getElementById('btn-copy-pos').disabled = true;

    const healthEl = document.getElementById('val-health');
    healthEl.innerText = "--";
    healthEl.className = 'row-value muted';
    lastHealthState = 'OK';

    setRecording(false);
    setControlsEnabled(false);
    clearTeammates();
    deviceVersion = null;
    deviceCaps = new Set();
    currentTeam='';
    document.getElementById('inp-team').value='';
    for (const id of ['normal','eco','stealth']) document.getElementById('pwr-'+id).classList.remove('active');
    clearTimeout(teamCheck?.timer);
    clearTimeout(powerCheck?.timer);
    teamCheck=powerCheck=null;
    const sdRow = document.getElementById('val-sd');
    if (sdRow) { sdRow.innerText = '--'; sdRow.className = 'row-value muted'; }
    pendingFirmware = null;
    closeWifiForm();
    document.getElementById('wifi-pass').value = '';
    otaSlotOk = null;
    otaProto = 0;
    otaCapsKnown = false;
    noteDeviceAnswered();
    // A route upload cannot survive the link: the device drops it too.
    if (up) failUpload('the Bluetooth link dropped');
    // An update over Wi-Fi CAN: the device downloads on its own and only
    // reports over Bluetooth. Keep waiting instead of declaring failure.
    otaOnLinkLost();
    uploadChunkBytes = UPLOAD_CHUNK_SAFE;
    renderFirmwareState();
    logEvent('link', 'disconnected');

    // O sesiune de inregistrare ramane deschisa: aparatul poate fi inca in
    // REC, doar legatura a cazut. La reconectare, SYS_REC o continua.
    if (!userDisconnected) {
        alertOnce('link', true, 'Bluetooth link to GLYPH lost', 'error');
        scheduleReconnect();
    }

    // Mesajele ramase in asteptare nu mai pot fi confirmate.
    for (const [id, rec] of pendingTx) { clearTimeout(rec.timer); setMsgStatus(id, 'unknown'); }
    pendingTx.clear();
    resetField();
    if (typeof deviceOnDisconnected === 'function') deviceOnDisconnected();
}

// Comenzile catre aparat nu au sens fara legatura. Se sting vizibil, in loc
// sa para ca aplicatia nu raspunde la apasare.
function setControlsEnabled(on) {
    document.querySelectorAll('#card-shortcuts .action, #card-fw .action, #tab-control .seg button, #btn-save-team, #btn-add-book')
        .forEach(b => { b.disabled = !on; });
    document.querySelectorAll('.needs-link').forEach(c => c.classList.toggle('linked', on));
    document.getElementById('control-link-banner').classList.toggle('hidden', on);
    if (typeof renderBooks === 'function') renderBooks();
}

// Ajutoare mici, ca sa nu repetam manipularea de clase in trei locuri.
function setGpsText(text, muted) {
    const el = document.getElementById('val-gps');
    el.innerText = text;
    el.className = 'row-value' + (muted ? ' muted' : '');
}

function setFixText(text, cls) {
    const el = document.getElementById('val-fix');
    el.innerText = text;
    el.className = 'tile-sub' + (cls ? ' ' + cls : '');
}

function setFwText(v) {
    const el = document.getElementById('val-fw');
    el.innerText = v || '--';
    el.className = 'row-value' + (v ? '' : ' muted');
}

// Coordinates to the clipboard, ready for a map app or a rescue call.
function copyPosition() {
    if (!recentFix()) { showToast('No recent position', 'warning'); return; }
    const text = lastDeviceFix.lat.toFixed(6) + ', ' + lastDeviceFix.lng.toFixed(6);
    copyText(text, 'Copied ' + text);
}

function setRecording(on) {
    const el = document.getElementById('val-rec');
    el.className = on ? 'pill rec' : 'pill';
    el.innerHTML = '<span class="dot"></span>' + (on ? 'Recording' : 'Stopped');
}

function parseMessage(rawText) {
    let isSys = false;
    let username = '';
    let messageText = rawText;
    let prefix = '';

    if (messageText.startsWith('[')) {
        let closingBracket = messageText.indexOf(']');
        if (closingBracket !== -1) {
            let insideBrackets = messageText.substring(1, closingBracket).trim();
            if (insideBrackets.toUpperCase() === 'SYS') {
                isSys = true;
            } else {
                prefix = insideBrackets; 
            }
            messageText = messageText.substring(closingBracket + 1).trim();
        }
    }

    // An SOS heard on the radio: "SOS TOM SOS! LAT:.. LON:..". The name is
    // the word after the first "SOS", not everything up to the first colon.
    const sos = !isSys && messageText.match(/^SOS\s+(\S+)\s+(SOS!.*)$/);
    if (sos) return { isSys: false, username: sos[1], messageText: sos[2], prefix, isSos: true };

    if (!isSys && messageText.includes(':')) {
        let firstColon = messageText.indexOf(':');
        username = messageText.substring(0, firstColon).trim();
        messageText = messageText.substring(firstColon + 1).trim();
    }

    if (!isSys && (username.toUpperCase() === 'SYS' || username.toUpperCase() === 'SYSTEM' || messageText.toUpperCase().startsWith('SYS:'))) {
        isSys = true;
        username = ''; 
        if (messageText.toUpperCase().startsWith('SYS:')) {
            messageText = messageText.substring(4).trim();
        }
    }

    return { isSys, username, messageText, prefix };
}

function handleIncomingData(event) {
    let val = new TextDecoder().decode(event.target.value).trim();

    // Dovada ca aparatul vorbeste. Fara ea, tacerea unui aparat lent ar fi
    // confundata cu un firmware vechi.
    if (val.startsWith("SYS_")) {
        noteDeviceSpoke();
        // The ongoing notification of the Android app follows the device.
        if (typeof scheduleLive === 'function') scheduleLive();
        // Setup, settings, pairing and trip lines: glyph-device.js.
        if (typeof deviceLine === 'function' && deviceLine(val)) return;
        if (typeof peopleLine === 'function' && peopleLine(val)) return;
        if (groupLine(val) || safetyLine(val)) return;
    }

    if (val.startsWith("SYS_TIME:")) { document.getElementById('val-time').innerText = val.split("SYS_TIME:")[1]; return; }
    if (val.startsWith("SYS_BATT:")) {
        const pct = parseInt(val.split(":")[1], 10);
        if (!isNaN(pct)) {
            lastBatteryPct = pct;
            // Nicio avertizare cat timp incarca: procentul urca oricum.
            alertOnce('batt', pct <= BATTERY_ALERT_PCT && !isCharging,
                      'GLYPH battery at ' + pct + '%');
        }
        // Singurul loc unde se vede bateria e capsula din antet.
        renderBattPill(isNaN(pct) ? null : pct);
        return;
    }
    if (val.startsWith("SYS_ACC:")) {
        const [accuracy,course,speed,error,altitude,vertical,pdop,fixType] = val.slice(8).split('|').map(Number);
        pendingNav = {accuracy,course,speed,error,altitude,vertical,pdop,fixType,received:Date.now()};
        return;
    }
    if (val.startsWith("SYS_GPS:")) {
        const gpsData = val.split("SYS_GPS:")[1];
        const noFix = gpsData.includes("NO FIX");
        setGpsText(gpsData, noFix);
        lastDeviceFix = parseFixFromTelemetry(gpsData);
        if (lastDeviceFix) lastReading = {...lastDeviceFix, ...(pendingNav && Date.now()-pendingNav.received < 3500 ? pendingNav : {}), at: Date.now()};
        pendingNav = null;
        if (!lastDeviceFix && deviceMarker) { deviceMarker.remove(); deviceMarker = null; }
        setFixText(noFix ? 'searching…' : 'fix', noFix ? 'warn' : 'good');
        document.getElementById('btn-copy-pos').disabled = !lastDeviceFix;
        updateField(); drawBase();
        alertOnce('fix', noFix, 'GLYPH lost its GPS fix');
        if (lastDeviceFix) {
            updateDeviceMarker(lastDeviceFix.lat, lastDeviceFix.lng);
            feedSession(lastDeviceFix.lat, lastDeviceFix.lng);
        }
        return;
    }
    if (val.startsWith("SYS_SATS:")) { document.getElementById('val-sats').innerText = val.split(":")[1]; return; }
    if (val.startsWith("SYS_MAG:")) {
        const deg=Number(val.slice(8));
        boardHeading=isConnected && /^SYS_MAG:[0-9]{1,3}$/.test(val) && deg<360 ? {deg,at:Date.now()} : null;
        updateField(); return;
    }
    if (val.startsWith("SYS_KIT:")) { kitReport(val.slice(8));return; }
    if (val.startsWith("SYS_TRAIL:")) { receiveTrail(val.slice(10)); return; }
    if (val.startsWith("SYS_GUARD:")) { receiveTrip(val.slice(10)); return; }
    if (val.startsWith("SYS_FIELD:")) { receiveField(val.slice(10)); return; }
    if (val === 'SYS_ENV_NONE') { clearClimate(); return; }
    if (val.startsWith("SYS_ENV:")) {
        let parts = val.split("SYS_ENV:")[1].split(",");
        if(parts.length >= 2) {
            document.getElementById('val-temp').innerText = parts[0] + "°C";
            document.getElementById('val-hum').innerText = parts[1] + "%";
            updateHumidity(+parts[0], +parts[1]);
            feedTrip('temp', parseFloat(parts[0]));
            if (trip.tMin !== null && trip.tMax !== null && trip.tMax - trip.tMin >= 0.5) {
                document.getElementById('val-trange').innerText =
                    '↓' + trip.tMin.toFixed(1) + '  ↑' + trip.tMax.toFixed(1);
            }
        }
        return;
    }


    // Aparatul raporteaza acum ce periferic nu merge. Inainte, daca radioul
    // nu initializa, aplicatia si aparatul aratau amandoua perfect normal.
    if (val.startsWith("SYS_HEALTH:")) {
        const state = val.substring("SYS_HEALTH:".length).trim();
        const el = document.getElementById('val-health');
        const ok = (state === 'OK');
        el.innerText = ok ? 'All OK' : ('NO ' + state);
        el.className = 'row-value ' + (ok ? 'good' : 'bad');
        if (state !== 'OK' && state !== lastHealthState) {
            showToast('Device reports: NO ' + state, 'warning');
        }
        lastHealthState = state;
        return;
    }

    if (val.startsWith("SYS_REC:")) {
        const on = val.split(":")[1] === "1";
        setRecording(on);
        // Inregistrarea de pe aparat porneste si traseul din aplicatie: apesi
        // REC pe GLYPH si il vezi desenandu-se pe harta din telefon.
        if (on) startSession(); else stopSession();
        return;
    }

    // ---- stare de aparat, nu mesaje: nu au ce cauta in conversatie ----
    // Group firmware follows SYS_SEC with the actual three-way mode.
    if (val.startsWith("SYS_SEC:")) {
        if (!deviceCaps.has('grp')) confirmChannel(val.endsWith('1') ? 1 : 0);
        return;
    }
    if (val.startsWith("SYS_TEAMNAME:")) {
        currentTeam = val.substring("SYS_TEAMNAME:".length).trim();
        const input = document.getElementById('inp-team');
        if (document.activeElement !== input || teamCheck) input.value=currentTeam;
        if(teamCheck && currentTeam===teamCheck.value) {
            clearTimeout(teamCheck.timer); teamCheck=null;
            showToast('Team confirmed by GLYPH','success');
        }
        renderSecureBadge();
        return;
    }
    if (val.startsWith("SYS_PWR:")) { markPowerMode(parseInt(val.split(":")[1], 10)); return; }
    if (val.startsWith("SYS_BUF:")) {
        setDeviceChunkSize(parseInt(val.substring(8), 10));
        // SYS_BUF closes the CMD_STATE answer. A firmware that can update
        // itself has said SYS_OTASLOT by now; one that has not, cannot.
        otaCapsKnown = true;
        renderFirmwareState();
        return;
    }
    if (val.startsWith("SYS_UNKNOWN:")) { noteUnknownCommand(val.substring(12)); return; }
    if (val.startsWith("SYS_RECFILE:")) { noteRecordingFile(val.substring(12).trim()); return; }
    if (val.startsWith("SYS_CHG:")) { setCharging(val.substring(8).trim() === '1'); return; }
    if (val.startsWith("SYS_UP:"))  { noteUptime(parseInt(val.substring(7), 10)); return; }
    if (val.startsWith("SYS_OTASLOT:")) { noteOtaSlot(val.substring(12)); return; }
    if (val.startsWith("SYS_VER:")) {
        deviceVersion = val.substring(8).trim();
        setFwText(deviceVersion);
        noteDeviceAnswered();
        otaOnVersion(deviceVersion);
        renderFirmwareState();
        return;
    }
    if (val.startsWith("SYS_SD:")) {
        sdPresent = val.split(":")[1] === "1";
        const w = document.getElementById('sd-missing');
        if (w) w.classList.toggle('hidden', sdPresent);
        const r = document.getElementById('val-sd');
        if (r) { r.innerText = sdPresent ? 'Inserted' : 'Missing'; r.className = 'row-value ' + (sdPresent ? '' : 'bad'); }
        return;
    }
    if (val.startsWith("SYS_CAPS:")) {
        deviceCaps = new Set(val.substring(9).split('|').map(s => s.trim()).filter(Boolean));
        if (typeof peopleCaps === 'function') peopleCaps();
        groupCaps(); safetyCaps(); syncComposer();
        if (typeof renderBooks === 'function') renderBooks();
        return;
    }
    if (val.startsWith("SYS_RM_DONE:")) { noteRemoved(val.substring(12)); return; }
    if (val.startsWith("SYS_RM_ERR:"))  { showToast('Could not delete: ' + rmErrorText(val.substring(11)), 'error'); return; }

    // Firmware-ul mai vechi trimite textul asta ca mesaj obisnuit. Il
    // inghitim aici ca sa nu mai apara doua randuri de gunoi in chat la
    // fiecare comutare, si il folosim tot ca stare.
    if (val.startsWith("[SYS] Secure Mode:")) {
        confirmChannel(val.trim().toUpperCase().endsWith("ON") ? 1 : 0);
        return;
    }
    if (val === "[SYS] Power Mode Updated" || val === "[SYS] Team updated") return;

    // ---- colegii de echipa auziti pe radio ----
    if (val.startsWith("SYS_MATE:")) {
        const p = val.substring("SYS_MATE:".length).split("|");
        if (p.length >= 4) {
            updateTeammate(p[0], parseFloat(p[1]), parseFloat(p[2]), parseInt(p[3], 10));
        }
        return;
    }

    // ---- listarea cardului SD ----
    if (val === "SYS_LS_BEGIN") { sdFiles = []; return; }
    if (val.startsWith("SYS_LS:")) {
        const p = val.substring("SYS_LS:".length).split("|");
        sdFiles.push({ name: p[0], size: parseInt(p[1], 10) || 0 });
        return;
    }
    if (val === "SYS_LS_END") { sdListing = false; renderSDList(); return; }
    if (val.startsWith("SYS_LS_ERR:")) {
        sdListing = false;
        document.getElementById('sd-list').innerHTML =
            '<div class="empty">Card unavailable: ' + escapeHtml(val.substring(11)) + '</div>';
        return;
    }

    // ---- descarcarea unui fisier ----
    if (val.startsWith("SYS_FILE_BEGIN:")) {
        const p = val.substring("SYS_FILE_BEGIN:".length).split("|");
        if (dl) { dl.total = parseInt(p[1], 10) || 0; dl.got = 0; dl.chunks = []; }
        return;
    }
    if (val.startsWith("SYS_FILE_DATA:")) {
        if (!dl) return;
        try {
            const bin = atob(val.substring("SYS_FILE_DATA:".length));
            dl.chunks.push(bin);
            dl.got += bin.length;
            if (dl.total > 0) {
                document.getElementById('dl-fill').style.width =
                    Math.min(100, Math.round(dl.got * 100 / dl.total)) + '%';
            }
        } catch (e) { /* bucata stricata: mai bine lipseste decat sa crape */ }
        return;
    }
    if (val === "SYS_FILE_END") { finishDownload(); return; }

    // ---- incarcarea unei rute pe cardul aparatului ----
    if (val === "SYS_PUT_READY")        { sendNextUploadChunk(); return; }
    if (val.startsWith("SYS_PUT_ACK:")) { sendNextUploadChunk(); return; }
    if (val.startsWith("SYS_PUT_DONE:")) { finishUploadUI(val.substring(13)); return; }
    if (val.startsWith("SYS_PUT_ERR:"))  { failUpload(putErrorText(val.substring(12))); return; }

    // ---- actualizarea firmware-ului ----
    // Aparatul isi descarca singur imaginea; noi doar aratam pe unde e.
    if (val === "SYS_WOTA_NETOK") {
        if (ota?.netAck && !ota.stopping) {
            ota.netAck();
            ota.netAck = null;
            ota.advanced = Date.now();
            setOtaText('Starting update', 'Network details received by GLYPH');
        }
        return;
    }
    if (val === "SYS_WOTA_IDLE") {
        if (ota && ota.queried && !ota.expectReboot) failOta('GLYPH has no update in progress. Reconnect and try again');
        return;
    }
    if (val.startsWith("SYS_WOTA_BYTES:")) { noteOtaBytes(val.slice(15)); return; }
    if (val.startsWith("SYS_WOTA_STATE:")) { noteOtaState(val.substring(15)); return; }
    if (val.startsWith("SYS_WOTA_SIZE:"))  { noteOtaSize(parseInt(val.substring(14), 10)); return; }
    if (val.startsWith("SYS_WOTA_ERR:"))   { failOta(wotaErrorText(val.substring(13))); return; }
    if (val === "SYS_WOTA_DONE")           { noteOtaDone(); return; }
    if (val.startsWith("SYS_WOTA:"))       { noteOtaProgress(parseInt(val.substring(9), 10)); return; }

    // ---- confirmare venita pe radio de la un coechipier ----
    if (val.startsWith('SYS_TXSTATUS:')) {
        const match = /^SYS_TXSTATUS:(M[a-z0-9]{1,19})\|(sent|heard|relayed|failed|rejected)$/.exec(val);
        if (match && deviceCaps.has('txref')) {
            const [, id, status] = match;
            markTransmission(id,status);
            if (writingTx.has(id)) { writingTx.set(id, status); return; }
            clearTimeout(pendingTx.get(id)?.timer);
            pendingTx.delete(id);
            setMsgStatus(id, status);
        }
        return;
    }
    // Older radios supply no phone message ID. Never guess which message was acknowledged.
    if (val.startsWith('SYS_ACK:')) {
        if (!deviceCaps.has('txref')) showToast('Radio confirmation');
        return;
    }

    // ---- starea SOS ----
    if (val.startsWith("SYS_SOS:")) {
        const p = val.substring(8).split('|');
        if(Number(p[0])>0) closeExercises();
        setSosState(parseInt(p[0], 10), p[1] || '');
        return;
    }

    // ---- masurarea razei ----
    if (val.startsWith("SYS_RANGE:")) { noteRangeReply(val.substring(10)); return; }

    // ---- diagnostic ----
    if (val === "SYS_DIAG_BEGIN") { diagLines.length = 0; return; }
    if (val.startsWith("SYS_DIAG:")) { noteDiagLine(val.substring(9)); return; }
    if (val === "SYS_DIAG_END") { renderDiag(); return; }
    if (val.startsWith("SYS_FILE_ERR:")) {
        const quiet = dl && dl.action === 'glyphroute';
        dl = null;
        document.getElementById('dl-bar').classList.add('hidden');
        if (!quiet) showToast('Download failed: ' + val.substring(13), 'error');
        return;
    }

    // Aparatul trimite "[TX]: ..." DUPA o transmisie radio reusita. Inainte
    // il aruncam ca sa nu apara duplicat in chat; acum il folosim ca dovada
    // ca mesajul chiar a plecat, nu doar ca a ajuns la aparat prin Bluetooth.
    if (/^\[SYS\] SOS (failed|blocked)/.test(val)) {
        clearTimeout(sosWait); sosWait = null;
        showAlert('SOS not transmitted',escapeHtml(val.slice(6))+'. Call 112 in the EU if possible.');
        return;
    }
    if (val.startsWith("[TX SOS]:")) { showToast('SOS on air · reception unknown'); return; }
    if (val.startsWith("[TX]:")) { confirmOutgoing(val); return; }

    if (val.startsWith("[SYS] Transmit failed")
        || val.startsWith("[SYS] Encryption failed")
        || val.startsWith("[SYS] Radio unavailable")) {
        if (!deviceCaps.has('txref')) failOldestOutgoing();
        appendMsg(val, 'rx');
        return;
    }

    appendMsg(val, 'rx');
    logEvent('rx', /\((DM|group)\):/.test(val) ? '[private]' : val);
    feedTrip('rx');

    if (navigator.vibrate) navigator.vibrate(200);
    notifyIncoming(val);
}

// One message from the radio, as a notification. An SOS is an alert that
// shows even with the app open; a plain message only when it is not in view.
function notifyIncoming(val) {
    const parsed = parseMessage(val);
    if (parsed.isSys) return;
    if (/\bSOS\b/.test(val)) {
        notify('alert', 'SOS received', parsed.messageText || val,
               { tag: 'glyph-sos', urgent: true, evenIfVisible: true, tab: 'tab-comms' });
        return;
    }
    const from = parsed.username || 'GLYPH';
    notify('msg', from, parsed.messageText || val, { tag: 'glyph-msg', tab: 'tab-comms' });
}

function appendMsg(text, type, opts) {
    opts = opts || {};
    const box = document.getElementById('chat-box');
    if (type==='rx' && opts.restored && /^\[SYS\] (?:Device reports: NO GPS|Shutting down\.\.\.)$/i.test(text)) return;
    const empty = document.getElementById('chat-empty');
    if (empty) empty.remove();
    const div = document.createElement('div');

    if (type === 'rx') {
        let parsed = parseMessage(text);

        if (parsed.isSys) {
            div.className = 'msg rx sys-alert';
            div.innerHTML = `<span class="msg-username">[SYS]</span>${escapeHtml(parsed.messageText)}`;
        } else {
            const alarm = parsed.isSos || /(?:^|\s)SOS!(?:\s|$)/i.test(parsed.messageText);
            div.className = 'msg rx' + (alarm ? ' sos' : '');
            let displayName = alarm ? parsed.username + ' · SOS' : parsed.username;
            if (parsed.prefix) {
                displayName = `[${parsed.prefix}] ${displayName}`;
            }
            div.innerHTML = `<span class="msg-username">${escapeHtml(displayName)}</span>${escapeHtml(parsed.messageText)}`;
            // Someone on Meshtastic: a tap starts a private answer.
            const node = (parsed.username || '').match(/^(.+) \((?:public|DM)\)$/);
            if (node) {
                div.dataset.sender = node[1];
                const addr = node[1].match(/(?:^| )(![a-f0-9]{8})$/i);
                if (addr) div.dataset.address = addr[1];
                div.dataset.kind = parsed.username.endsWith('(DM)') ? 'dm' : 'public';
                if (!opts.restored && div.dataset.kind === 'dm' && (!addr || addr[1] !== directId)) {
                    fieldEl('incoming-dm').classList.remove('hidden');
                }
                div.addEventListener('click', e => {
                    if (e.target.closest('button')) return;
                    if (addr && people.has(addr[1])) startDirectMessage(addr[1]);
                    else openPeople(addr?.[1] || node[1]);
                });
            } else if (parsed.username.endsWith('(group)')) div.dataset.kind = 'group';
            else div.dataset.kind = 'team';
        }
    } else {
        div.className = `msg ${type}`;
        if (type === 'tx' && (opts.target ? opts.target !== 'public' : text.startsWith('/dm '))) div.classList.add('secure');
        const dm = text.match(/^\/dm (![a-f0-9]{8}) (.*)$/i);
        div.dataset.target = opts.target || dm?.[1] || '';
        div.innerText = dm ? dm[2] : text;
        if (div.dataset.target) {
            const tag = document.createElement('span');
            tag.className = 'msg-username';
            tag.textContent = dm ? 'Private · '+dm[1] : div.dataset.target;
            div.prepend(tag);
        }
        if (type === 'tx') {
            // Linia de stare de sub bula: "sending…" pana cand aparatul
            // confirma ca a plecat chiar pe radio.
            const st = document.createElement('span');
            st.className = 'msg-status ' + (opts.status || 'pending');
            st.innerText = txLabel(opts.status);
            div.appendChild(st);
        }
    }

    if (!div.classList.contains('sys-alert')) {
        const place = notePlace(text, type, opts.ts, !opts.restored);
        if (place) {
            const b = document.createElement('button');
            b.type = 'button';
            b.className = 'msg-place';
            b.innerHTML = PLACE_ICON_SVG + '<span>Show on map</span>';
            b.onclick = () => showPlace(place);
            div.insertBefore(b, div.querySelector('.msg-status'));
        }
    }

    if (opts.id) div.dataset.msgid = opts.id;
    box.appendChild(div);
    if (!opts.restored) {
        saveMessage({ target: opts.target, id: opts.id || newMsgId(), text, type,
                      status: opts.status || (type === 'tx' ? 'pending' : 'rx'),
                      ts: Date.now() });
    }
    while (box.querySelectorAll('.msg').length > MAX_CHAT_MESSAGES) box.querySelector('.msg').remove();
    if (box.dataset.ready) filterChat();
    box.scrollTop = box.scrollHeight;
}

// Web Bluetooth allows exactly ONE GATT operation at a time. A second
// write started before the first settles throws "GATT operation already
// in progress", and the old sendCmd swallowed that: the command was simply
// gone. In a route upload that is one chunk lost, the device stops
// acknowledging, and all the user saw was "no answer from the device".
// Everything now goes through one queue, in order, retried once.
let gattQueue = Promise.resolve();

function bleWrite(bytes) {
    if (!txChar) return Promise.reject(new Error('not connected'));
    return txChar.writeValueWithResponse
         ? txChar.writeValueWithResponse(bytes)
         : txChar.writeValue(bytes);
}

function sendCmd(cmd, opts) {
    const quiet = opts && opts.quiet;
    if (!txChar) {
        if (!quiet) showAlert("Offline", "Please connect to the device first.");
        return Promise.resolve(false);
    }
    const link = txChar;
    const bytes = new TextEncoder().encode(cmd + '\n');
    const run = gattQueue.then(async () => {
        if (link !== txChar) return false;
        try { await bleWrite(bytes); return link === txChar; }
        catch (e) {
            try {
                await new Promise(r => setTimeout(r, 60));
                if (link !== txChar) return false;
                await bleWrite(bytes);
                return true;
            } catch (e2) {
                console.error('BLE write failed:', e2);
                return false;
            }
        }
    });
    // The queue itself must never reject, or every later command is lost.
    gattQueue = run.then(() => {}, () => {});
    return run;
}

// What the device answers in SYS_PUT_ERR, in words.
function putErrorText(code) {
    const c = String(code || '').trim().toUpperCase();
    return ({
        'NO CARD':      'there is no memory card in GLYPH',
        'BAD NAME':     'GLYPH refused that file name',
        'TOO BIG':      'the file is larger than GLYPH accepts',
        'NO MEMORY':    'GLYPH could not open its own memory',
        'CANNOT WRITE': 'the card could not be written (locked or full)',
        'DECODE':       'a piece arrived damaged',
        'WRITE':        'the card stopped accepting data',
        'SHORT':        'part of the file never arrived',
        'OVERRUN':      'GLYPH received more than it expected',
        'NOT STARTED':  'GLYPH was not expecting a file'
    })[c] || c.toLowerCase() || 'unknown reason';
}

// What the device answers in SYS_WOTA_ERR, in words.
function wotaErrorText(code) {
    const c = String(code || '').trim().toUpperCase();
    if (c.startsWith('HTTP ')) return 'the site answered ' + c + ' for the firmware file';
    // No connection at all: most often too little memory for HTTPS next to Bluetooth.
    if (/\(FREE \d+ KB\)/.test(c)) return 'GLYPH could not open the site (' + c.toLowerCase() + '). Shut GLYPH down from Control, turn it on with its button, connect and try again';
    return ({
        'WIFI STALLED': 'GLYPH received no bytes for 45 seconds. Keep the 2.4 GHz hotspot on or use USB-C.',
        'NETWORK NOT FOUND': 'GLYPH cannot see the network. Check its exact name and enable 2.4 GHz.',
        'JOIN FAILED': 'Wi-Fi refused the connection. Check the password and 2.4 GHz compatibility.',
        'DEVICE BUSY': 'GLYPH prioritised a safety timer, alert, recording or transfer. Update later when idle.',
        'LOW POWER': 'Charge GLYPH before updating.',
        'ALREADY RUNNING':  'an update is already running on GLYPH',
        'NO SECOND SLOT':   'GLYPH has a single application partition, so it cannot update itself. Flash it once over USB with the two-slot table.',
        'BAD ARGS':         'GLYPH could not read the network details it was sent',
        'BAD HASH':         'the published checksum is malformed',
        'NO NETWORK GIVEN': 'the network details did not reach GLYPH',
        'BAD URL':          'the firmware address is not valid',
        'COULD NOT JOIN THE NETWORK': 'GLYPH could not join the network. Check the name and password, and that it is a 2.4 GHz network in range.',
        'SERVER DID NOT SAY THE SIZE': 'the site did not report the file size',
        'FILE TOO SMALL':   'the file on the site is too small to be firmware',
        'IMAGE LARGER THAN THE SLOT': 'the published image does not fit the update partition',
        'IMAGE DOES NOT MATCH THE PUBLISHED ONE': 'the downloaded image did not match the published checksum, so it was thrown away. Try again on a network you trust.',
        'STREAM LOST':      'the download was interrupted',
        'CONNECTION LOST':  'the Wi-Fi connection dropped during the download',
        'TOOK TOO LONG':    'the download took too long (weak Wi-Fi?)'
    })[c] || c.toLowerCase() || 'unknown reason';
}

// FIX: sendCmd este async, deci intoarce un Promise, care e MEREU truthy.
// "if (sendCmd(...))" era mereu adevarat -> mesajul aparea trimis in chat
// chiar si cand scrierea BLE esua. La fel in saveTeam/setPwr/setSecureMode.
async function sendTextInput() {
    const inp = document.getElementById('msg-input');
    const text = inp.value.trim();
    if (!text) return;
    if (inp.dataset.pending) return;
    const before = inp.value, key = destination();
    inp.dataset.pending = '1';
    try {
        if (await sendMessageText(text)) {
            if (destination() === key && before === inp.value) inp.value = '';
            else if (drafts.get(key) === before) drafts.delete(key);
        }
    } finally { delete inp.dataset.pending; }
}

async function sendMessageText(text) {
    if (!isConnected) { showAlert('No radio link','Connect GLYPH over Bluetooth.'); return false; }
    if (channelPending !== null || (!directId && !modeKnown)) {
        showToast('Wait for GLYPH to confirm the channel','warning'); return false;
    }
    const body = text;
    if (directId) {
        const p = people.get(directId);
        if (!p || !deviceCaps.has('mt') || !/^![\da-f]{8}$/i.test(directId)) {
            showAlert('Not sent','Refresh the node list and select the recipient again.'); return false;
        }
        if (!p.key) {
            // Older firmware asks for NodeInfo when sending the first DM.
            // Send no user text while the advertised key is missing.
            if (deviceCaps.has('addr')) {
                const addr = directId;
                showConfirm('Request the node key?', 'Send your NodeInfo over the radio. Your message stays here until you retry.', () => {
                    if (directId === addr && people.has(addr)) sendCmd('CMD_KEY:'+addr);
                }, 'Request key');
                return false;
            }
            showAlert('Waiting for key','Ask the other person to broadcast NodeInfo in Meshtastic. Refresh Private and retry. Your draft stays here.');
            refreshNodes(); return false;
        }
        text = '/dm '+directId+' '+text;
    } else if (/^(?:\/dm\b|CMD_|SYS_|[ABC]+@)/i.test(text)) {
        showAlert('Reserved command','Choose Private to address a Meshtastic node.'); return false;
    }
    if (new TextEncoder().encode(text).length > 190) {
        showAlert('Message too long','Shorten the message. Accents and emoji can take several bytes.'); return false;
    }
    const id = newMsgId();
    const target = destination();
    const wire = deviceCaps.has('txref')
        ? 'CMD_TX:' + id + '|' + (directId || String(chatMode)) + '|' + body
        : deviceCaps.has('addr')
        ? 'CMD_TEXT:' + (directId || String(chatMode)) + '|' + body
        : text;
    writingTx.set(id, null);
    const delivered = await sendCmd(wire);
    const early = writingTx.get(id);
    writingTx.delete(id);
    if (delivered || early) {
        appendMsg(text, 'tx', { id, target, status: early || 'pending' });
        if (!early) trackOutgoing(id, text);
        logEvent('tx', target === 'public' ? text : '[private]');
        feedTrip('tx');
        return true;
    }
    showAlert("Not sent", "The message could not be delivered to the device.");
    return false;
}
document.getElementById('msg-input').addEventListener('keypress', (e) => { if (e.key === 'Enter' && !e.isComposing) sendTextInput(); });

let teamCheck=null, powerCheck=null;
async function saveTeam() {
    const team = document.getElementById('inp-team').value.trim();
    if (!team) { showAlert("Invalid", "Team name cannot be empty."); return; }
    if (utf8ToBytes(team).length>16) {showToast('Team names must fit 16 bytes.', 'warning');return;}
    const link=txChar;
    if (!await sendCmd('CMD_TEAM:'+team) || txChar!==link) return;
    clearTimeout(teamCheck?.timer);
    teamCheck={value:team,timer:setTimeout(()=>{
        teamCheck=null;
        showToast('Team not confirmed. Check GLYPH.', 'warning');
    },6000)};
    sendCmd('CMD_STATE',{quiet:true});
}

function confirmPwr(mode) {
    let title = "Change Power Mode";
    let text = "";
    let modeCode = 0; 

    if (mode === 'NORMAL') {
        modeCode = 0;
        text = "GPS every second. LoRa messaging stays on.";
    } else if (mode === 'ECO') {
        modeCode = 1;
        text = "GPS every 10 seconds. LoRa messaging stays on.";
    } else if (mode === 'STEALTH') {
        modeCode = 2;
        text = "LoRa messages stop in both directions. A safety timer can turn the radio back on.";
    }

    showConfirm(title, text, () => { setPwr(mode, modeCode); });
}

async function setPwr(modeName, modeCode) {
    const link=txChar;
    if (!await sendCmd('CMD_PWR:'+modeCode) || txChar!==link) return;
    clearTimeout(powerCheck?.timer);
    powerCheck={value:modeCode,timer:setTimeout(()=>{
        powerCheck=null;
        showToast(modeName+' not confirmed. Check GLYPH.', 'warning');
    },6000)};
    sendCmd('CMD_STATE',{quiet:true});
}

async function setSecureMode(state) {
    // Cererea pleaca; afisajul se schimba abia cand aparatul confirma prin
    // SYS_SEC. Inainte butonul se aprindea imediat, deci daca scrierea prin
    // Bluetooth esua, aplicatia arata "secure" iar aparatul trimitea in clar.
    await requestChannel(state === 'ON' ? 1 : 0);
}

function applySecureState(on) {
    isSecureMode = on;
    document.getElementById('sec-pub').classList.toggle('active', !on);
    document.getElementById('sec-sec').classList.toggle('active', on);
    document.getElementById('sec-sec').classList.toggle('secure-on', on);
    document.getElementById('btn-send-msg').classList.toggle('secure', on);
    document.getElementById('msg-input').placeholder = on ? "Message to your team…" : "Message to everyone on Meshtastic…";
    renderSecureBadge();
    logEvent('mode', on ? 'secure on' : 'secure off');
}

// Insigna din antet: in ce mod esti se vede din orice tab, nu doar din Comms.
function renderSecureBadge() {
    const el = document.getElementById('sec-badge');
    if (!el) return;
    if (window.fieldBadge && fieldBadge(el)) return;
    el.classList.toggle('on', isSecureMode);
    el.innerHTML = isSecureMode
        ? '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.2">'
          + '<rect x="4" y="10" width="16" height="10" rx="2"/><path d="M8 10V7a4 4 0 0 1 8 0v3"/></svg>'
          + escapeHtml(currentTeam)
        : 'PUBLIC';
}

function markPowerMode(mode) {
    if (isNaN(mode) || mode < 0 || mode > 2) return;
    if(powerCheck && mode===powerCheck.value){
        clearTimeout(powerCheck.timer); powerCheck=null;
        showToast('Power mode confirmed','success');
    }
    const names = ['normal', 'eco', 'stealth'];
    names.forEach((n, i) => {
        const b = document.getElementById('pwr-' + n);
        if (b) b.classList.toggle('active', i === mode);
    });
}

let pressTimer;
let isLongPress = false;
let pressActive = null;

// BUG REPARAT: butoanele aveau si ontouchstart si onmousedown. Pe telefon,
// browserul trimite intai evenimentul de atingere si apoi il mai simuleaza
// o data pe cel de mouse - deci fiecare apasare pleca de doua ori catre
// aparat, iar tinerea apasata pornea doua cronometre. Evenimentele "pointer"
// sunt unul singur pentru atingere, mouse si stylus, deci problema dispare
// din radacina. pressActive taie si cazul in care un al doilea deget atinge
// alt buton inainte ca primul sa fie ridicat.
function btnDown(btnID, ev) {
    if (ev) ev.preventDefault();
    if (!isConnected || pressActive) return;
    pressActive = btnID;
    isLongPress = false;
    pressTimer = setTimeout(() => {
        isLongPress = true;
        sendCmd(btnID + "L@");
        if (navigator.vibrate) navigator.vibrate(50);
    }, 800);
}

function btnUp(btnID, ev) {
    if (ev) ev.preventDefault();
    clearTimeout(pressTimer);
    if (pressActive !== btnID) { pressActive = null; return; }
    pressActive = null;
    if (!isConnected) return;
    if (!isLongPress) sendCmd(btnID + "@");
}

// Degetul alunecat in afara butonului, sau un apel primit peste aplicatie:
// fara asta cronometrul de apasare lunga ramanea pornit si trimitea o
// comanda dupa ce utilizatorul credea ca a renuntat.
function btnCancel() {
    clearTimeout(pressTimer);
    pressActive = null;
    isLongPress = false;
}

function pressBtn(comboCode) { 
    sendCmd(comboCode); 
}

function confirmSOS() {
    if (!isConnected || sosState || sosWait) return openRescue();
    showConfirm('Broadcast SOS?', sosAudience()+'<br>Repeated radio alert with location if available. Does not call 112.', requestSOS, 'Start SOS');
}

function confirmShutdown() {
    showConfirm(
        "Shutdown System", 
        "Are you sure you want to shutdown the system?<br><br><span style='color: var(--danger); font-weight: bold;'>Connection will be lost.</span>", 
        () => { pressBtn('AC@'); }
    );
}

// Inside the Android app the page is served by the app itself from
// 127.0.0.1, so it never needed saving for offline: it always was.
const IN_APP = !!(window.GlyphNative && window.GlyphNative.isApp)
            || new URLSearchParams(location.search).get('app') === 'android';
if (IN_APP) document.getElementById('offline-foot').textContent = 'Works with no internet.';

// A newer version of the app has taken over. A reload picks up its code, but
// it also drops the Bluetooth link and whatever is under way, so it happens
// only while nothing would be lost; otherwise the new code simply loads the
// next time GLYPH is opened, or when the app goes to the background idle.
let updateReady = false;
function reloadIfIdle() {
    if (!updateReady) return;
    const busy = isConnected || reconnectTimer || up || dl || ota || activeSession
              || routePoints.length;
    if (!busy) location.reload();
}
document.addEventListener('visibilitychange', () => {
    if (document.visibilityState === 'hidden') reloadIfIdle();
});

if ('serviceWorker' in navigator) {
    // No controller yet means this is the first visit: the worker is about to
    // save the app on the phone, and nothing needs reloading when it takes over.
    const hadController = !!navigator.serviceWorker.controller;
    navigator.serviceWorker.register('./sw.js').then(reg => {
        // Offline the check simply fails; the saved copy keeps running.
        reg.update().catch(() => {});
        // FIX: versiunea veche a service worker-ului servea la infinit din cache,
        // deci utilizatorii nu primeau niciodata o actualizare a aplicatiei.
        if (reg.waiting) reg.waiting.postMessage({ type: 'SKIP_WAITING' });
        reg.addEventListener('updatefound', () => {
            const sw = reg.installing;
            if (!sw) return;
            sw.addEventListener('statechange', () => {
                if (sw.state === 'installed' && navigator.serviceWorker.controller) {
                    sw.postMessage({ type: 'SKIP_WAITING' });
                }
            });
        });
    }).catch(()=>{});
    navigator.serviceWorker.addEventListener('controllerchange', () => {
        if (!hadController) {
            if (!IN_APP) showToast('Saved on this phone: GLYPH now opens without internet', 'success');
            return;
        }
        updateReady = true;
        reloadIfIdle();
    });
}

// Installing as an app: Chrome offers it once the page qualifies (manifest
// and service worker). The button is shown only while that offer stands;
// on iPhone there is no offer, the app is added from the Share menu.
let installPrompt = null;
window.addEventListener('beforeinstallprompt', (e) => {
    e.preventDefault();
    installPrompt = e;
    const btn = document.getElementById('btn-install');
    if (btn) btn.classList.remove('hidden');
});
window.addEventListener('appinstalled', () => {
    installPrompt = null;
    const btn = document.getElementById('btn-install');
    if (btn) btn.classList.add('hidden');
    showToast('GLYPH is installed', 'success');
});
async function installApp() {
    if (!installPrompt) return;
    const offer = installPrompt;
    installPrompt = null;
    document.getElementById('btn-install').classList.add('hidden');
    offer.prompt();
    try { await offer.userChoice; } catch (e) {}
}


/* ======================================================================
   HARTA SI RUTELE KML
   Portat din vizualizatorul KML separat, cu doua diferente:
   - foloseste stilul aplicatiei, nu Tailwind (aplicatia nu trebuie sa
     depinda de un CDN ca sa mearga partea de Bluetooth);
   - harta se initializeaza abia cand deschizi tab-ul, fiindca Leaflet isi
     masoara containerul la creare si un container ascuns are inaltime zero.
   ====================================================================== */

let map = null, mainPolyline = null, dotIcon = null;
let streetLayer = null, satelliteLayer = null, isSatellite = false;
let routePoints = [], markers = [];
let mode = 'draw';
let deviceMarker = null, lastDeviceFix = null;

// Urmarirea aparatului: harta se muta singura dupa GLYPH pana cand utili-
// zatorul trage de ea. Atunci se opreste, altfel i-am smuci harta din mana
// la fiecare pozitie noua. Butonul de tinta o porneste la loc.
let followDevice = true;
let liveTrack = null;              // traseul desenat in timpul inregistrarii
let importedTrack = null;          // un traseu deschis din lista sau de pe card
let pinLayer = null;               // puncte primite prin radio
const mateMarkers = {};            // colegii de echipa, dupa nume

function showToast(message, type) {
    const wrap = document.getElementById('toasts');
    const el = document.createElement('div');
    el.className = 'toast' + (type ? ' ' + type : '');
    el.innerText = message;
    for (const old of wrap.querySelectorAll('.toast')) {
        if (old.innerText===message || (!old.matches('.warning,.error') && !['warning','error'].includes(type))) old.remove();
    }
    wrap.appendChild(el);
    setTimeout(() => el.remove(), Math.max(2600, String(message).length * 60));
}

// Din "45.123456,25.654321" scoatem o pozitie; "NO FIX" intoarce null.
function parseFixFromTelemetry(text) {
    if (!text || text.indexOf('NO FIX') !== -1) return null;
    const parts = text.split(',');
    if (parts.length < 2) return null;
    const lat = parseFloat(parts[0]), lng = parseFloat(parts[1]);
    if (isNaN(lat) || isNaN(lng)) return null;
    if (lat < -90 || lat > 90 || lng < -180 || lng > 180) return null;
    return { lat, lng };
}

// Aparatul apare pe harta ca un punct distinct, ca sa vezi traseul desenat
// si pozitia lui reala in acelasi loc.
function updateDeviceMarker(lat, lng) {
    if (!map) return;
    const pos = L.latLng(lat, lng);
    if (deviceMarker) {
        deviceMarker.setLatLng(pos);
        if (followDevice) {
            // Doar deplasare lina, nu si zoom: pozitiile vin la 5 secunde si
            // o animatie mai lunga decat atat nu s-ar termina niciodata.
            map.panTo(pos, { animate: true, duration: .6 });
        }
        return;
    }

    // Prima pozitie: sarim direct acolo, la un zoom din care se vede strada.
    // O animatie de la vederea pe toata tara ar dura secunde bune si ar fi
    // intrerupta de urmatoarea pozitie, lasand harta blocata la mijloc.
    if (followDevice) map.setView(pos, Math.max(map.getZoom(), 15), { animate: false });
    deviceMarker = L.marker(pos, {
        icon: L.divIcon({
            className: '',
            html: '<div style="width:16px;height:16px;border-radius:50%;background:#35D07F;border:3px solid #0B0C0E;box-shadow:0 0 0 3px rgba(53,208,127,.35)"></div>',
            iconSize: [16, 16], iconAnchor: [8, 8]
        }),
        title: 'GLYPH device'
    }).addTo(map);
}

// Sharp tiles. A phone shows 2-3 device pixels per CSS pixel, so a plain
// 256 px tile was stretched and every label looked soft. With &scale=2 Google
// draws the same tile at 512 px with labels twice as big; kept at Leaflet's
// 256 px it lands at full density, labels at their usual size. A screen with
// one pixel per pixel gets the plain tile, under half the data.
const TILE_SCALE = (window.devicePixelRatio || 1) > 1.2 ? '&scale=2' : '';
const TILE_URLS = {
    street:    'https://mt1.google.com/vt/lyrs=m&x={x}&y={y}&z={z}' + TILE_SCALE,
    satellite: 'https://mt1.google.com/vt/lyrs=y&x={x}&y={y}&z={z}' + TILE_SCALE
};

/* ---------- the dark map ---------- */
// Two maps, merged tile by tile (mapSource), drawn by protomaps-leaflet as
// vector tiles, sharp at any zoom:
// - in detail, down to footpaths: OpenFreeMap's OpenStreetMap tiles
//   (openfreemap.org: free, no key, commercial use allowed). Online, and
//   offline wherever they were seen or saved: sw.js keeps the tiles looked
//   at, "Save area" and "Save for this route" keep tiles on purpose;
// - the whole world to zoom 6, inside the app (/map/world.pmtiles,
//   mobile/modules/glyph-web): what shows with no signal anywhere else.
const NATIVE_MAPS = !!(window.GlyphNative && GlyphNative.features && GlyphNative.features.maps && GlyphNative.maps);
const MAP_LANG = String(navigator.language || 'en').slice(0, 2).toLowerCase();
let vectorMaps = null;     // null: not known yet; true: the vector map; false: image tiles (no map library)
let vectorGroup = null;    // the dark map's layer

// GLYPH's dark map. Protomaps' own dark style draws roads in #333 on #1f1f1f
// and names in #525252: elegant on a monitor, unreadable on a phone in the
// sun. Same layout, brighter: light roads, main roads in amber, paths and
// tracks in a warm tan that stands out in green forest, white names.
const GLYPH_DARK = {
    background: '#0f1824', earth: '#16181b', water: '#1d3a57',
    park_a: '#142a1c', park_b: '#173021', wood_a: '#13281b', wood_b: '#152c1e',
    scrub_a: '#1a271d', scrub_b: '#1c2a1f', glacier: '#2b323b', sand: '#2b2a23', beach: '#2f2d26',
    hospital: '#2b2226', industrial: '#202125', school: '#272328', zoo: '#1a281c', military: '#2b2424',
    pedestrian: '#2a2c31', aerodrome: '#1e2024', runway: '#3b3e45', pier: '#3b3e45', buildings: '#272a2f',
    tunnel_other_casing: '#0d0e10', tunnel_minor_casing: '#0d0e10', tunnel_link_casing: '#0d0e10',
    tunnel_major_casing: '#0d0e10', tunnel_highway_casing: '#0d0e10',
    tunnel_other: '#4a4335', tunnel_minor: '#3a3d44', tunnel_link: '#454952', tunnel_major: '#545964', tunnel_highway: '#6b5a33',
    minor_service_casing: '#0d0e10', minor_casing: '#0d0e10', link_casing: '#0d0e10',
    major_casing_late: '#0d0e10', highway_casing_late: '#0d0e10', major_casing_early: '#0d0e10', highway_casing_early: '#0d0e10',
    other: '#b39463', minor_service: '#4b4f58', minor_a: '#6a6f7a', minor_b: '#5a5f69', link: '#7d838f',
    major: '#9aa0ad', highway: '#d2a64a', railway: '#80858f', boundaries: '#8592ad',
    bridges_other_casing: '#0d0e10', bridges_minor_casing: '#0d0e10', bridges_link_casing: '#0d0e10',
    bridges_major_casing: '#0d0e10', bridges_highway_casing: '#0d0e10',
    bridges_other: '#b39463', bridges_minor: '#6a6f7a', bridges_link: '#7d838f', bridges_major: '#9aa0ad', bridges_highway: '#d2a64a',
    roads_label_minor: '#a3a9b3', roads_label_minor_halo: '#101114',
    roads_label_major: '#c8cdd6', roads_label_major_halo: '#101114',
    ocean_label: '#86a9cc', subplace_label: '#b2b7bf', subplace_label_halo: '#101114',
    city_label: '#eef0f3', city_label_halo: '#0b0c0e', state_label: '#8d939e', state_label_halo: '#101114',
    country_label: '#c2c7cf', address_label: '#9aa0a8', address_label_halo: '#101114',
    pois: { blue: '#4FA8CC', green: '#3BD27F', lapis: '#5B83F0', pink: '#F06CC2', red: '#F46A88',
            slategray: '#A9A9B5', tangerine: '#F5A87E', turquoise: '#21CFDD' },
    landcover: { grassland: 'rgba(30, 44, 31, 1)', barren: 'rgba(40, 40, 37, 1)', urban_area: 'rgba(32, 33, 36, 1)',
                 farmland: 'rgba(29, 36, 29, 1)', glacier: 'rgba(48, 52, 58, 1)', scrub: 'rgba(31, 38, 29, 1)',
                 forest: 'rgba(19, 40, 28, 1)' }
};

// The detailed map: OpenFreeMap's weekly build, as its TileJSON names it. The
// last one seen is kept for offline use.
const OFM_TILEJSON = 'https://tiles.openfreemap.org/planet';
const OFM_KEY = 'glyph_ofm_tiles';
let ofmTiles = 'https://tiles.openfreemap.org/planet/20260927_080001_pt/{z}/{x}/{y}.pbf';
try { const t = localStorage.getItem(OFM_KEY); if (t) ofmTiles = t; } catch (e) {}
const DETAIL_FROM = 6;     // data zoom of the first detailed tiles (map zoom 7)
const DETAIL_DEEPEST = 14; // OpenFreeMap's deepest; the map enlarges it beyond
const WORLD_MAX = 6;       // the world map's deepest zoom
const MAP_ATTRIBUTION = '<a href="https://openfreemap.org" target="_blank">OpenFreeMap</a> '
    + '<a href="https://www.openmaptiles.org/" target="_blank">&copy; OpenMapTiles</a> '
    + 'Data from <a href="https://www.openstreetmap.org/copyright" target="_blank">OpenStreetMap</a>';

// One address per tile whichever weekly build it came from, so a tile saved
// this week still answers next week. sw.js keys its caches the same way.
function tileKey(url) {
    return String(url).replace(/^(https:\/\/tiles\.openfreemap\.org\/planet\/)[^/]+\//, '$1_/');
}

// True when OpenFreeMap has published a newer build since last time.
async function refreshOfmTiles() {
    if (!navigator.onLine) return false;
    try {
        const r = await fetchWithin(OFM_TILEJSON, { cache: 'no-store' }, 6000);
        const t = ((await r.json()).tiles || [])[0];
        if (!t || !t.includes('{z}') || t === ofmTiles) return false;
        ofmTiles = t;
        try { localStorage.setItem(OFM_KEY, t); } catch (e) {}
        return true;
    } catch (e) {
        return false;
    }
}

// A world tile for any zoom: past zoom 6 a deeper tile takes its piece of
// the zoom-6 tile, enlarged. Layer names get "w_", so the world's rules and
// the detailed map's never draw the same tile.
const worldParents = new Map();     // the last few zoom-6 tiles read
function worldParent(world, p, ts) {
    const key = p.z + '/' + p.x + '/' + p.y;
    let hit = worldParents.get(key);
    if (!hit) {
        hit = world.get(p, ts).catch(e => { worldParents.delete(key); throw e; });
        worldParents.set(key, hit);
        if (worldParents.size > 48) worldParents.delete(worldParents.keys().next().value);
    }
    return hit;
}

async function worldTile(world, c, ts) {
    const up = Math.max(0, c.z - WORLD_MAX), k = 1 << up;
    const p = { z: c.z - up, x: c.x >> up, y: c.y >> up };
    const layers = await worldParent(world, p, ts);
    const ix = (c.x - p.x * k) * ts, iy = (c.y - p.y * k) * ts;
    const out = new Map();
    for (const [name, feats] of layers) {
        if (!up) { out.set('w_' + name, feats); continue; }
        const kept = [];
        for (const f of feats) {
            const b = f.bbox;
            const bbox = { minX: b.minX * k - ix, minY: b.minY * k - iy, maxX: b.maxX * k - ix, maxY: b.maxY * k - iy };
            if (bbox.maxX < -ts / 2 || bbox.minX > ts * 1.5 || bbox.maxY < -ts / 2 || bbox.minY > ts * 1.5) continue;
            const geom = f.geom.map(line => line.map(pt => {
                const q = Object.create(Object.getPrototypeOf(pt));
                q.x = pt.x * k - ix;
                q.y = pt.y * k - iy;
                return q;
            }));
            kept.push(Object.assign({}, f, { geom, bbox }));
        }
        out.set('w_' + name, kept);
    }
    return out;
}

// The dark map's tiles: the detailed one where there is one (online, or seen
// or saved before), else the world's. One source for both, so a tile carries
// the names of one map only, never two sets on top of each other.
function mapSource() {
    const detail = new protomapsL.ZxySource(ofmTiles, true);
    const world = NATIVE_MAPS ? new protomapsL.PmtilesSource('/map/world.pmtiles', false) : null;
    return {
        get: async (c, ts) => {
            if (c.z >= DETAIL_FROM || !world) {
                try {
                    const data = await detail.get(c, ts);
                    markDetail(c,true);
                    return data;
                }
                catch (e) { if (e && e.name === 'AbortError') throw e; }
            }
            markDetail(c,false);
            return world ? worldTile(world, c, ts) : new Map();
        }
    };
}

// GLYPH's dark look for OpenStreetMap (the OpenMapTiles schema): the same
// colours as the world map, main roads in amber, footpaths and tracks as
// tan dashes that stand out in forest, peaks with their height.
function detailPaintRules() {
    const P = protomapsL, D = GLYPH_DARK;
    const w = stops => P.exp(1.6, stops);
    const plus = (stops, d) => stops.map(([z, v]) => [z, v + d]);
    const isClass = list => (z, f) => list.includes(f.props.class) && f.props.brunnel !== 'tunnel';
    const fills = {
        wood: D.landcover.forest, grass: D.landcover.grassland, farmland: D.landcover.farmland,
        wetland: '#17282a', sand: D.sand, ice: D.landcover.glacier, rock: D.landcover.barren
    };
    const uses = {
        residential: D.landcover.urban_area, suburb: D.landcover.urban_area, neighbourhood: D.landcover.urban_area,
        industrial: D.industrial, commercial: D.industrial, retail: D.industrial, railway: D.industrial,
        cemetery: '#1a241c', hospital: D.hospital, school: D.school, university: D.school, college: D.school,
        military: D.military, quarry: D.landcover.barren, stadium: D.zoo, pitch: D.zoo, playground: D.zoo
    };
    const ROADS = [
        // classes, colour, width by zoom, first zoom
        [['motorway', 'trunk'], D.highway, [[5, .6], [10, 1.6], [14, 4], [18, 16]], 5],
        [['primary'], D.major, [[7, .5], [10, 1.2], [14, 3.4], [18, 14]], 7],
        [['secondary'], D.major, [[9, .4], [11, 1], [14, 2.8], [18, 12]], 9],
        [['tertiary'], D.link, [[10, .4], [12, 1], [14, 2.4], [18, 10]], 10],
        [['minor', 'busway', 'raceway'], D.minor_a, [[12, .4], [14, 1.6], [18, 8]], 12],
        [['service'], D.minor_service, [[13, .3], [15, 1], [18, 5]], 14]
    ];
    const rules = [
        { dataLayer: 'landcover', symbolizer: new P.PolygonSymbolizer({ fill: (z, f) => fills[f.props.class] || D.landcover.scrub }) },
        { dataLayer: 'landuse', symbolizer: new P.PolygonSymbolizer({ fill: (z, f) => uses[f.props.class] || 'transparent' }) },
        { dataLayer: 'park', symbolizer: new P.PolygonSymbolizer({ fill: D.park_b }) },
        { dataLayer: 'water', symbolizer: new P.PolygonSymbolizer({ fill: D.water }) },
        { dataLayer: 'waterway', symbolizer: new P.LineSymbolizer({ color: '#2a5a85', width: w([[8, .5], [12, 1.4], [14, 3], [18, 12]]) }),
          filter: (z, f) => f.props.class === 'river' },
        { dataLayer: 'waterway', minzoom: 12, symbolizer: new P.LineSymbolizer({ color: '#2a5a85', width: w([[12, .4], [14, 1], [18, 4]]) }),
          filter: (z, f) => f.props.class !== 'river' },
        { dataLayer: 'aeroway', minzoom: 11, symbolizer: new P.LineSymbolizer({ color: D.runway, width: w([[11, 1], [14, 6], [18, 30]]) }),
          filter: (z, f) => f.props.class === 'runway' },
        { dataLayer: 'building', minzoom: 14, symbolizer: new P.PolygonSymbolizer({ fill: D.buildings }) },
        { dataLayer: 'boundary', symbolizer: new P.LineSymbolizer({ color: D.boundaries, width: 1.3, dash: [4, 3] }),
          filter: (z, f) => f.props.admin_level <= 2 && !f.props.maritime },
        { dataLayer: 'boundary', minzoom: 7, symbolizer: new P.LineSymbolizer({ color: D.boundaries, width: .7, dash: [3, 3], opacity: .7 }),
          filter: (z, f) => f.props.admin_level > 2 && f.props.admin_level <= 4 && !f.props.maritime },
        // Tracks and footpaths: the reason a hiking map exists.
        { dataLayer: 'transportation', minzoom: 12, symbolizer: new P.LineSymbolizer({ color: D.other, width: w([[12, .8], [15, 1.6], [18, 3]]), dash: [4, 2] }),
          filter: isClass(['track']) },
        { dataLayer: 'transportation', minzoom: 13, symbolizer: new P.LineSymbolizer({ color: D.other, width: w([[13, .8], [15, 1.4], [18, 2.6]]), dash: [2, 2] }),
          filter: isClass(['path']) },
        { dataLayer: 'transportation', minzoom: 9, symbolizer: new P.LineSymbolizer({ color: D.railway, width: w([[9, .5], [14, 1.4], [18, 3]]), dash: [6, 2] }),
          filter: isClass(['rail', 'transit']) },
        { dataLayer: 'transportation', minzoom: 8, symbolizer: new P.LineSymbolizer({ color: '#3f6f9a', width: 1, dash: [5, 3] }),
          filter: (z, f) => f.props.class === 'ferry' }
    ];
    // Dark edges under the roads first, then the roads, smallest first.
    for (const [classes, , stops, minzoom] of ROADS.slice().reverse()) {
        if (minzoom >= 12) continue;
        rules.push({ dataLayer: 'transportation', minzoom: Math.max(minzoom, 10),
            symbolizer: new P.LineSymbolizer({ color: '#0d0e10', width: w(plus(stops, 1.6)), lineCap: 'round', lineJoin: 'round' }),
            filter: isClass(classes) });
    }
    for (const [classes, color, stops, minzoom] of ROADS.slice().reverse()) {
        rules.push({ dataLayer: 'transportation', minzoom,
            symbolizer: new P.LineSymbolizer({ color, width: w(stops), lineCap: 'round', lineJoin: 'round' }),
            filter: isClass(classes) });
    }
    return rules;
}

// OSM tags of the places a hiker sleeps or shelters (OpenMapTiles poi.subclass).
const MAP_HUTS = ['alpine_hut', 'wilderness_hut', 'shelter'];

function detailLabelRules() {
    const P = protomapsL, D = GLYPH_DARK;
    const NAME = ['name:' + MAP_LANG, 'name:latin', 'name'];
    const place = (classes, font, minzoom) => ({ dataLayer: 'place', minzoom,
        symbolizer: new P.CenteredTextSymbolizer({ labelProps: NAME, fill: D.city_label, stroke: D.city_label_halo, width: 2, font }),
        filter: (z, f) => classes.includes(f.props.class) });
    return [
        place(['country'], '600 13px sans-serif', 0),
        place(['city'], '600 15px sans-serif', 0),
        place(['state'], '400 12px sans-serif', 0),
        place(['town'], '600 13px sans-serif', 9),
        place(['village'], '500 12px sans-serif', 11),
        place(['suburb', 'quarter'], '400 12px sans-serif', 12),
        place(['hamlet', 'isolated_dwelling', 'locality', 'neighbourhood'], '400 11px sans-serif', 13),
        // Mountain huts and shelters: "⌂ Rifugio Auronzo", close up. Before the
        // peaks, so a hut on a saddle keeps its name when the two collide.
        { dataLayer: 'poi', minzoom: 13,
          symbolizer: new P.CenteredTextSymbolizer({ labelProps: ['_label'], fill: '#f2c27a', stroke: '#101114', width: 2,
                                                     font: '600 11px sans-serif', maxLineChars: 40 }),
          filter: (z, f) => {
              const p = f.props;
              if (!MAP_HUTS.includes(p.subclass)) return false;
              if (p._label === undefined) p._label = '⌂ ' + (p['name:' + MAP_LANG] || p['name:latin'] || p.name || '');
              return true;
          } },
        // A peak: "▲ Omu 2505 m". The text is made once, in the filter.
        // Peaks from zoom 11, saddles and the rest only close up.
        { dataLayer: 'mountain_peak', minzoom: 11,
          symbolizer: new P.CenteredTextSymbolizer({ labelProps: ['_label'], fill: '#e3d3b0', stroke: '#101114', width: 2,
                                                     font: '500 11px sans-serif', maxLineChars: 40 }),
          filter: (z, f) => {
              const p = f.props;
              if (z < 14 && p.class !== 'peak' && p.class !== 'volcano') return false;
              if (p._label === undefined) {
                  const name = p['name:' + MAP_LANG] || p['name:latin'] || p.name || '';
                  p._label = '▲ ' + name + (p.ele ? ' ' + Math.round(p.ele) + ' m' : '');
              }
              return true;
          } },
        { dataLayer: 'water_name',
          symbolizer: new P.CenteredTextSymbolizer({ labelProps: NAME, fill: D.ocean_label, font: 'italic 400 12px sans-serif' }) },
        { dataLayer: 'waterway', minzoom: 12,
          symbolizer: new P.LineLabelSymbolizer({ labelProps: NAME, fill: D.ocean_label, stroke: '#101114', width: 2, font: 'italic 400 11px sans-serif' }),
          filter: (z, f) => f.props.class === 'river' },
        { dataLayer: 'transportation_name', minzoom: 13,
          symbolizer: new P.LineLabelSymbolizer({ labelProps: NAME, fill: D.roads_label_major, stroke: D.roads_label_major_halo, width: 2, font: '400 11px sans-serif' }),
          filter: (z, f) => !['path', 'track'].includes(f.props.class) }
    ];
}

// The dark map's layer, with the current OpenFreeMap build. False without
// the map library (then the map shows image tiles).
async function buildVectorMaps() {
    if (typeof protomapsL === 'undefined' || typeof L === 'undefined') return false;
    try {
        const prefix = r => Object.assign({}, r, { dataLayer: 'w_' + r.dataLayer });
        const layer = protomapsL.leafletLayer({
            url: ofmTiles, maxDataZoom: DETAIL_DEEPEST, maxZoom: 20,
            paintRules: protomapsL.paintRules(GLYPH_DARK).map(prefix).concat(detailPaintRules()),
            labelRules: protomapsL.labelRules(GLYPH_DARK, MAP_LANG).map(prefix).concat(detailLabelRules()),
            backgroundColor: GLYPH_DARK.earth, attribution: MAP_ATTRIBUTION
        });
        // Its own source in place of the one made from the address: the
        // detailed map, else the world map (mapSource).
        layer.views = new Map([['', new protomapsL.View(new protomapsL.TileCache(mapSource(), 512), DETAIL_DEEPEST, 1)]]);
        const old = vectorGroup;
        vectorGroup = layer;
        if (map && old && map.hasLayer(old)) map.removeLayer(old);
        return true;
    } catch (e) {
        return false;
    }
}

function refreshOnlineNote() {
    document.getElementById('offline-note').classList.toggle('show', !navigator.onLine);
    const text = document.getElementById('offline-note-text');
    if (text && vectorMaps) {
        text.textContent = 'Offline · straight lines only';
    }
}
window.addEventListener('online', refreshOnlineNote);
window.addEventListener('offline', refreshOnlineNote);

function initMapIfNeeded() {
    if (map) { setTimeout(() => map.invalidateSize(), 60); refreshOnlineNote(); return; }

    if (typeof L === 'undefined') {
        document.getElementById('map-fail').classList.add('show');
        return;
    }

    map = L.map('map', { zoomControl: false }).setView([45.9432, 24.9668], 6);
    L.control.zoom({ position: 'bottomright' }).addTo(map);
    compactCredits();

    // crossOrigin: the tile server allows it, and a readable tile is kept for
    // offline at its real size. Without it every tile was opaque, which the
    // browser counts as megabytes against the phone's storage, so very few
    // fitted in the offline map.
    // Zoom 20 is the last level Google draws for both: past it satellite
    // turns into a "no imagery" square, so the map stops there.
    streetLayer = L.tileLayer(TILE_URLS.street,
        { attribution: '&copy; Google', maxZoom: 20, crossOrigin: true });
    satelliteLayer = L.tileLayer(TILE_URLS.satellite,
        { attribution: '&copy; Google', maxZoom: 20, crossOrigin: true });
    setupFieldMap();
    applyMapStyle();
    // The dark map, then a check for a newer OpenFreeMap build.
    if (vectorMaps === null) {
        buildVectorMaps()
            .catch(() => false)
            .then(ok => { vectorMaps = ok; applyMapStyle(); refreshOnlineNote(); })
            .then(() => refreshOfmTiles())
            .then(newer => { if (newer && vectorMaps) buildVectorMaps().then(applyMapStyle); });
    }

    mainPolyline = L.polyline([], {
        color: '#0A84FF', weight: 5, opacity: .9, lineJoin: 'round'
    }).addTo(map);

    dotIcon = L.divIcon({
        className: '',
        html: '<div style="width:12px;height:12px;border-radius:50%;background:#0A84FF;border:2.5px solid #fff;box-shadow:0 1px 4px rgba(0,0,0,.5)"></div>',
        iconSize: [12, 12], iconAnchor: [6, 6]
    });

    map.on('click', e => { if (mode === 'draw') addPointToRoute(e.latlng); });

    // Tras de harta cu degetul = "vreau sa ma uit in alta parte". Urmarirea
    // se opreste, altfel harta ar sari inapoi la GLYPH dupa 5 secunde.
    map.on('dragstart', () => { followDevice = false; updateFollowButton(); });

    // Apasare lunga = trimite punctul asta echipei pe radio.
    map.on('contextmenu', e => sendPinOverLora(e.latlng));

    map.getContainer().style.cursor = 'crosshair';

    drawAllPlaces();
    drawGlyphRoute();

    // Daca aparatul are deja fix, pornim de acolo - e locul care te intereseaza.
    if (lastDeviceFix) {
        updateDeviceMarker(lastDeviceFix.lat, lastDeviceFix.lng);
        map.setView([lastDeviceFix.lat, lastDeviceFix.lng], 15);
    }
    updateFollowButton();

    refreshOnlineNote();
    setTimeout(() => map.invalidateSize(), 60);
}

// Uneltele de traseu stau ascunse: harta ia tot ecranul, care e ce vrei sa
// vezi cat mergi. Butonul-creion le cheama cand chiar desenezi ceva.
// Leaflet trebuie anuntat dupa ce se schimba inaltimea, altfel deseneaza
// harta la dimensiunea veche si raman dungi gri.
function toggleSheet() {
    const sheet = document.getElementById('route-sheet');
    const open = sheet.classList.toggle('gone') === false;
    const btn = document.getElementById('btn-edit');
    if (btn) {
        btn.classList.toggle('editing', open);
        btn.setAttribute('aria-expanded', open ? 'true' : 'false');
    }
    if (map) setTimeout(() => map.invalidateSize(), 240);
}

// The route panel and the tab bar float over the bottom of the map. A route
// is fitted into what shows above them, or its far end hides behind the panel.
function fitPadding() {
    const box = map.getContainer().getBoundingClientRect();
    const sheet = document.getElementById('route-sheet');
    const nav = document.querySelector('.bottom-nav');
    let top = nav ? nav.getBoundingClientRect().top : box.bottom;
    if (sheet && !sheet.classList.contains('gone')) top = Math.min(top, sheet.getBoundingClientRect().top);
    return { paddingTopLeft: [24, 76], paddingBottomRight: [64, Math.max(24, box.bottom - top + 20)] };
}

// The KML tools (name, save, open) stay folded: most routes simply go to
// GLYPH, and the map needs the room.
function toggleKmlRow() {
    const open = document.getElementById('kml-row').classList.toggle('hidden') === false;
    const btn = document.getElementById('btn-kml-more');
    btn.classList.toggle('on', open);
    btn.setAttribute('aria-expanded', open ? 'true' : 'false');
}

// Once a route is found the form folds into one line, so the route shows.
function showRouteSummary(text) {
    document.getElementById('route-summary-text').textContent = text;
    document.getElementById('route-form').classList.add('hidden');
    document.getElementById('route-summary').classList.remove('hidden');
}

function editRoute() {
    document.getElementById('route-form').classList.remove('hidden');
    document.getElementById('route-summary').classList.add('hidden');
}

function addPointToRoute(latlng) {
    routePoints.push(latlng);
    markers.push(L.marker(latlng, { icon: dotIcon, interactive: false }).addTo(map));
    updateMapVisuals();
}

function calculateTotalDistance() {
    if (routePoints.length < 2) return '0.00';
    let total = 0;
    for (let i = 0; i < routePoints.length - 1; i++) {
        total += routePoints[i].distanceTo(routePoints[i + 1]);
    }
    return (total / 1000).toFixed(2);
}

function updateMapVisuals() {
    mainPolyline.setLatLngs(routePoints);
    renderDistance();
}

// BUG REPARAT: cifra arata doar lungimea traseului DESENAT cu degetul. Cat
// inregistrai, se desena traseul verde pe harta si scria 0.00 km, ceea ce e
// exact informatia pe care o cauti in momentul ala. Acum, cand aparatul
// inregistreaza, arata distanta parcursa; altfel, lungimea traseului desenat.
function renderDistance() {
    const el = document.getElementById('distance-display');
    const lbl = document.getElementById('distance-label');
    if (!el) return;

    if (typeof activeSession !== 'undefined' && activeSession && activeSession.points.length > 1) {
        el.innerText = sessionDistanceKm(activeSession.points).toFixed(2) + ' km';
        if (lbl) lbl.innerText = 'Recorded';
        el.classList.add('rec');
        return;
    }
    el.innerText = calculateTotalDistance() + ' km';
    if (lbl) lbl.innerText = 'Route';
    el.classList.remove('rec');
}

function setMode(newMode) {
    mode = newMode;
    const draw = mode === 'draw';
    document.getElementById('btn-mode-draw').classList.toggle('active', draw);
    document.getElementById('btn-mode-route').classList.toggle('active', !draw);
    document.getElementById('route-section').classList.toggle('hidden', draw);
    if (map) map.getContainer().style.cursor = draw ? 'crosshair' : 'grab';
    showToast(draw ? 'Tap the map to add points' : 'Enter two places, then calculate');
    // The list of places takes a moment to read: start while the user types.
    if (!draw) loadPlaces().catch(() => {});
}

// Two looks: the dark map (the default, offline in the app, easy on the eyes
// at night) and satellite. The choice is kept.
const MAP_STYLE_KEY = 'glyph_map_style';
const MAP_STYLES = { dark: 'Dark map', satellite: 'Satellite' };
let mapStyle = 'dark';
try { const s = localStorage.getItem(MAP_STYLE_KEY); if (MAP_STYLES[s]) mapStyle = s; } catch (e) {}

function applyMapStyle() {
    if (!map) return;
    isSatellite = (mapStyle === 'satellite');
    // The streets: the offline map in the app, online tiles elsewhere; none
    // yet while the app is still opening its map.
    const streets = vectorMaps ? vectorGroup : (vectorMaps === false ? streetLayer : null);
    const want = isSatellite ? satelliteLayer : streets;
    for (const l of [streetLayer, satelliteLayer, vectorGroup]) {
        if (l && l !== want && map.hasLayer(l)) map.removeLayer(l);
    }
    if (want && !map.hasLayer(want)) want.addTo(map);
    // Online street tiles are light: the dark look inverts them.
    document.querySelector('.map-wrap').classList.toggle('map-dark', !isSatellite && !vectorMaps);
    document.getElementById('btn-save-area').setAttribute('aria-label',
        'Save this area of the ' + AREA[areaLayer()].name + ' for use offline');
    const b = document.getElementById('btn-style');
    if (b) {
        b.setAttribute('aria-label', 'Map: ' + MAP_STYLES[mapStyle] + '. Switch to '
            + MAP_STYLES[isSatellite ? 'dark' : 'satellite']);
        b.classList.toggle('on', isSatellite);
    }
}

function toggleMapStyle() {
    if (!map) return;
    mapStyle = isSatellite ? 'dark' : 'satellite';
    try { localStorage.setItem(MAP_STYLE_KEY, mapStyle); } catch (e) {}
    applyMapStyle();
    showToast(isSatellite ? 'Satellite: needs internet, or a saved area' : 'Dark map');
    if (typeof refreshOnlineNote === 'function') refreshOnlineNote();
}

/* ---------- saved map areas ---------- */
// "Save area" keeps every tile of what the map shows now, and "Save for this
// route" every tile along the route, from the current zoom down to footpath
// level, in a cache the service worker never trims (sw.js, SAVED_TILE_CACHE):
// browsing can push out tiles that were merely seen, never a saved area. The
// addresses are the ones the map asks for (tileKey), so with no signal it
// finds them.
const SAVED_TILE_CACHE = 'GLYPH-tiles-saved-v1';
const VIEWED_TILE_CACHE = 'GLYPH-tiles-v2';   // sw.js, TILE_CACHE
const AREAS_KEY = 'glyph_saved_areas';
// Per look: the most tiles one save takes, the deepest zoom worth having,
// and a typical tile's size. Satellite: about 200 MB, a valley with its
// trails. The detailed map is far lighter, and its zoom 14 already holds
// every footpath (the map enlarges it from there).
const AREA = {
    vector:    { max: 8000, deepest: DETAIL_DEEPEST, kb: 25, name: 'dark map' },
    satellite: { max: 3000, deepest: 17, kb: 70, name: 'satellite view' },
    street:    { max: 3000, deepest: 17, kb: 20, name: 'street map' }
};
// How far either side of a route its map is kept, in km.
const ROUTE_MARGIN_KM = { vector: 2, satellite: 1, street: 1 };
let areaJob = null;

// The look on the map now, and the address of its tiles.
function areaLayer() { return isSatellite ? 'satellite' : vectorMaps ? 'vector' : 'street'; }
function areaTiles(layer) { return layer === 'vector' ? ofmTiles : TILE_URLS[layer]; }
// The tiles' own zoom: the vector map draws zoom z from tiles of zoom z - 1.
function areaZoom(layer) { return Math.max(1, Math.round(map.getZoom()) - (layer === 'vector' ? 1 : 0)); }

function loadAreas() {
    try { return JSON.parse(localStorage.getItem(AREAS_KEY)) || []; } catch (e) { return []; }
}
function storeAreas(list) {
    try { localStorage.setItem(AREAS_KEY, JSON.stringify(list)); } catch (e) {}
    refreshAreasRow();
}

function refreshAreasRow() {
    const row = document.getElementById('btn-clear-areas');
    if (!row) return;
    const list = loadAreas();
    const areas = document.getElementById('area-list');
    areas.replaceChildren();
    document.getElementById('saved-maps').classList.toggle('hidden', !list.length);
    for (const a of [...list].reverse()) {
        if (![a.n,a.s,a.e,a.w].every(Number.isFinite)) continue;
        const btn = document.createElement('button');
        btn.className = 'action';
        const title = document.createElement('span'), detail = document.createElement('span');
        title.textContent = ((a.n+a.s)/2).toFixed(3)+', '+((a.e+a.w)/2).toFixed(3);
        detail.className = 'sub';
        detail.textContent = (a.layer === 'satellite' ? 'Imagery' : 'Map')+' · '+a.tiles+' tiles · '+new Date(a.at).toLocaleDateString();
        title.append(detail);
        btn.append(title);
        btn.onclick = () => {
            switchTab('tab-map');
            followDevice = false; updateFollowButton();
            if (isSatellite !== (a.layer === 'satellite')) toggleMapStyle();
            requestAnimationFrame(() => map.fitBounds([[a.s,a.w],[a.n,a.e]], {padding:[24,36]}));
        };
        areas.append(btn);
    }
    row.classList.toggle('hidden', !list.length);
    const tiles = list.reduce((n, a) => n + (a.tiles || 0), 0);
    document.getElementById('areas-sub').textContent =
        list.length + (list.length === 1 ? ' area, ' : ' areas, ') + tiles.toLocaleString() + ' map tiles';
}

// What became of a saved area. The panel it was written under is gone, so
// it comes as a toast, held long enough to read.
function setAreaNote(text, kind) {
    if (text) showToast(text, kind === 'ok' ? 'success' : kind === 'error' ? 'error' : 'warning');
}

// Tile x/y of a point at zoom z (Web Mercator, the map's own grid).
function tileXY(lat, lng, z) {
    const n = 1 << z;
    const la = Math.max(-85.0511, Math.min(85.0511, lat)) * Math.PI / 180;
    const x = Math.floor((lng + 180) / 360 * n);
    const y = Math.floor((1 - Math.log(Math.tan(la) + 1 / Math.cos(la)) / Math.PI) / 2 * n);
    return { x: Math.max(0, Math.min(n - 1, x)), y: Math.max(0, Math.min(n - 1, y)) };
}

function areaRange(bounds, z) {
    const nw = tileXY(bounds.getNorth(), Math.max(-180, bounds.getWest()), z);
    const se = tileXY(bounds.getSouth(), Math.min(179.9999, bounds.getEast()), z);
    return { z, x0: nw.x, x1: se.x, y0: nw.y, y1: se.y,
             count: (se.x - nw.x + 1) * (se.y - nw.y + 1) };
}

// The zoom levels to save: the current one and as many deeper ones as fit.
function planArea(bounds, fromZ, layer) {
    const levels = [];
    let total = 0;
    for (let z = fromZ; z <= Math.max(fromZ, AREA[layer].deepest); z++) {
        const r = areaRange(bounds, z);
        if (total + r.count > AREA[layer].max) break;
        levels.push(r);
        total += r.count;
    }
    return { levels, total };
}

// The tiles within [km] of a route at zoom z. The route is sampled every half
// tile (a dense route from OSRM has a point every few metres), and around
// each sample go the tiles within the margin.
function routeTiles(points, z, km) {
    const n = 1 << z, set = new Set();
    const kmPerTile = lat => 40075 * Math.cos(lat * Math.PI / 180) / n;
    const north = points.reduce((m, p) => Math.max(m, Math.abs(p.lat)), 0);
    const stepKm = kmPerTile(Math.min(north, 85)) / 2;
    const add = (lat, lng) => {
        const t = tileXY(lat, lng, z), r = Math.ceil(km / kmPerTile(lat));
        for (let dx = -r; dx <= r; dx++)
            for (let dy = -r; dy <= r; dy++) {
                const y = t.y + dy;
                if (y >= 0 && y < n) set.add(((t.x + dx) % n + n) % n + '/' + y);
            }
    };
    let since = Infinity;     // km walked since the last sample
    for (let i = 0; i < points.length; i++) {
        const a = points[i], b = points[i + 1];
        if (since >= stepKm) { add(a.lat, a.lng); since = 0; }
        if (!b) { if (since) add(a.lat, a.lng); break; }
        const d = a.distanceTo(b) / 1000;
        let at = stepKm - since;
        for (; at < d; at += stepKm) add(a.lat + (b.lat - a.lat) * at / d, a.lng + (b.lng - a.lng) * at / d);
        since = d - (at - stepKm);
    }
    return { z, tiles: [...set].map(k => k.split('/').map(Number)), count: set.size };
}

// Zoom levels along a route, from the overview down: as deep as fits.
function planRoute(points, layer) {
    const levels = [];
    let total = 0;
    const first = layer === 'vector' ? DETAIL_FROM : 10;
    for (let z = first; z <= AREA[layer].deepest; z++) {
        const r = routeTiles(points, z, ROUTE_MARGIN_KM[layer]);
        if (total + r.count > AREA[layer].max) break;
        levels.push(r);
        total += r.count;
    }
    return { levels, total };
}

function canSaveMaps() {
    if (!map || areaJob) return false;
    if (!('caches' in window)) { setAreaNote('This phone cannot keep map areas.', 'error'); return false; }
    if (!navigator.onLine) {
        setAreaNote('Saving a map downloads it, which needs internet. What you saved before still works.', 'warn');
        return false;
    }
    return true;
}

function confirmSave(title, what, layer, plan, extra) {
    const lastZ = plan.levels[plan.levels.length - 1].z;
    const mb = Math.max(1, Math.round(plan.total * AREA[layer].kb / 1024));
    showConfirm(title,
        'GLYPH downloads <b>' + plan.total.toLocaleString() + '</b> map tiles '
      + '(about <b>' + mb + ' MB</b>) of the ' + AREA[layer].name + ', ' + what + '.'
      + (lastZ < AREA[layer].deepest ? '<br><br>' + extra : '')
      + (navigator.connection && navigator.connection.type === 'cellular'
            ? '<br><br>You are on mobile data.' : ''),
        () => runAreaJob(layer, plan));
}

function saveMapArea() {
    if (!canSaveMaps()) return;
    const layer = areaLayer();
    const fromZ = areaZoom(layer);
    const plan = planArea(map.getBounds(), fromZ, layer);
    if (!plan.levels.length) {
        setAreaNote('This view is too big to save. Zoom in on the area you need, then save it.', 'warn');
        return;
    }
    confirmSave('Save this area offline?', 'what the map shows now, down to footpaths', layer, plan,
        'For the closest zoom too, zoom in on a smaller area first.');
}

// Before a trip: the map along the route, a band on either side of it.
function saveRouteMap() {
    if (routePoints.length < 2) { showToast('Draw or find a route first', 'warning'); return; }
    if (!canSaveMaps()) return;
    const layer = areaLayer();
    const plan = planRoute(routePoints, layer);
    if (!plan.levels.length) { setAreaNote('This route is too long to save in one go.', 'warn'); return; }
    plan.bounds = L.latLngBounds(routePoints);
    confirmSave('Save the map for this route?',
        ROUTE_MARGIN_KM[layer] + ' km either side of the route', layer, plan,
        'The route is long, so its closest zoom is left out. Save a stretch at a time for more detail.');
}

async function runAreaJob(layer, plan) {
    const job = { stop: false, done: 0, failed: 0, total: plan.total };
    areaJob = job;
    document.getElementById('btn-save-area').disabled = true;
    setAreaNote('');
    document.getElementById('area-name').textContent = 'Saving map area…';
    document.getElementById('area-fill').style.width = '0%';
    document.getElementById('area-bar').classList.remove('hidden');
    // Ask the phone not to clear the saved maps when space runs low.
    try { if (navigator.storage && navigator.storage.persist) navigator.storage.persist(); } catch (e) {}

    const template = areaTiles(layer);
    const tile = (z, x, y) => template.replace('{z}', z).replace('{x}', x).replace('{y}', y);
    const queue = [];
    for (const r of plan.levels) {
        if (r.tiles) { for (const [x, y] of r.tiles) queue.push(tile(r.z, x, y)); continue; }
        for (let x = r.x0; x <= r.x1; x++)
            for (let y = r.y0; y <= r.y1; y++) queue.push(tile(r.z, x, y));
    }

    let saved, seen;
    try {
        saved = await caches.open(SAVED_TILE_CACHE);
        seen = await caches.open(VIEWED_TILE_CACHE);
    } catch (e) {
        finishAreaJob(job, 'The phone did not let GLYPH keep map tiles.', 'error');
        return;
    }

    const step = async (url) => {
        const key = tileKey(url);
        if (await saved.match(key, { ignoreVary: true })) return;
        // A tile already looked at moves over without downloading it again.
        const old = await seen.match(key, { ignoreVary: true });
        if (old) { await saved.put(key, old); return; }
        // no-store: the service worker lets it through, so it is not also
        // kept a second time among the viewed tiles.
        const res = await fetchWithin(url, { mode: 'cors', cache: 'no-store' }, 20000);
        if (!res.ok) throw new Error('HTTP ' + res.status);
        await saved.put(key, res);
    };

    let next = 0, lastPaint = 0;
    const paint = () => {
        document.getElementById('area-fill').style.width = (job.done * 100 / job.total).toFixed(1) + '%';
        document.getElementById('area-name').textContent =
            'Saving map area: ' + job.done.toLocaleString() + ' / ' + job.total.toLocaleString();
    };
    const worker = async () => {
        while (!job.stop && next < queue.length) {
            const url = queue[next++];
            try { await step(url); }
            catch (e) {
                job.failed++;
                // Gone offline, or the phone is out of space: no point going on.
                if (e && e.name === 'QuotaExceededError') job.stop = 'full';
                else if (!navigator.onLine) job.stop = 'offline';
            }
            job.done++;
            const now = performance.now();
            if (now - lastPaint > 150) { lastPaint = now; paint(); }
        }
    };
    await Promise.all(Array.from({ length: 6 }, worker));
    paint();

    // Deleted from Settings while it ran: nothing of it is left to list.
    if (job.cleared) { finishAreaJob(job, '', ''); return; }
    const kept = job.done - job.failed;
    if (kept > 0) {
        const b = plan.bounds || map.getBounds();
        const list = loadAreas();
        list.push({ n: +b.getNorth().toFixed(5), s: +b.getSouth().toFixed(5),
                    e: +b.getEast().toFixed(5), w: +b.getWest().toFixed(5),
                    z0: plan.levels[0].z, z1: plan.levels[plan.levels.length - 1].z,
                    layer, tiles: kept, at: Date.now() });
        storeAreas(list);
    }
    const k = kept.toLocaleString();
    if (job.stop === true) finishAreaJob(job, 'Stopped. The ' + k + ' tiles saved so far work offline.', 'warn');
    else if (job.stop === 'full') finishAreaJob(job, 'The phone is out of space. ' + k + ' tiles were kept.', 'error');
    else if (job.stop === 'offline') finishAreaJob(job, 'The connection dropped. ' + k + ' tiles were kept; save again to finish.', 'warn');
    else if (job.failed) finishAreaJob(job, 'Saved, except ' + job.failed + ' tiles that did not download. Save again to fill them in.', 'warn');
    else finishAreaJob(job, 'Saved. This area now opens with no signal.', 'ok');
}

function finishAreaJob(job, text, kind) {
    if (areaJob === job) areaJob = null;
    document.getElementById('area-bar').classList.add('hidden');
    document.getElementById('btn-save-area').disabled = false;
    setAreaNote(text, kind);
}

function cancelMapArea() { if (areaJob) areaJob.stop = true; }

function clearMapAreas() {
    showConfirm('Delete saved map areas?',
        'The map keeps working, but those places will need internet again. '
      + 'Places you have only looked at stay until newer ones push them out.',
        async () => {
            if (areaJob) { areaJob.stop = true; areaJob.cleared = true; }
            try { await caches.delete(SAVED_TILE_CACHE); } catch (e) {}
            storeAreas([]);
            showToast('Saved map areas deleted', 'success');
        });
}

refreshAreasRow();

// "Romania" for "romania", "Țara" for "tara": search ignores case and accents.
function foldText(s) {
    return String(s || '').normalize('NFD').replace(/[\u0300-\u036f]/g, '').toLowerCase();
}

/* ---------- firmware over a USB-C cable (in the Android app) ---------- */
// The app carries the published firmware (flasher/ in its web packs) and
// writes it over the phone's USB-C port, the way the computer flasher does:
// no computer, no internet, and a blank device works too. The writing runs
// natively (GlyphNative.usb); progress comes as 'glyph-flash' events.
const NATIVE_USB = !!(window.GlyphNative && GlyphNative.features && GlyphNative.features.usb && GlyphNative.usb);
let usbFlashing = false;
let appFirmware = null;     // firmware.json of the copy inside the app

const USB_INTRO_KEY = 'glyph_usb_intro_seen';
let usbFirstRun = false;

async function loadAppFirmware() {
    try {
        const r = await fetch('../flasher/firmware.json', { cache: 'no-store' });
        if (r.ok) appFirmware = await r.json();
    } catch (e) {}
    const sub = document.getElementById('usb-sub');
    if (sub && appFirmware) sub.textContent = 'Installs ' + appFirmware.version + ', the build inside this app';
    showUsbIntro();   // the screen may have opened before the version was read
}

function showUsbIntro() {
    const ver = appFirmware ? appFirmware.version : '';
    document.getElementById('usb-intro').textContent = (usbFirstRun
        ? 'First, give your GLYPH its software. It comes inside this app'
        : 'GLYPH gets the firmware inside this app')
        + (ver ? ' (' + ver + ')' : '') + ', over a USB-C cable: no computer needed.';
}

if (NATIVE_USB) {
    document.getElementById('btn-usb-open').classList.remove('hidden');
    loadAppFirmware();
}

function setUsbNote(text, kind) {
    const el = document.getElementById('usb-note');
    el.textContent = text || '';
    kind = kind || 'info';
    el.className = 'setup-error' + (text ? '' : ' hidden') + (kind !== 'error' ? ' ' + kind : '');
}

// The install screen. First run: the welcome, with a way past it for a
// GLYPH that already has its firmware; later, from Control.
function openUsbSetup(first) {
    if (!NATIVE_USB) return false;
    usbFirstRun = !!first;
    const el = document.getElementById('usb-setup');
    el.classList.remove('done');
    document.getElementById('usb-title').textContent = first ? 'Welcome to GLYPH' : 'Install firmware';
    showUsbIntro();
    document.getElementById('usb-skip').textContent = first ? 'Skip' : 'Close';
    document.getElementById('usb-ready').classList.toggle('hidden', !first);
    document.getElementById('btn-usb-flash').textContent = 'Install';
    document.getElementById('usb-factory').checked = false;
    setUsbNote('');
    el.classList.add('show');
    el.setAttribute('aria-hidden', 'false');
    return true;
}

function closeUsbSetup() {
    if (usbFlashing) { setUsbNote('Wait until GLYPH restarts, or tap Stop.', 'info'); return; }
    const el = document.getElementById('usb-setup');
    el.classList.remove('show');
    el.setAttribute('aria-hidden', 'true');
    if (usbFirstRun) {
        usbFirstRun = false;
        try { localStorage.setItem(USB_INTRO_KEY, '1'); } catch (e) {}
        maybeShowGuide();
    }
}

async function startUsbFlash() {
    if (!NATIVE_USB || usbFlashing) return;
    if (ota || checkingImage) { setUsbNote('Finish the Wi-Fi update first.', 'error'); return; }
    const setup = document.getElementById('usb-setup');
    if (setup.classList.contains('done')) { closeUsbSetup(); return; }
    let found = [];
    try { found = await GlyphNative.usb.devices(); } catch (e) {}
    if (!found.length) {
        setUsbNote('GLYPH is not plugged in. Use a USB-C cable that carries data (some only charge), '
            + 'then tap Install again.', 'error');
        return;
    }
    const factory = document.getElementById('usb-factory').checked;
    if (factory) {
        showConfirm('Erase everything?',
            'GLYPH forgets its name, settings, pairing and the route in its memory, as if new. '
          + 'Tracks and files on the card stay.',
            () => runUsbFlash(true));
        return;
    }
    runUsbFlash(false);
}

const USB_STAGES = {
    permission: 'Waiting for Android to allow USB…',
    connect: 'Starting GLYPH’s bootloader…',
    write: 'Writing',
    verify: 'Checking what was written…',
    restart: 'Restarting GLYPH…'
};

async function runUsbFlash(factoryReset) {
    usbFlashing = true;
    document.getElementById('btn-usb-flash').disabled = true;
    document.getElementById('usb-bar').classList.remove('hidden');
    document.getElementById('usb-fill').style.width = '0%';
    document.getElementById('usb-name').textContent = USB_STAGES.permission;
    setUsbNote('Keep GLYPH plugged in.');
    try {
        await GlyphNative.usb.flash({ factoryReset });
        setUsbNote('');
        document.getElementById('usb-setup').classList.add('done');
        document.getElementById('btn-usb-flash').textContent = 'Continue';
        showToast('Firmware installed', 'success');
    } catch (e) {
        setUsbNote((e && e.message) || 'The install stopped.', 'error');
    } finally {
        usbFlashing = false;
        document.getElementById('btn-usb-flash').disabled = false;
        document.getElementById('usb-bar').classList.add('hidden');
    }
}

function cancelUsbFlash() {
    if (NATIVE_USB) GlyphNative.usb.cancel().catch(() => {});
}

window.addEventListener('glyph-flash', e => {
    const d = e.detail || {};
    const name = document.getElementById('usb-name');
    if (d.stage === 'write' && d.total) {
        const pct = d.written * 100 / d.total;
        document.getElementById('usb-fill').style.width = pct.toFixed(1) + '%';
        name.textContent = 'Writing ' + Math.round(pct) + '%';
    } else if (USB_STAGES[d.stage]) {
        name.textContent = USB_STAGES[d.stage];
    }
});

function undoLastPoint() {
    if (!routePoints.length) { showToast('Nothing to undo', 'warning'); return; }
    routePoints.pop();
    map.removeLayer(markers.pop());
    updateMapVisuals();
}

function clearMap(quiet) {
    if (!routePoints.length) return;
    routePoints = [];
    markers.forEach(m => map.removeLayer(m));
    markers = [];
    updateMapVisuals();
    if (quiet) return;
    editRoute();
    showToast('Route cleared', 'success');
}

// Butonul de tinta duce la GLYPH, nu la telefon. Aplicatia nu mai cere
// deloc locatia telefonului: pozitia care conteaza e a aparatului de pe
// teren, iar telefonul poate fi la 40 de km distanta, in masina.
function locateUser() {
    if (!map) return;
    if (!lastDeviceFix) {
        showToast('No position from GLYPH yet', 'warning');
        return;
    }
    followDevice = true;
    updateFollowButton();
    map.setView([lastDeviceFix.lat, lastDeviceFix.lng], Math.max(map.getZoom(), 15));
    showToast('Following GLYPH', 'success');
}

function updateFollowButton() {
    const b = document.getElementById('btn-follow');
    if (b) b.classList.toggle('on', followDevice && !!lastDeviceFix);
}

/* ---------- traseul desenat in timp real cat inregistreaza ---------- */
function clearLiveTrack() {
    if (liveTrack && map) { map.removeLayer(liveTrack); }
    liveTrack = null;
}

function addLiveTrackPoint(lat, lon, newLine=false) {
    if (!map) return;                       // tab-ul hartii inca nedeschis
    if (!liveTrack) {
        liveTrack = L.polyline([], {
            color: '#35D07F', weight: 5, opacity: .95, lineJoin: 'round'
        }).addTo(map);
    }
    if (newLine && liveTrack.getLatLngs().length) {
        const parts = liveTrack.getLatLngs();
        liveTrack.setLatLngs([...(Array.isArray(parts[0]) ? parts : [parts]), [[lat,lon]]]);
    } else {
        const parts = liveTrack.getLatLngs();
        liveTrack.addLatLng([lat,lon], Array.isArray(parts[0]) ? parts.at(-1) : parts);
    }
    renderDistance();
}

// Un traseu deschis din lista de sesiuni sau descarcat de pe cardul SD.
function drawImportedTrack(latlngs) {
    if (!map || !latlngs.length) return;
    if (importedTrack) map.removeLayer(importedTrack);
    importedTrack = L.polyline(latlngs, {
        color: '#FFB020', weight: 4, opacity: .9, dashArray: '1 8', lineCap: 'round'
    }).addTo(map);
    followDevice = false;
    updateFollowButton();
    map.fitBounds(importedTrack.getBounds(), fitPadding());
}

/* ---------- the route GLYPH is following ---------- */
// GLYPH names the route it follows in SYS_ROUTE, with its file. The phone
// draws it from its own copy of what it sent, or fetches the file from GLYPH
// once, so after a reconnect (or a restart of the app) it is on the map again.
const SENT_ROUTES_KEY = 'glyph.sentRoutes';
let glyphRouteLayer = null, glyphRouteFile = null, glyphRoutePts = null;
let glyphRouteAsked = null;        // the file fetched on this link: asked once

function sentRoutes() {
    try { return JSON.parse(localStorage.getItem(SENT_ROUTES_KEY) || '{}') || {}; }
    catch (e) { return {}; }
}

// pts: [[lat, lon], ...]. The three newest are kept.
function rememberSentRoute(file, pts) {
    const all = sentRoutes();
    all[file] = { pts: pts.map(p => [+p[0].toFixed(6), +p[1].toFixed(6)]), at: Date.now() };
    const out = {};
    Object.keys(all).sort((a, b) => all[b].at - all[a].at).slice(0, 3).forEach(k => { out[k] = all[k]; });
    try { localStorage.setItem(SENT_ROUTES_KEY, JSON.stringify(out)); } catch (e) {}
}

// Called on every SYS_ROUTE. A copy whose length differs from GLYPH's is
// another route under the same name, and is fetched again.
function syncGlyphRoute(route) {
    if (!route || !route.file) return;               // firmware older than "routeclear"
    if (route.file === glyphRouteFile && glyphRoutePts) return;
    const copy = sentRoutes()[route.file];
    if (copy && Math.abs(sessionDistanceKm(copy.pts) * 1000 - route.totalM)
                <= Math.max(100, route.totalM * 0.05)) {
        showGlyphRoute(route.file, copy.pts);
        return;
    }
    if (glyphRouteAsked === route.file || dl || up) return;
    glyphRouteAsked = route.file;
    dl = { name: route.file, action: 'glyphroute', chunks: [], total: 0, got: 0 };
    document.getElementById('dl-bar').classList.remove('hidden');
    document.getElementById('dl-name').innerText = 'The route GLYPH is following';
    document.getElementById('dl-fill').style.width = '0%';
    sendCmd('CMD_GET:' + route.file, { quiet: true });
}

function showGlyphRoute(file, pts) {
    glyphRouteFile = file;
    glyphRoutePts = pts;
    drawGlyphRoute();
}

function drawGlyphRoute() {
    if (!map || !glyphRoutePts) return;
    if (glyphRouteLayer) map.removeLayer(glyphRouteLayer);
    glyphRouteLayer = L.polyline(trackLines(glyphRoutePts,false), {
        color: '#5E5CE6', weight: 5, opacity: .85, lineJoin: 'round', interactive: false
    }).addTo(map);
    glyphRouteLayer.bringToBack();
    // Shown whole only when nothing else is there to look at.
    if (!lastDeviceFix && !routePoints.length) map.fitBounds(glyphRouteLayer.getBounds(), fitPadding());
}

function hideGlyphRoute() {
    if (glyphRouteLayer && map) map.removeLayer(glyphRouteLayer);
    glyphRouteLayer = null;
    glyphRouteFile = null;
    glyphRoutePts = null;
}

/* ---------- colegii de echipa auziti pe radio ---------- */
function updateTeammate(name, lat, lon, ageSec) {
    if (!map || isNaN(lat) || isNaN(lon) || (lat === 0 && lon === 0)) return;
    // O pozitie de acum jumatate de ora nu mai spune unde e omul. O aratam
    // stinsa in loc s-o stergem: "a fost aici" e tot o informatie utila.
    const stale = ageSec > 900;
    const color = stale ? '#6B7280' : '#FFB020';
    const html = '<div style="display:flex;flex-direction:column;align-items:center">'
        + '<div style="width:13px;height:13px;border-radius:50%;background:' + color
        + ';border:2px solid #0B0C0E;box-shadow:0 0 0 2px rgba(0,0,0,.5)"></div>'
        + '<span style="margin-top:2px;font:600 10px system-ui;color:' + color
        + ';text-shadow:0 1px 3px #000;white-space:nowrap">' + escapeHtml(name) + '</span></div>';

    const icon = L.divIcon({ className: '', html, iconSize: [13, 26], iconAnchor: [6.5, 6.5] });
    if (mateMarkers[name]) {
        mateMarkers[name].setLatLng([lat, lon]).setIcon(icon);
    } else {
        mateMarkers[name] = L.marker([lat, lon], { icon, title: name }).addTo(map);
    }
    mateMarkers[name].bindPopup(escapeHtml(name) + '<br>'
        + (stale ? Math.round(ageSec / 60) + ' min ago' : 'just now'));
}

function clearTeammates() {
    Object.keys(mateMarkers).forEach(k => {
        if (map) map.removeLayer(mateMarkers[k]);
        delete mateMarkers[k];
    });
}

/* ---------- places in messages, on the map ---------- */
// Every message that carries a position becomes a pin: one typed, the "Send
// position" chip, a long press on the map, a teammate's SOS. The pins live in
// msgPlaces, not only on the map: a position that arrived before the map was
// first opened used to be dropped (the map did not exist yet). They are
// rebuilt from the saved conversation when the app starts, and each message
// with a position gets a "Show on map" button.
const MAX_PLACES = 60;
const msgPlaces = [];

// The position written in a message, in the forms GLYPH and people use:
// "46.92341,26.36122", "LAT:46.92341 LON:26.36122" (an SOS),
// "46.9234N 26.3612E", geo:46.9,26.3 and map links (?q=46.9,26.3, @46.9,26.3).
function findPosition(text) {
    const t = String(text);
    const forms = [
        [/LAT\s*[:=]?\s*(-?\d{1,2}(?:\.\d+)?)[\s,;|]*LON\s*[:=]?\s*(-?\d{1,3}(?:\.\d+)?)/i, false],
        [/(?:geo:|[?&](?:q|ll|query)=|@)(-?\d{1,2}\.\d+),\s*(-?\d{1,3}\.\d+)/i, false],
        [/(?<![\d.])(\d{1,2}\.\d{2,})\s*°?\s*([NS])[\s,;]+(\d{1,3}\.\d{2,})\s*°?\s*([EW])\b/i, true],
        [/(?<![\d.])(-?\d{1,2}\.\d{3,})\s*[,;]\s*(-?\d{1,3}\.\d{3,})(?![\d.])/, false],
    ];
    for (const [re, hemi] of forms) {
        const m = t.match(re);
        if (!m) continue;
        const lat = hemi ? parseFloat(m[1]) * (/s/i.test(m[2]) ? -1 : 1) : parseFloat(m[1]);
        const lon = hemi ? parseFloat(m[3]) * (/w/i.test(m[4]) ? -1 : 1) : parseFloat(m[2]);
        if (isNaN(lat) || isNaN(lon) || Math.abs(lat) > 90 || Math.abs(lon) > 180) continue;
        if (Math.abs(lat) < 0.001 && Math.abs(lon) < 0.001) continue;   // "no fix" sends 0,0
        return { lat, lon };
    }
    return null;
}

// Remembers the position in a message, pins it, and returns it (or null).
function notePlace(text, type, ts, live) {
    const pos = findPosition(text);
    if (!pos) return null;
    let who = 'You', sos = false;
    if (type === 'rx') {
        const p = parseMessage(text);
        if (p.isSys) return null;
        who = p.username || 'Teammate';
        sos = !!p.isSos;
    }
    const place = { lat: pos.lat, lon: pos.lon, who, sos, mine: type === 'tx',
                    ts: ts || Date.now(), marker: null };
    msgPlaces.push(place);
    while (msgPlaces.length > MAX_PLACES) {
        const old = msgPlaces.shift();
        if (old.marker && pinLayer) pinLayer.removeLayer(old.marker);
    }
    drawPlace(place);
    if (live && type === 'rx' && !sos) showToast(who + ' sent a position: it is on the map');
    return place;
}

function ensurePinLayer() {
    if (!pinLayer && map) pinLayer = L.layerGroup().addTo(map);
    return pinLayer;
}

function placeIcon(p) {
    const color = p.sos ? '#FF453A' : p.mine ? '#0A84FF' : '#FFB020';
    const html = '<div class="place-pin' + (p.sos ? ' sos' : p.mine ? ' mine' : '') + '" style="--c:' + color + '">'
        + '<span class="place-dot"></span>'
        + '<span class="place-name">' + escapeHtml(p.sos ? p.who + ' SOS' : p.who) + '</span></div>';
    return L.divIcon({ className: '', html, iconSize: [16, 16], iconAnchor: [8, 8], popupAnchor: [0, -8] });
}

function placePopup(p) {
    const at = new Date(p.ts);
    const today = new Date().toDateString() === at.toDateString();
    let when = (today ? '' : at.toLocaleDateString() + ' ')
        + at.toLocaleTimeString([], { hour: '2-digit', minute: '2-digit' });
    if (lastDeviceFix && typeof fmtDist === 'function') {
        when += ' · ' + fmtDist(haversineKm([lastDeviceFix.lat, lastDeviceFix.lng], [p.lat, p.lon]) * 1000) + ' away';
    }
    return '<div class="place-pop"><b>' + escapeHtml(p.sos ? p.who + ' SOS' : p.who) + '</b>'
        + '<span>' + escapeHtml(when) + '</span>'
        + '<code>' + p.lat.toFixed(5) + ', ' + p.lon.toFixed(5) + '</code></div>';
}

function drawPlace(p) {
    if (!map || !ensurePinLayer() || p.marker) return;
    p.marker = L.marker([p.lat, p.lon], { icon: placeIcon(p), zIndexOffset: p.sos ? 1000 : 400 })
        .addTo(pinLayer).bindPopup(() => placePopup(p));
}

// The map exists only once its tab was opened: the places noted before
// then are drawn now.
function drawAllPlaces() {
    msgPlaces.forEach(drawPlace);
}

// From a message's "Show on map": the map, at that place, its popup open.
function showPlace(p) {
    switchTab('tab-map');
    setTimeout(() => {
        if (!map) return;
        followDevice = false;
        updateFollowButton();
        drawPlace(p);
        map.setView([p.lat, p.lon], Math.max(map.getZoom(), 15));
        if (p.marker) p.marker.openPopup();
    }, 350);
}

const PLACE_ICON_SVG = '<svg viewBox="0 0 24 24" aria-hidden="true"><path fill="currentColor" '
    + 'd="M12 2a7 7 0 0 0-7 7c0 5.2 7 13 7 13s7-7.8 7-13a7 7 0 0 0-7-7zm0 9.5A2.5 2.5 0 1 1 12 6.5a2.5 2.5 0 0 1 0 5z"/></svg>';

// Tii apasat pe harta -> trimiti coordonatele alea echipei, pe LoRa. The
// message itself puts the pin on the map (appendMsg -> notePlace).
function sendPinOverLora(latlng) {
    const txt = latlng.lat.toFixed(5) + ',' + latlng.lng.toFixed(5);
    const target = destination();
    showConfirm('Send position', 'Send <b>' + txt + '</b> to '+escapeHtml(target)+' over LoRa?',
        () => {
            if (destination() !== target) return showToast('Destination changed. Try again.', 'warning');
            sendMessageText(txt);
        });
}

/* ---------- auto routes: places anywhere, routes online ---------- */
// A place is looked up first in the list that ships with the app
// (dashboard/places, tools/make-places.py): every town and village in the
// world with 500 people or more, so towns are found with no signal and with
// no wait. Anything else (a street, a peak, a hut) goes to Nominatim, which
// needs internet. The route itself comes from OSRM servers (FOSSGIS for on
// foot and by bike); with no signal the two places are joined by a straight
// line, which still gives the distance and the heading to walk.
//
// The online services can hang on a weak signal, so every request has a
// time limit and the outcome stays written under the button: a toast is gone
// before it is read.
function setRouteNote(text, kind) {
    const el = document.getElementById('route-note');
    el.textContent = text || '';
    el.className = 'sheet-note' + (kind ? ' ' + kind : '');
}

// Why an online service failed, said so that the next step is obvious.
function serviceFailNote(what, err) {
    if (!navigator.onLine || (err && err.name === 'TypeError')) {
        return what + ' needs internet, and there is none right now. You can still draw '
             + 'the route by tapping the map.';
    }
    if (err && err.name === 'AbortError') {
        return what + ' did not answer in time. The connection may be too weak; try again, '
             + 'or draw the route by tapping the map.';
    }
    return what + ' is not available right now (' + (err && err.message || 'no answer')
         + '). Try again in a minute.';
}

// --- the offline list of places ---
// Parallel arrays, not 236 000 objects: keys[i] holds the place's folded
// names as "|bucharest|bucuresti|bukarest|", rows[i] its line in the file.
let placesData = null;
let placesLoading = null;

function loadPlaces() {
    if (placesData) return Promise.resolve(placesData);
    if (!placesLoading) {
        placesLoading = fetch('places/places.txt')
            .then(r => { if (!r.ok) throw new Error('HTTP ' + r.status); return r.text(); })
            .then(text => {
                const rows = text.split('\n');
                if (rows[rows.length - 1] === '') rows.pop();
                const keys = new Array(rows.length);
                for (let i = 0; i < rows.length; i++) {
                    const f = rows[i].split('\t', 2);
                    keys[i] = '|' + foldText(f[0]) + (f[1] ? '|' + foldText(f[1]).split(';').join('|') : '') + '|';
                }
                placesData = { rows, keys };
                return placesData;
            })
            .catch(e => { placesLoading = null; throw e; });
    }
    return placesLoading;
}

function placeAt(i) {
    const f = placesData.rows[i].split('\t');
    return { name: f[0], lat: parseFloat(f[2]), lng: parseFloat(f[3]), cc: f[4], region: f[5] || '' };
}

let regionNames = null;
function countryName(cc) {
    try {
        regionNames = regionNames || new Intl.DisplayNames([navigator.language || 'en', 'en'], { type: 'region' });
        return regionNames.of(cc) || cc;
    } catch (e) { return cc; }
}

// "Sinaia", "Vienna, AT", "Springfield, Illinois" or "Springfield, Illinois,
// United States": the words after a comma must match the country (code or
// name) or the region.
function placeMatches(p, quals) {
    for (const q of quals) {
        if (!q) continue;
        const ok = foldText(p.cc) === q || foldText(countryName(p.cc)) === q
                || foldText(p.region) === q || foldText(p.region).startsWith(q);
        if (!ok) return false;
    }
    return true;
}

// Places matching the query, best first. A place of exactly that name beats
// one whose name only starts that way (when prefix is true), and a place's
// own name beats another name of it (Praha for "pra"). Among those, a big
// place and a near one both rank high, the way a maps app does: "Paris"
// is the French one seen from Europe, "Sina..." is Sinaia seen from
// Romania. Near what: [near], else the middle of the map.
const PLACE_POOL = 400;   // matches weighed, in population order

function searchPlaces(query, limit, prefix, near) {
    const parts = String(query).split(',').map(s => foldText(s.trim()));
    const name = parts[0];
    const quals = parts.slice(1);
    if (!name) return [];
    const keys = placesData.keys;
    const exact = '|' + name + '|';
    const start = '|' + name;
    const pool = [];
    // How well a place matches, as a penalty: its own name typed whole,
    // its own name begun, another of its names typed whole, another begun.
    const OWN = -1, OWN_START = 0, OTHER = 2, OTHER_START = 6;
    for (let i = 0; i < keys.length && pool.length < PLACE_POOL; i++) {
        const k = keys[i];
        const own = k.slice(0, k.indexOf('|', 1) + 1);   // "|paris|"
        let kind;
        if (own === exact) kind = OWN;
        else if (prefix && own.startsWith(start)) kind = OWN_START;
        else if (k.includes(exact)) kind = OTHER;
        else if (prefix && k.includes(start)) kind = OTHER_START;
        else continue;
        const p = placeAt(i);
        if (placeMatches(p, quals)) pool.push({ p, kind, rank: i });
    }
    const here = near || (typeof map !== 'undefined' && map ? map.getCenter() : null);
    // Distance counts in proportion near by and hardly at all far away: a
    // village 20 km off beats a town 200 km off, but Paris still beats a
    // hamlet in Burgundy.
    const score = c => c.kind
        + c.rank / 5000                                  // smaller place
        + (here ? 4 * Math.log1p(distanceKm(here, c.p) / 50) : 0);
    return pool.sort((a, b) => score(a) - score(b)).slice(0, limit).map(c => c.p);
}

function distanceKm(a, b) {
    const toRad = d => d * Math.PI / 180;
    const dLat = toRad(b.lat - a.lat), dLng = toRad(b.lng - a.lng);
    const h = Math.sin(dLat / 2) ** 2 + Math.cos(toRad(a.lat)) * Math.cos(toRad(b.lat)) * Math.sin(dLng / 2) ** 2;
    return 12742 * Math.asin(Math.min(1, Math.sqrt(h)));
}

function placeLabel(p) {
    return p.name + (p.region ? ', ' + p.region : '') + ', ' + countryName(p.cc);
}

// Suggestions under the field while typing, from the offline list.
let suggestTimer = null;
function suggestPlaces(input) {
    clearTimeout(suggestTimer);
    const q = input.value.trim();
    if (q.length < 2) return;
    suggestTimer = setTimeout(async () => {
        try { await loadPlaces(); } catch (e) { return; }
        const list = document.getElementById('place-suggest');
        list.innerHTML = searchPlaces(q, 8, true)
            .map(p => '<option value="' + escapeHtml(placeLabel(p)) + '"></option>').join('');
    }, 150);
}

async function geocodeOnline(query) {
    const r = await fetchWithin('https://nominatim.openstreetmap.org/search?format=json&q='
        + encodeURIComponent(query) + '&limit=1', {}, 12000);
    if (!r.ok) throw new Error('HTTP ' + r.status);
    const d = await r.json();
    if (d && d.length) return { lat: parseFloat(d[0].lat), lng: parseFloat(d[0].lon), name: d[0].display_name };
    return null;
}

// A town by its name from the offline list; anything else online. Among
// namesakes, the one near [near] (the route's start) or the map's middle.
// Throws only when it had to go online and could not.
async function findPlace(query, near) {
    let local = [];
    try { await loadPlaces(); local = searchPlaces(query, 1, false, near); } catch (e) {}
    if (local.length) return local[0];
    if (navigator.onLine) return geocodeOnline(query);
    // No signal: a town whose name starts that way is the best guess left.
    try { local = searchPlaces(query, 1, true, near); } catch (e) {}
    return local[0] || null;
}

// --- the route ---
const ROUTE_PROFILE_KEY = 'glyph_route_profile';
const ROUTERS = {
    foot: 'https://routing.openstreetmap.de/routed-foot/route/v1/foot/',
    bike: 'https://routing.openstreetmap.de/routed-bike/route/v1/bike/',
    car:  'https://router.project-osrm.org/route/v1/driving/'
};
let routeProfile = 'foot';
try { const p = localStorage.getItem(ROUTE_PROFILE_KEY); if (ROUTERS[p]) routeProfile = p; } catch (e) {}

function setRouteProfile(p) {
    if (!ROUTERS[p]) return;
    routeProfile = p;
    try { localStorage.setItem(ROUTE_PROFILE_KEY, p); } catch (e) {}
    for (const k of Object.keys(ROUTERS)) {
        const b = document.getElementById('btn-route-' + k);
        if (b) b.classList.toggle('active', k === p);
    }
}
setRouteProfile(routeProfile);

function bearingText(a, b) {
    const toRad = d => d * Math.PI / 180;
    const y = Math.sin(toRad(b.lng - a.lng)) * Math.cos(toRad(b.lat));
    const x = Math.cos(toRad(a.lat)) * Math.sin(toRad(b.lat))
            - Math.sin(toRad(a.lat)) * Math.cos(toRad(b.lat)) * Math.cos(toRad(b.lng - a.lng));
    const deg = (Math.atan2(y, x) * 180 / Math.PI + 360) % 360;
    const dirs = ['N', 'NE', 'E', 'SE', 'S', 'SW', 'W', 'NW'];
    return Math.round(deg) + '° ' + dirs[Math.round(deg / 45) % 8];
}

function showRoute(path) {
    clearMap(true);
    path.forEach((latlng, i) => {
        routePoints.push(latlng);
        // Only the ends get a marker: a route of thousands of points with a
        // marker on each makes the map unusable on a phone.
        if (i === 0 || i === path.length - 1) {
            markers.push(L.marker(latlng, { icon: dotIcon, interactive: false }).addTo(map));
        }
    });
    updateMapVisuals();
    map.fitBounds(mainPolyline.getBounds(), fitPadding());
}

// A river ferry is part of a walk; a sea is not. The bike router put bikes
// on the Santander - Portsmouth ferry (a day at sea beats days of pedalling)
// and the route crossed the Bay of Biscay.
const FERRY_MAX_KM = 2;

// The first route OSRM finds, asked with its steps: they carry the line
// (so the overview is off, or it would come twice) and mark ferries with the
// class "ferry". Null when there is no route. When it cannot link the places
// OSRM answers 400 with a code (NoRoute, NoSegment); across a sea it may
// instead move an end to the nearest place it can reach (New York ended up
// in Portugal): a point moved by kilometres means there is no route.
async function fetchRoute(profile, points) {
    const url = ROUTERS[profile] + points.map(p => p.lng.toFixed(6) + ',' + p.lat.toFixed(6)).join(';')
        + '?overview=false&steps=true&geometries=geojson';
    const r = await fetchWithin(url, {}, 25000);
    if (!r.ok && r.status !== 400) throw new Error('HTTP ' + r.status);
    const data = await r.json();
    const moved = (data.waypoints || []).some(w => w.distance > 5000);
    return data.routes && data.routes.length && !moved ? data.routes[0] : null;
}

function routePath(route) {
    const out = [];
    for (const leg of route.legs)
        for (const step of leg.steps)
            for (const c of step.geometry.coordinates) {
                const last = out[out.length - 1];
                if (!last || last.lat !== c[1] || last.lng !== c[0]) out.push(L.latLng(c[1], c[0]));
            }
    return out;
}

function ferryKm(route) {
    let m = 0;
    for (const leg of route.legs)
        for (const step of leg.steps)
            if ((step.intersections || []).some(i => (i.classes || []).includes('ferry'))) m += step.distance;
    return m / 1000;
}

// The points [fracs] of the way along a path (1/3: a third of its length).
function pointsAlong(path, fracs) {
    const run = [0];
    for (let i = 1; i < path.length; i++) run.push(run[i - 1] + path[i - 1].distanceTo(path[i]));
    const total = run[run.length - 1];
    return fracs.map(f => path[Math.max(0, run.findIndex(d => d >= f * total))]);
}

// The same trip without the ferry. The other router (walking for a bike,
// cycling for a walk) usually keeps to land, and a route steered through a
// third and two thirds of its way does too. Null when there is no such way
// (an island) or the steered route still sails.
async function routeOverLand(from, to) {
    const guide = await fetchRoute(routeProfile === 'bike' ? 'foot' : 'bike', [from, to]);
    if (!guide || ferryKm(guide) > FERRY_MAX_KM) return null;
    const vias = pointsAlong(routePath(guide), [1 / 3, 2 / 3]);
    const route = await fetchRoute(routeProfile, [from, ...vias, to]);
    return route && ferryKm(route) <= FERRY_MAX_KM ? route : null;
}

// The map's credits (map data, tiles, routers) fold into a small "i" in the
// corner, the way phone map apps show them; a tap opens the full line and
// moving the map folds it again.
function compactCredits() {
    const ctl = map.attributionControl;
    if (!ctl) return;
    ctl.setPrefix(false);
    ctl.setPosition('bottomleft');
    const box = ctl.getContainer();
    box.classList.add('compact');
    box.setAttribute('role', 'button');
    box.setAttribute('aria-label', 'Map credits');
    L.DomEvent.disableClickPropagation(box);
    box.addEventListener('click', e => {
        if (e.target.closest('a') && box.classList.contains('open')) return;
        e.preventDefault();
        box.classList.toggle('open');
    });
    map.on('movestart', () => box.classList.remove('open'));
}

let routing = false;
let routersCredited = false;

function creditRouters() {
    if (routersCredited || !map.attributionControl) return;
    routersCredited = true;
    map.attributionControl.addAttribution('Routes <a href="https://routing.openstreetmap.de/">FOSSGIS</a>'
        + ' · <a href="https://project-osrm.org/">OSRM</a>');
}

// A route found between two places is named after them, "Brasov - Sinaia":
// that is the name GLYPH shows and keeps. A name the user typed stays.
const DEFAULT_ROUTE_NAMES = ['', 'My_Route', 'My Route', 'GLYPH Route'];
let autoRouteName = '';

function nameRouteAfter(a, b) {
    const field = document.getElementById('filename');
    if (!field) return;
    const now = field.value.trim();
    if (!DEFAULT_ROUTE_NAMES.includes(now) && now !== autoRouteName) return;
    const plain = t => t.split(',')[0].normalize('NFD').replace(/[\u0300-\u036f]/g, '')
        .replace(/['\u2019`]/g, ' ').replace(/\s+/g, ' ').trim();
    autoRouteName = (plain(a) + ' - ' + plain(b)).slice(0, 36);
    field.value = autoRouteName;
}

async function calculateRoute() {
    if (routing) return;
    const a = document.getElementById('start-location').value.trim();
    const b = document.getElementById('end-location').value.trim();
    if (!a || !b) { setRouteNote('Enter both places.', 'warn'); return; }

    const btn = document.getElementById('btn-calc-route');
    routing = true;
    btn.disabled = true;
    try {
        // One after the other: Nominatim asks for at most one request a second.
        setRouteNote('Looking up places…');
        let sc, ec;
        try {
            sc = await findPlace(a);
            ec = sc && await findPlace(b, sc);   // the destination near the start
        } catch (e) {
            setRouteNote(serviceFailNote('Looking up that place', e), 'error');
            return;
        }
        if (!sc || !ec) {
            setRouteNote('Could not find "' + (sc ? b : a) + '". Try a town, a peak or a hut name, '
                + 'or add the country after a comma (e.g. "Vienna, Austria").', 'error');
            return;
        }
        const from = L.latLng(sc.lat, sc.lng), to = L.latLng(ec.lat, ec.lng);
        const summary = () => {
            showRouteSummary(a.split(',')[0] + ' → ' + b.split(',')[0] + ' · '
                + { foot: 'On foot', bike: 'Bike', car: 'Car' }[routeProfile]);
            nameRouteAfter(a, b);
        };
        const straight = why => {
            summary();
            showRoute([from, to]);
            setRouteNote(why + ' This is the straight line: ' + (from.distanceTo(to) / 1000).toFixed(1)
                + ' km, heading ' + bearingText(from, to) + '. Tap the map to draw the way, '
                + 'or calculate again with a connection.', 'warn');
        };
        if (!navigator.onLine) { straight('No internet for directions.'); return; }

        setRouteNote('Finding the route…');
        let route;
        try {
            route = await fetchRoute(routeProfile, [from, to]);
            if (route && routeProfile !== 'car' && ferryKm(route) > FERRY_MAX_KM) {
                setRouteNote('The quickest way takes a ferry. Looking for a way over land…');
                route = await routeOverLand(from, to).catch(() => null) || route;
            }
        } catch (e) {
            straight(serviceFailNote('The routing service', e).split('. ')[0] + '.');
            return;
        }
        if (!route) {
            straight('No ' + (routeProfile === 'car' ? 'road' : 'path') + ' links those two places.');
            return;
        }
        summary();
        showRoute(routePath(route));
        // The distance is in the panel's Route box; the note stays empty
        // unless there is a ferry to warn about. The routers are credited in
        // the map's corner, next to the map data.
        const ferry = ferryKm(route);
        setRouteNote(ferry > FERRY_MAX_KM ? ferry.toFixed(0) + ' km of this route is by ferry'
            + (routeProfile === 'car' ? '.' : ': there is no way over land.') : '', 'warn');
        creditRouters();
        showToast('Route ready', 'success');
    } finally {
        routing = false;
        btn.disabled = false;
    }
}

/* ---------- KML ---------- */
function getKMLString(points) {
    const pts = points || routePoints;
    if (pts.length < 2) return null;
    // Six decimals is about 10 cm. The digits past that are routing-engine
    // noise that tripled the size of the file sent to the device.
    const coords = pts.map(p => p.lng.toFixed(6) + ',' + p.lat.toFixed(6) + ',0').join(' ');
    const name = (document.getElementById('filename').value.trim() || 'GLYPH Route')
        .replace(/[<>&]/g, '');
    return '<?xml version="1.0" encoding="UTF-8"?>\n'
        + '<kml xmlns="http://www.opengis.net/kml/2.2">\n'
        + '  <Document>\n'
        + '    <name>' + name + '</name>\n'
        + '    <Style id="routeStyle"><LineStyle><color>ffff8d2e</color><width>5</width></LineStyle></Style>\n'
        + '    <Placemark>\n'
        + '      <name>' + name + '</name>\n'
        + '      <styleUrl>#routeStyle</styleUrl>\n'
        + '      <LineString><tessellate>1</tessellate><coordinates>\n'
        + '        ' + coords + '\n'
        + '      </coordinates></LineString>\n'
        + '    </Placemark>\n'
        + '  </Document>\n'
        + '</kml>\n';
}

function downloadKML() {
    const kml = getKMLString();
    if (!kml) { showToast('Draw at least two points first', 'warning'); return; }

    let name = document.getElementById('filename').value.trim() || 'My_Route';
    if (!name.toLowerCase().endsWith('.kml')) name += '.kml';

    const url = URL.createObjectURL(new Blob([kml], { type: 'application/vnd.google-earth.kml+xml' }));
    const a = document.createElement('a');
    a.href = url; a.download = name;
    document.body.appendChild(a); a.click(); document.body.removeChild(a);
    URL.revokeObjectURL(url);
    showToast('Saved ' + name, 'success');
}

function handleKMLUpload(event) {
    const file = event.target.files[0];
    if (!file) return;
    const reader = new FileReader();
    reader.onload = e => { parseAndDrawKML(e.target.result); event.target.value = ''; };
    reader.readAsText(file);
}

function parseAndDrawKML(xmlString) {
    if (!map) { showToast('Open the map first', 'warning'); return; }
    try {
        const doc = new DOMParser().parseFromString(xmlString, 'text/xml');
        const nodes = doc.getElementsByTagName('coordinates');
        if (!nodes.length) { showToast('No coordinates in that file', 'error'); return; }

        clearMap(true);
        if (nodes.length>1) {
            drawImportedTrack(trackLines(kmlLatLons(xmlString), false));
            showToast('Separate tracks · view only');
            return;
        }
        const points = nodes[0].textContent.trim().split(/\s+/);
        points.forEach((p, i) => {
            const parts = p.split(',');
            if (parts.length < 2) return;
            const lng = parseFloat(parts[0]), lat = parseFloat(parts[1]);
            if (isNaN(lat) || isNaN(lng)) return;
            const latlng = L.latLng(lat, lng);
            routePoints.push(latlng);
            // Pe trasee lungi marcam doar capetele, ca mai sus.
            if (i === 0 || i === points.length - 1 || points.length < 50) {
                markers.push(L.marker(latlng, { icon: dotIcon, interactive: false }).addTo(map));
            }
        });

        if (!routePoints.length) { showToast('That file has no usable points', 'error'); return; }
        updateMapVisuals();
        map.fitBounds(mainPolyline.getBounds(), fitPadding());
        showToast('Loaded ' + routePoints.length + ' points', 'success');
    } catch (e) {
        showToast('Could not read that KML file', 'error');
    }
}

// =====================================================================
// STARE PERSISTENTA
//
// Traseul inregistrat trebuie sa supravietuiasca inchiderii aplicatiei -
// altfel o drumetie de patru ore se pierde pentru ca a sunat telefonul.
// IndexedDB, nu localStorage: un traseu de cateva mii de puncte depaseste
// limita de ~5 MB a localStorage si, mai important, localStorage scrie
// sincron si ar bloca interfata la fiecare punct nou.
// =====================================================================

const DB_NAME = 'glyph';
const DB_VERSION = 2;
let dbPromise = null;

function openDB() {
    if (dbPromise) return dbPromise;
    dbPromise = new Promise((resolve, reject) => {
        if (!('indexedDB' in window)) { reject(new Error('no indexeddb')); return; }
        const req = indexedDB.open(DB_NAME, DB_VERSION);
        req.onupgradeneeded = () => {
            const db = req.result;
            if (!db.objectStoreNames.contains('sessions')) {
                db.createObjectStore('sessions', { keyPath: 'id' });
            }
            // Conversatia se pierdea la inchiderea aplicatiei. Acum se pastreaza,
            // cu tot cu starea de livrare a fiecarui mesaj trimis.
            if (!db.objectStoreNames.contains('messages')) {
                db.createObjectStore('messages', { keyPath: 'id' });
            }
        };
        req.onsuccess = () => resolve(req.result);
        req.onerror = () => reject(req.error);
    });
    return dbPromise;
}

async function dbPut(store, value) {
    const db = await openDB();
    return new Promise((resolve, reject) => {
        const tx = db.transaction(store, 'readwrite');
        tx.objectStore(store).put(value);
        tx.oncomplete = resolve;
        tx.onerror = () => reject(tx.error);
    });
}

async function dbGetAll(store) {
    const db = await openDB();
    return new Promise((resolve, reject) => {
        const tx = db.transaction(store, 'readonly');
        const req = tx.objectStore(store).getAll();
        req.onsuccess = () => resolve(req.result || []);
        req.onerror = () => reject(req.error);
    });
}

async function dbDelete(store, key) {
    const db = await openDB();
    return new Promise((resolve, reject) => {
        const tx = db.transaction(store, 'readwrite');
        tx.objectStore(store).delete(key);
        tx.oncomplete = resolve;
        tx.onerror = () => reject(tx.error);
    });
}

// =====================================================================
// INREGISTRAREA TRASEULUI
//
// Sursa e telemetria: aparatul trimite pozitia la fiecare 5 secunde, deci
// traseul se deseneaza in timp real fara sa cerem nimic in plus. Punctele
// se scriu in baza de date la fiecare cateva, nu la fiecare unul, ca sa nu
// atingem discul de sute de ori intr-o ora.
// =====================================================================

let activeSession = null;
let pendingWrites = 0;

function haversineKm(a, b) {
    const R = 6371;
    const dLat = (b[0] - a[0]) * Math.PI / 180;
    const dLon = (b[1] - a[1]) * Math.PI / 180;
    const la1 = a[0] * Math.PI / 180, la2 = b[0] * Math.PI / 180;
    const h = Math.sin(dLat / 2) ** 2 + Math.cos(la1) * Math.cos(la2) * Math.sin(dLon / 2) ** 2;
    return 2 * R * Math.asin(Math.min(1, Math.sqrt(h)));
}

function sessionDistanceKm(points) {
    let total = 0;
    for (let i = 1; i < points.length; i++) {
        const a=points[i-1], b=points[i];
        if (b[3] || (a[2] && b[2] && trailBreak(a,b))) continue;
        total += haversineKm(a,b);
    }
    return total;
}

function startSession() {
    if (activeSession) return;
    activeSession = {
        id: 'S' + Date.now(),
        startedAt: Date.now(),
        endedAt: null,
        points: []
    };
    clearLiveTrack();
    if (typeof renderDistance === 'function') renderDistance();
    showToast('Recording started', 'success');
    renderRecBanner();
}

async function stopSession() {
    if (!activeSession) return;
    activeSession.endedAt = Date.now();
    const n = activeSession.points.length;
    if (n >= 2) {
        try { await dbPut('sessions', activeSession); }
        catch (e) {
            unsavedTrail = activeSession;
            activeSession = null;
            renderRecBanner();
            showAlert('Track not saved','Phone storage failed. Use Retrace recording now or check the SD card.');
            updateReturnButtons();
            return;
        }
        showToast('Track saved — ' + n + ' points, '
                  + sessionDistanceKm(activeSession.points).toFixed(2) + ' km', 'success');
    } else {
        // Sub doua puncte nu e un traseu, e o pozitie. Nu umplem lista cu ele.
        showToast('Recording stopped (no track)', 'warning');
    }
    activeSession = null;
    updateReturnButtons();
    pendingWrites = 0;
    renderRecBanner();
    if (typeof renderDistance === 'function') renderDistance();
    if (document.getElementById('tab-files').classList.contains('active')) renderSessions();
}

// Chemata pentru fiecare pozitie noua venita de la aparat.
function feedSession(lat, lon) {
    if (!activeSession || lastReading?.accuracy>35) return;
    const pts = activeSession.points;
    const last = pts[pts.length - 1];
    // Aparatul repeta aceeasi pozitie cat timp sta pe loc: fara pragul asta
    // am strange mii de puncte identice si distanta ar creste din zgomotul GPS.
    if (last && haversineKm(last, [lat, lon]) * 1000 < 4) return;
    const point = [lat,lon,Date.now()];
    if (last && trailBreak(last, point)) point[3]=true;
    pts.push(point);
    updateReturnButtons();
    addLiveTrackPoint(lat, lon, point[3]);
    renderRecBanner();

    if (++pendingWrites >= 5) {
        pendingWrites = 0;
        dbPut('sessions', activeSession).catch(() => {});
    }
}

// Starea de inregistrare sta in antet, langa insigna de mod. Inainte era o
// banda peste ecran, care acoperea ultimul rand din liste indiferent cat
// spatiu i se rezerva dedesubt. In antet nu acopera nimic, se vede din
// orice tab, si dusa la harta cand o apesi.
function renderRecBanner() {
    const chip = document.getElementById('rec-chip');
    if (!chip) return;
    if (!activeSession) {
        if (!guideDemoChip) chip.classList.add('hidden');
        document.body.classList.remove('is-recording');
        return;
    }
    chip.classList.remove('hidden');
    // Antetul e ingust. Cat inregistrezi, numarul de puncte conteaza mai
    // mult decat cuvantul "CONNECTED" - punctul verde spune oricum asta.
    document.body.classList.add('is-recording');
    const mins = Math.floor((Date.now() - activeSession.startedAt) / 60000);
    // In antet nu incap trei valori, iar distanta se vede oricum pe harta la
    // un tap distanta. Peste o mie de puncte nici doua nu mai incap, asa ca
    // ramane numarul de puncte: el arata ca inregistrarea chiar avanseaza.
    const n = activeSession.points.length;
    document.getElementById('rec-chip-text').innerText =
        n >= 1000 ? n + 'p' : (n + 'p · ' + mins + 'm');
}

// La pornire, o sesiune ramasa deschisa (aplicatia a fost inchisa in timpul
// inregistrarii) se inchide singura, ca sa nu ramana agatata pentru totdeauna.
async function recoverSessions() {
    try {
        const all = await dbGetAll('sessions');
        for (const s of all) {
            if (!s.endedAt) {
                s.endedAt = s.points.length ? s.points[s.points.length - 1][2] : s.startedAt;
                await dbPut('sessions', s);
            }
        }
    } catch (e) {}
}

function fmtDuration(ms) {
    const m = Math.round(ms / 60000);
    return m < 60 ? m + ' min' : Math.floor(m / 60) + 'h ' + (m % 60) + 'm';
}

async function renderSessions() {
    const box = document.getElementById('sessions-list');
    if (!box) return;
    let all = [];
    try { all = await dbGetAll('sessions'); } catch (e) {}
    all.sort((a, b) => b.startedAt - a.startedAt);

    if (!all.length) {
        box.innerHTML = '<div class="empty">No recorded tracks yet.<br>'
            + 'Press REC on the device and the track appears here.</div>';
        return;
    }
    box.innerHTML = all.map(s => {
        const d = new Date(s.startedAt);
        const hhmm = String(d.getHours()).padStart(2, '0') + ':'
                   + String(d.getMinutes()).padStart(2, '0');
        const dist = sessionDistanceKm(s.points).toFixed(2);
        return `<div class="file-row">
            <div class="file-main">
              <div class="file-name">${escapeHtml(d.toLocaleDateString())} ${hhmm}</div>
              <div class="file-sub">${s.points.length} pts · ${dist} km · ${fmtDuration((s.endedAt||s.startedAt) - s.startedAt)}</div>
            </div>
            <button class="mini trail-mini" onclick="startReturn('${s.id}')">Backtrack</button>
            <button class="mini" onclick="openSession('${s.id}')">MAP</button>
            <button class="mini" onclick="exportSession('${s.id}')">KML</button>
            <button class="mini danger" onclick="deleteSession('${s.id}')">DEL</button>
          </div>`;
    }).join('');
}

async function findSession(id) {
    const all = await dbGetAll('sessions');
    return all.find(s => s.id === id);
}

async function openSession(id) {
    const s = await findSession(id);
    if (!s || s.points.length < 1) { showToast('Empty track', 'warning'); return; }
    switchTab('tab-map');
    setTimeout(() => {
        drawImportedTrack(trackLines(s.points));
        showToast('Track loaded on the map', 'success');
    }, 350);
}

function sessionToKML(s) {
    const coords = trackLines(s.points).map(line=>line.map(p=>p[1]+','+p[0]+',0').join(' '))
        .join('</coordinates></LineString></Placemark><Placemark><LineString><coordinates>');
    const name = 'GLYPH ' + new Date(s.startedAt).toISOString().slice(0, 16).replace('T', ' ');
    return '<?xml version="1.0" encoding="UTF-8"?>\n'
        + '<kml xmlns="http://www.opengis.net/kml/2.2">\n  <Document>\n'
        + '    <name>' + name + '</name>\n'
        + '    <Placemark>\n      <name>' + name + '</name>\n'
        + '      <LineString>\n        <tessellate>1</tessellate>\n'
        + '        <coordinates>' + coords + '</coordinates>\n'
        + '      </LineString>\n    </Placemark>\n  </Document>\n</kml>';
}

function saveBlob(filename, text, mime) {
    // In the Android app a page cannot download; the app hands the file to
    // the share sheet instead (Files, Drive, any app).
    if (window.GlyphNative && window.GlyphNative.saveFile) {
        window.GlyphNative.saveFile(filename, text, mime || 'text/plain')
            .catch(e => showToast('Could not save: ' + e.message, 'error'));
        return;
    }
    const blob = new Blob([text], { type: mime || 'text/plain' });
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url; a.download = filename;
    document.body.appendChild(a); a.click(); a.remove();
    setTimeout(() => URL.revokeObjectURL(url), 1000);
}

async function exportSession(id) {
    const s = await findSession(id);
    if (!s) return;
    saveBlob('glyph_' + new Date(s.startedAt).toISOString().slice(0, 10) + '.kml',
             sessionToKML(s), 'application/vnd.google-earth.kml+xml');
    showToast('KML saved', 'success');
}

async function deleteSession(id) {
    showConfirm('Delete track', 'This removes the recorded track from the phone. It cannot be undone.',
        async () => { await dbDelete('sessions', id); renderSessions(); showToast('Track deleted'); });
}

// Jurnalul iesirii: tot ce s-a intamplat, intr-un CSV pe care il poti
// deschide in orice program de calcul tabelar.
const tripLog = [];
function logEvent(kind, detail) {
    tripLog.push({ t: Date.now(), kind, detail });
    if (tripLog.length > 5000) tripLog.shift();
}
function exportLog() {
    if (!tripLog.length) { showToast('Nothing logged yet', 'warning'); return; }
    const rows = ['time,kind,detail'].concat(tripLog.map(e =>
        new Date(e.t).toISOString() + ',' + e.kind + ',"' + String(e.detail).replace(/"/g, '""') + '"'));
    saveBlob('glyph_log_' + new Date().toISOString().slice(0, 10) + '.csv',
             rows.join('\n'), 'text/csv');
    showToast('Log saved', 'success');
}

// =====================================================================
// FISIERELE DE PE CARDUL SD
// =====================================================================

let sdFiles = [];
let sdListing = false;
let dl = null;   // descarcarea in curs

function requestSDList() {
    if (!isConnected) { showToast('Connect to GLYPH first', 'warning'); return; }
    sdFiles = [];
    sdListing = true;
    document.getElementById('sd-list').innerHTML = '<div class="empty">Reading card…</div>';
    sendCmd('CMD_LS');
    // Fara raspuns in 8 secunde, firmware-ul de pe aparat e cel vechi.
    setTimeout(() => {
        if (sdListing) {
            sdListing = false;
            document.getElementById('sd-list').innerHTML =
                '<div class="empty">No reply from GLYPH. Check the card and retry.</div>';
        }
    }, 8000);
}

function renderSDList() {
    const box = document.getElementById('sd-list');
    if (!sdFiles.length) {
        box.innerHTML = '<div class="empty">Card is empty.</div>';
        return;
    }
    // Cel mai recent primul. Aparatul le da in ordinea de pe card, care e
    // ordinea in care au fost scrise pe FAT - adica aproape aleatoare dupa
    // cateva stergeri. Data e in chiar numele fisierului, asa ca o scoatem
    // de acolo; ce nu are data recunoscuta cade la coada, in ordine
    // alfabetica, in loc sa se amestece printre cele datate.
    sdFiles.sort((a, b) => {
        const ka = sdSortKey(a.name), kb = sdSortKey(b.name);
        if (ka !== kb) return kb - ka;
        return a.name.localeCompare(b.name);
    });

    renderSdChips();
    const shownFiles = sdFiles.map((f, i) => ({ f, i })).filter(x => sdFilter === 'all' || sdKind(x.f.name) === sdFilter);
    if (!shownFiles.length) {
        box.innerHTML = '<div class="empty">Nothing of this kind on the card.</div>';
        if (typeof renderBooks === 'function') renderBooks();
        return;
    }

    // File names come from the card, so they never go inside onclick code:
    // a name with a quote in it would have run as script. They ride in a
    // data attribute and one listener reads them.
    box.innerHTML = shownFiles.map(({ f, i }) => {
        const size = f.size >= 1048576 ? (f.size / 1048576).toFixed(1) + ' MB' : (f.size / 1024).toFixed(1) + ' KB';
        const isKml = /\.kml$/i.test(f.name);
        const isBook = /^books\//.test(f.name);
        const when = sdWhen(f.name, true);
        const k = sdKind(f.name);
        const sub = (k === 'route' || k === 'book' ? SD_KINDS[k].one + ' · ' : '') + (when ? when + ' · ' : '') + size;
        return `<div class="file-row" data-i="${i}" title="${escapeHtml(f.name)}">
            <div class="file-main">
              <div class="file-name">${escapeHtml(sdTitle(f.name))}</div>
              <div class="file-sub">${escapeHtml(sub)}</div>
            </div>
            ${isKml ? `<button class="mini trail-mini" data-act="back">Backtrack</button><button class="mini" data-act="map">Map</button>` : ''}
            ${f.name==='climate.csv' ? '<button class="mini trail-mini" data-act="climate">Trends</button>' : ''}
            ${isBook ? '' : `<button class="mini" data-act="save">Save</button>`}
            <button class="mini danger" data-act="rm" aria-label="Delete">Delete</button>
          </div>`;
    }).join('');
    if (typeof renderBooks === 'function') renderBooks();
}

document.getElementById('sd-list').addEventListener('click', (e) => {
    const btn = e.target.closest('button[data-act]');
    const row = e.target.closest('.file-row');
    if (!btn || !row) return;
    const f = sdFiles[parseInt(row.dataset.i, 10)];
    if (!f) return;
    if (['back','climate'].includes(btn.dataset.act)) pullFile(f.name,btn.dataset.act);
    if (btn.dataset.act === 'map')  pullFile(f.name, 'map');
    if (btn.dataset.act === 'save') pullFile(f.name, 'save');
    if (btn.dataset.act === 'rm')   confirmRemove(f.name);
});

function confirmRemove(name) {
    if (!isConnected) { showToast('Connect to GLYPH first', 'warning'); return; }
    if (!deviceCaps.has('rm')) {
        showAlert('Update GLYPH first', 'Deleting from the phone needs firmware 03.10.26.2 or newer. Update it under Control → Firmware.');
        return;
    }
    const shown = name.replace(/^books\//, '');
    showConfirm('Delete from the card?', '<b>' + escapeHtml(shown) + '</b> will be removed from GLYPH. This cannot be undone.',
        () => sendCmd('CMD_RM:' + name));
}

function rmErrorText(code) {
    return { 'NO CARD': 'no card in GLYPH', 'BAD NAME': 'unusual file name', 'NOT FOUND': 'it is already gone',
             'RECORDING': 'GLYPH is recording into it', 'FAILED': 'the card refused' }[code] || code;
}

function noteRemoved(name) {
    sdFiles = sdFiles.filter(f => f.name !== name);
    renderSDList();
    showToast('Deleted ' + name.replace(/^books\//, ''), 'success');
}

// What kind of file a card file is, by its name: tracks GLYPH recorded
// (route_<date>), routes sent from the phone (any other .kml), books, and
// logs (messages, range checks, system).
const SD_KINDS = {
    track: { one: 'Track',  many: 'Tracks' },
    route: { one: 'Route',  many: 'Routes' },
    book:  { one: 'Book',   many: 'Books' },
    log:   { one: 'Log',    many: 'Logs' },
};
let sdFilter = 'all';

function sdKind(name) {
    if (/^books\//.test(name)) return 'book';
    if (/\.kml$/i.test(name)) return /^route_/i.test(name) ? 'track' : 'route';
    if (/\.(csv|txt)$/i.test(name)) return 'log';
    return 'other';
}

// A name to read instead of the file's: "Track 09:12–12:40", "Team
// messages", "Tre Cime". The file name itself stays in the row's tooltip.
function sdTitle(name) {
    const base = name.replace(/^books\//, '').replace(/\.[a-z0-9]+$/i, '');
    const k = sdKind(name);
    if (k === 'track') {
        const m = name.match(/_(\d{2})-(\d{2})(?:_to_(\d{2})-(\d{2}))?\.kml$/i);
        return m ? 'Track ' + m[1] + ':' + m[2] + (m[3] ? '–' + m[3] + ':' + m[4] : '') : 'Track';
    }
    if (k === 'log') {
        if (/^sys_/i.test(name)) return 'System log';
        if (/^range_/i.test(name)) return 'Range check';
        if (/^pub_/i.test(name)) return 'Public messages';
        if (/^sec_/i.test(name)) return 'Team messages';
    }
    return base.replace(/_/g, ' ');
}

// "6 Oct 2026, 14:05" from the date GLYPH put in the name (its GPS clock).
// dateOnly: the day alone (a track's title already has the times).
function sdWhen(name, dateOnly) {
    const k = sdSortKey(name);
    if (!k) return '';
    const y = Math.floor(k / 1e8), mo = Math.floor(k / 1e6) % 100, d = Math.floor(k / 1e4) % 100;
    const h = Math.floor(k / 100) % 100, mi = k % 100;
    if (!y || mo < 1 || mo > 12) return '';
    const months = ['Jan', 'Feb', 'Mar', 'Apr', 'May', 'Jun', 'Jul', 'Aug', 'Sep', 'Oct', 'Nov', 'Dec'];
    const date = d + ' ' + months[mo - 1] + ' ' + y;
    if (dateOnly || !(h || mi)) return date;
    return date + ', ' + String(h).padStart(2, '0') + ':' + String(mi).padStart(2, '0');
}

function renderSdChips() {
    const box = document.getElementById('sd-chips');
    if (!box) return;
    const count = { all: sdFiles.length };
    sdFiles.forEach(f => { const k = sdKind(f.name); count[k] = (count[k] || 0) + 1; });
    if (sdFilter !== 'all' && !count[sdFilter]) sdFilter = 'all';
    const chips = [['all', 'All']].concat(Object.keys(SD_KINDS).filter(k => count[k]).map(k => [k, SD_KINDS[k].many]));
    box.innerHTML = sdFiles.length > 1 && chips.length > 2
        ? chips.map(([k, label]) => '<button class="sd-chip' + (k === sdFilter ? ' active' : '')
            + '" data-kind="' + k + '">' + label + ' <span>' + count[k] + '</span></button>').join('')
        : '';
}

document.getElementById('sd-chips').addEventListener('click', (e) => {
    const b = e.target.closest('button[data-kind]');
    if (!b) return;
    sdFilter = b.dataset.kind;
    renderSDList();
});

// Files: the card, the books or this phone, one at a time; the last one
// chosen comes back.
const FILES_VIEW_KEY = 'glyph_files_view';
function setFilesView(v) {
    if (!['card', 'books', 'phone','maps'].includes(v)) v = 'phone';
    document.querySelectorAll('#files-seg button').forEach(b => { b.classList.toggle('active', b.dataset.view === v); b.setAttribute('aria-pressed',String(b.dataset.view===v)); });
    document.querySelectorAll('.files-view').forEach(s => s.classList.toggle('hidden', s.dataset.view !== v));
    try { localStorage.setItem(FILES_VIEW_KEY, v); } catch (e) {}
}
try { setFilesView(localStorage.getItem(FILES_VIEW_KEY) || 'phone'); } catch (e) { setFilesView('card'); }

// Numele scrise de aparat: route_DD-MM-YYYY_HH-MM.kml, sys_DD_MM_YYYY.csv,
// pub_DDMMYYYY.txt. Intoarcem un numar care creste cu timpul, sau 0.
function sdSortKey(name) {
    let m = name.match(/(\d{2})-(\d{2})-(\d{4})_(\d{2})-(\d{2})/);
    if (m) return (+m[3]) * 1e8 + (+m[2]) * 1e6 + (+m[1]) * 1e4 + (+m[4]) * 100 + (+m[5]);
    m = name.match(/(\d{2})_(\d{2})_(\d{4})/);
    if (m) return (+m[3]) * 1e8 + (+m[2]) * 1e6 + (+m[1]) * 1e4;
    m = name.match(/(\d{2})(\d{2})(\d{4})/);
    if (m) return (+m[3]) * 1e8 + (+m[2]) * 1e6 + (+m[1]) * 1e4;
    return 0;
}

function pullFile(name, action) {
    if (dl) { showToast('A download is already running', 'warning'); return; }
    dl = { name, action, chunks: [], total: 0, got: 0 };
    document.getElementById('dl-bar').classList.remove('hidden');
    document.getElementById('dl-name').innerText = name;
    document.getElementById('dl-fill').style.width = '0%';
    sendCmd('CMD_GET:' + name);
}

function cancelDownload() {
    if (!dl) return;
    sendCmd('CMD_GET_ABORT');
    dl = null;
    document.getElementById('dl-bar').classList.add('hidden');
    showToast('Download cancelled');
}

function finishDownload() {
    if (!dl) return;
    const text = dl.chunks.join('');
    const { name, action } = dl;
    dl = null;
    document.getElementById('dl-bar').classList.add('hidden');

    if (action === 'back') { startReturn(null,kmlLatLons(text)); return; }
    if (action === 'climate') { showClimateLog(text); return; }
    if (action === 'gapfill') {
        if (!activeSession) return;
        adoptDeviceTrack(text);
        logEvent('file', 'gap filled from ' + name);
        return;
    }
    if (action === 'glyphroute') {
        const pts = kmlLatLons(text);
        if (pts.length >= 2) { rememberSentRoute(name, pts); showGlyphRoute(name, pts); }
        return;
    }

    if (action === 'map') {
        switchTab('tab-map');
        setTimeout(() => parseAndDrawKML(text), 350);
    } else {
        saveBlob(name, text, /\.kml$/i.test(name)
            ? 'application/vnd.google-earth.kml+xml' : 'text/plain');
        showToast('Saved to phone', 'success');
        notify('done', 'Download finished', name + ' is on your phone', { tag: 'glyph-dl' });
    }
    logEvent('file', 'downloaded ' + name);
}

// =====================================================================
// ALERTE
//
// Se declanseaza o singura data pe schimbare de stare. Fara asta, "baterie
// scazuta" ar suna la fiecare 5 secunde cat timp bateria e scazuta.
// =====================================================================

const alerted = { batt: false, fix: false, link: false };

function alertOnce(key, on, text, level) {
    if (on && !alerted[key]) {
        alerted[key] = true;
        showToast(text, level || 'warning');
        logEvent('alert', text);
        if (navigator.vibrate) navigator.vibrate([120, 60, 120]);
        // `new Notification()` throws on Android Chrome; notify() goes
        // through the service worker, which is what works there.
        notify('alert', 'GLYPH', text, { tag: 'glyph-' + key, tab: key === 'batt' ? 'tab-status' : null });
    } else if (!on) {
        alerted[key] = false;
    }
}



// =====================================================================
// CONVERSATIA: pastrata pe telefon, cu stare de livrare
//
// "Trimis" inseamna doua lucruri diferite si pana acum aplicatia le
// confunda: mesajul a ajuns la aparat prin Bluetooth, si mesajul chiar a
// plecat pe radio. Aparatul raspunde cu "[TX]: ..." doar dupa o transmisie
// reusita, si cu "[SYS] Transmit failed" cand esueaza - deci putem arata
// diferenta in loc s-o ascundem.
// =====================================================================

const MAX_STORED_MESSAGES = 400;
// A notification can beat the Bluetooth write response, especially over USB bridges.
const writingTx = new Map();
const pendingTx = new Map();       // id -> { text, timer }
const TX_ACK_TIMEOUT_MS = 12000;

function newMsgId() {
    return 'M' + Date.now() + Math.random().toString(36).slice(2, 6);
}

async function saveMessage(rec) {
    try {
        await dbPut('messages', rec);
        const all = await dbGetAll('messages');
        if (all.length > MAX_STORED_MESSAGES) {
            all.sort((a, b) => a.ts - b.ts);
            for (let i = 0; i < all.length - MAX_STORED_MESSAGES; i++) {
                await dbDelete('messages', all[i].id);
            }
        }
    } catch (e) {}
}

function txLabel(status) {
    return ({sent: 'sent on air', failed: 'NOT SENT', unknown: 'no confirmation',
        heard: 'radio ACK', relayed: 'relayed', rejected: 'delivery error'})[status] || 'sending…';
}

function setMsgStatus(id, status) {
    const el = document.querySelector('[data-msgid="' + id + '"] .msg-status');
    if (el) {
        el.className = 'msg-status ' + status;
        el.innerText = txLabel(status);
    }
    dbGetAll('messages').then(all => {
        const rec = all.find(m => m.id === id);
        if (rec) { rec.status = status; dbPut('messages', rec).catch(() => {}); }
    }).catch(() => {});
}

function trackOutgoing(id, text) {
    const timer = setTimeout(() => {
        // Aparatul nu a confirmat nici reusita, nici esecul. Cel mai probabil
        // s-a intrerupt legatura; nu spunem "trimis" pe baza tacerii.
        if (pendingTx.has(id)) { pendingTx.delete(id); setMsgStatus(id, 'unknown'); }
    }, TX_ACK_TIMEOUT_MS);
    pendingTx.set(id, { text, timer });
}

// Chemata cand vine "[TX]: ..." de la aparat.
function confirmOutgoing(echo) {
    for (const [id, rec] of pendingTx) {
        if (echo.includes(rec.text)) {
            clearTimeout(rec.timer);
            pendingTx.delete(id);
            setMsgStatus(id, 'sent');
            return true;
        }
    }
    return false;
}

// Chemata la orice mesaj de esec venit de la aparat. Marcam cel mai vechi
// mesaj in asteptare: aparatul trimite pe rand, deci ala e cel picat.
function failOldestOutgoing() {
    const first = pendingTx.keys().next();
    if (first.done) return false;
    const id = first.value;
    clearTimeout(pendingTx.get(id).timer);
    pendingTx.delete(id);
    setMsgStatus(id, 'failed');
    return true;
}

async function restoreChat() {
    let all = [];
    try { all = await dbGetAll('messages'); } catch (e) { return; }
    if (!all.length) return;
    all.sort((a, b) => a.ts - b.ts);
    for (const m of all) {
        // Un mesaj ramas "in curs" dintr-o sesiune veche nu mai are cum sa
        // fie confirmat: il aratam ca neconfirmat, nu ca trimis.
        appendMsg(m.text, m.type, { id: m.id, target: m.target, status: m.status === 'pending' ? 'unknown' : m.status, restored: true, ts: m.ts });
    }
}

/* ---------- mesaje scurte gata facute ---------- */
const QUICK_MESSAGES = ['OK', 'On my way', 'Arrived', 'Wait for me', 'Send position', 'Need help'];

function renderQuickBar() {
    const bar = document.getElementById('quick-bar');
    if (!bar) return;
    bar.innerHTML = QUICK_MESSAGES.map(m =>
        '<button class="chip" onclick="draftQuick(' + JSON.stringify(m).replace(/"/g, '&quot;') + ')">'
        + escapeHtml(m) + '</button>').join('');
}

async function sendQuick(text) {
    if (text === 'Send position') {
        if (!recentFix()) { showToast('No recent position from GLYPH', 'warning'); return; }
        text = lastDeviceFix.lat.toFixed(5) + ',' + lastDeviceFix.lng.toFixed(5);
    }
    await sendMessageText(text);
}

/* ---------- cautare in conversatie ---------- */
function filterChat() {
    document.getElementById('chat-box').classList.toggle('all-direct',directId==='inbox');
    const q = (document.getElementById('chat-search').value || '').trim().toLowerCase();
    let shown = 0;
    const peer = people.get(directId);
    const unique = peer && [...people.values()].filter(p => p.name === peer.name).length === 1;
    document.querySelectorAll('#chat-box .msg').forEach(el => {
        const d = el.dataset;
        const match = directId === 'inbox' ? d.kind === 'dm' || (d.target || '').startsWith('!')
            : directId
            ? d.target === directId || (d.kind === 'dm' && (d.address ? d.address === directId : unique && d.sender === peer.name))
            : (d.kind || d.target || 'public') === destination();
        const hit = el.classList.contains('sys-alert') || el.classList.contains('sos') ||
            (match && (!q || el.textContent.toLowerCase().includes(q)));
        el.hidden = !hit;
        if (hit) shown++;
    });
    const none = document.getElementById('chat-nohit');
    if (none) {
        none.textContent = q ? 'Nothing matches that.' : directId ? 'No messages with this node yet.' : 'No messages on this channel yet.';
        none.classList.toggle('hidden', !!shown || (!q && !directId && !!document.getElementById('chat-empty')));
    }
    document.getElementById('chat-empty')?.classList.toggle('hidden', !!directId);
}

function toggleSearch() {
    const w = document.getElementById('search-wrap');
    const open = w.classList.toggle('open');
    if (open) {
        document.getElementById('chat-search').focus();
    } else {
        document.getElementById('chat-search').value = '';
        filterChat();
    }
}

// The capsule in the header: fill, number, bolt while charging.
function renderBattPill(pct) {
    const pill = document.getElementById('batt-pill');
    if (!pill) return;
    const fill = document.getElementById('batt-pill-fill');
    const num  = document.getElementById('batt-pill-num');
    const bolt = document.getElementById('batt-pill-bolt');

    if (pct === null || pct === undefined || isNaN(pct)) {
        fill.style.width = '0%';
        num.innerText = '--';
        bolt.classList.add('hidden');
        pill.className = 'batt-pill';
        return;
    }
    fill.style.width = Math.max(0, Math.min(100, pct)) + '%';
    fill.className = 'batt-pill-fill'
        + (isCharging ? '' : (pct <= 20 ? ' low' : (pct <= 45 ? ' mid' : '')));
    num.innerText = pct;
    bolt.classList.toggle('hidden', !isCharging);
    pill.className = 'batt-pill'
        + (isCharging ? ' charging' : (pct <= 20 ? ' low' : ''));
}

function setCharging(on) {
    if (on === isCharging) return;
    isCharging = on;
    // Cat timp e cablul in priza procentul urca, deci o avertizare de
    // baterie scazuta pe care nimeni n-o poate urma ar fi doar zgomot.
    if (on) alertOnce('batt', false, '');
    renderBattPill(lastBatteryPct);
}

// =====================================================================
// REZUMATUL IESIRII
// =====================================================================

const trip = { start: Date.now(), msgSent: 0, msgRecv: 0, tMin: null, tMax: null };

function feedTrip(kind, value) {
    if (kind === 'tx') trip.msgSent++;
    else if (kind === 'rx') trip.msgRecv++;
    else if (kind === 'temp' && !isNaN(value)) {
        trip.tMin = trip.tMin === null ? value : Math.min(trip.tMin, value);
        trip.tMax = trip.tMax === null ? value : Math.max(trip.tMax, value);
    }
}

// Cardul de bilant a fost scos din Status la cererea utilizatorului. Numarul
// de mesaje si intervalul de temperatura raman colectate: ajung in jurnalul
// CSV, care e locul unde chiar sunt de folos.
function renderTrip() {
    const el = document.getElementById('trip-body');
    if (!el) return;
    const mins = Math.round((Date.now() - trip.start) / 60000);
    const dist = activeSession ? sessionDistanceKm(activeSession.points) : 0;
    const rows = [
        ['Out for', mins < 60 ? mins + ' min' : Math.floor(mins / 60) + 'h ' + (mins % 60) + 'm'],
        ['Tracked', dist.toFixed(2) + ' km'],
        ['Messages', trip.msgSent + ' sent · ' + trip.msgRecv + ' received'],
        ['Temperature', trip.tMin === null ? '--'
            : trip.tMin.toFixed(1) + '°C to ' + trip.tMax.toFixed(1) + '°C']
    ];
    el.innerHTML = rows.map(r =>
        '<div class="row"><span class="row-label">' + r[0] + '</span>'
        + '<span class="row-value">' + escapeHtml(r[1]) + '</span></div>').join('');
}

// =====================================================================
// GHIDUL DE LA PRIMA PORNIRE
// =====================================================================

// Fiecare pas arata catre un buton adevarat din aplicatie. `sel` il gaseste,
// `tab` spune pe ce ecran trebuie sa fim ca sa fie vizibil, `pad` largeste
// gaura de lumina cand elementul e mic, `round` o face cerc.
// The three buttons on the device, so the guide can name them instead of
// assuming the reader already knows which is which.
const BUTTONS_IMG = 'buttons.jpg';

const GUIDE_KEY = 'glyph_guide_seen_v3';
const GUIDE = [
    { sel: '#btn-connect', round: true, t: 'Tap the logo to connect', img: BUTTONS_IMG,
      b: 'The logo is the connect button. Its ring turns green once the phone is '
       + 'talking to GLYPH. First aid guides, offline maps and recorded tracks are available without GLYPH.'
       + '<br><br>'
       + 'On the device itself there are three buttons, <b>A</b>, <b>B</b> and '
       + '<b>C</b>, top to bottom. Every screen on GLYPH shows what they do there.' },
    { sel: '#batt-pill', pad: 5, t: 'Battery',
      b: 'The capsule fills up as the device charges and empties as it drains. A '
       + 'bolt means a cable is in.' },
    { sel: '#sec-badge', pad: 6, t: 'Public or encrypted',
      b: 'Shows where your messages go. <b>PUBLIC</b>: to everyone with a '
       + 'Meshtastic radio in range. A lock with your team name: only to your '
       + 'team, encrypted. You receive both either way.' },
    { sel: '#rec-chip', pad: 6, t: 'Recording',
      b: 'This appears only while GLYPH is recording, and counts the points as they '
       + 'come in. <b>Tap it</b> to jump straight to the map and watch the track draw.' },
    { sel: '.nav-btn:nth-child(1)', t: 'Home',
      b: 'What the device reports right now: time, position, satellites, '
       + 'temperature — and whether any part of the hardware has stopped answering.' },
    { sel: '.nav-btn:nth-child(2)', t: 'Messages', tab: 'tab-comms',
      b: 'Use Private for one node, Team for GLYPH, or Public for the mesh. A sent message says <b>sent on air</b> only once the '
       + 'device confirms the radio transmission — not merely that your phone '
       + 'handed it over.' },
    { sel: '#open-quick', tab: 'tab-comms', t: 'Quick messages',
      b: 'Choose a draft, check the recipient and tap send.' },
    { sel: '.nav-btn:nth-child(3)', t: 'Map', tab: 'tab-map',
      b: 'The map. The green dot is <b>GLYPH</b>, never your phone — the phone can be '
       + 'forty kilometres away in a car.' },
    { sel: '#btn-follow', round: true, tab: 'tab-map', t: 'Follow the device',
      b: 'The map keeps up with GLYPH on its own. Drag the map and it stops following, '
       + 'so you can look elsewhere; this button starts it again and lights up green '
       + 'while it is following.' },
    { sel: '#btn-edit', round: true, tab: 'tab-map', t: 'Drawing tools',
      b: 'Opens the route panel: draw a route, or have one found between two places, '
       + 'then send it to GLYPH. KML files are behind <b>⋯</b>. Closed by default so '
       + 'the map gets the whole screen.<br><br>'
       + 'The layers button above switches between the dark map and satellite. Before a '
       + 'trip, save the map you will need: the button under it keeps what you see, the map '
       + 'button next to <b>Send to GLYPH</b> keeps a band along your route.<br><br>'
       + '<b>Long-press the map</b> to broadcast that spot to your team.' },
    { sel: '.nav-btn:nth-child(4)', t: 'Files', tab: 'tab-files',
      b: 'The memory card inside GLYPH, newest first, with tracks, routes, books and logs '
       + 'apart. Every track this phone recorded is kept too, even after closing the app.' },
    { sel: '#files-seg', tab: 'tab-files', t: 'Tracks, Maps, SD card and Books',
      b: '<b>SD card</b> is what GLYPH keeps. <b>Books</b>: send one of the classics, or any EPUB '
       + 'or TXT from your phone; on GLYPH, menu → Books, <b>C</b> turns the page. '
       + '<b>Tracks</b> shows phone recordings. <b>Maps</b> lists saved areas.' },
    { sel: '.nav-btn:nth-child(5)', t: 'Settings', tab: 'tab-control',
      b: 'Team channel, power mode and firmware updates. Notifications and the range '
       + 'check are under <b>App → Advanced</b>.' },
    { sel: '#card-shortcuts', tab: 'tab-control', t: 'The combinations', img: BUTTONS_IMG,
      b: '<b>A + B</b> starts and stops recording.<br>'
       + '<b>B + C</b> broadcasts SOS.<br>'
       + '<b>A + C</b> shuts the device down.<br><br>'
       + 'Each one is also a row here, and the red ones ask before they fire.' }
];

let guideStep = 0;
let guideDemoChip = false;

function coachEls() {
    return {
        wrap:  document.getElementById('coach'),
        hole:  document.getElementById('coach-hole'),
        ring:  document.getElementById('coach-ring'),
        line:  document.getElementById('coach-line'),
        card:  document.getElementById('coach-card')
    };
}

function renderGuide() {
    const g = GUIDE[guideStep];
    const el = coachEls();

    document.getElementById('coach-step').innerText =
        (guideStep + 1) + ' of ' + GUIDE.length;
    document.getElementById('coach-title').innerText = g.t;
    document.getElementById('coach-body').innerHTML = g.b;

    const fig = document.getElementById('coach-img');
    // The picture changes the card's height once it has loaded.
    fig.onload = () => { if (GUIDE[guideStep] === g) positionCoach(g, el); };
    if (g.img) { fig.src = g.img; fig.classList.remove('hidden'); }
    else { fig.classList.add('hidden'); fig.removeAttribute('src'); }
    document.getElementById('coach-next').innerText =
        guideStep === GUIDE.length - 1 ? 'Done' : 'Next';
    document.getElementById('coach-back').style.visibility = guideStep ? 'visible' : 'hidden';

    if (g.tab) switchTab(g.tab);

    // Insigna de inregistrare exista doar cat inregistrezi. Ca sa poata fi
    // aratata, o afisam pe durata pasului si o ascundem la loc dupa.
    const chip = document.getElementById('rec-chip');
    if (g.sel === '#rec-chip' && chip.classList.contains('hidden')) {
        chip.classList.remove('hidden');
        guideDemoChip = true;
    } else if (guideDemoChip && g.sel !== '#rec-chip') {
        if (!activeSession) chip.classList.add('hidden');
        guideDemoChip = false;
    }

    // Schimbarea de tab si afisarea insignei muta lucrurile: masuram dupa
    // ce browserul a asezat totul, nu inainte.
    requestAnimationFrame(() => requestAnimationFrame(() => positionCoach(g, el)));
}

function positionCoach(g, el) {
    const target = document.querySelector(g.sel);
    if (!target) { el.hole.setAttribute('width', 0); el.line.setAttribute('d', ''); return; }

    // A section of a scrolled page can be off the screen (the guide started
    // from the bottom of Control): bring it to the middle before measuring,
    // or the card is placed beside something nobody can see.
    const seen = target.getBoundingClientRect();
    if (seen.top < 60 || seen.bottom > window.innerHeight - 90) target.scrollIntoView({ block: 'center' });

    const r = target.getBoundingClientRect();
    const pad = g.pad != null ? g.pad : 8;
    let x = r.left - pad, y = r.top - pad, w = r.width + pad * 2, h = r.height + pad * 2;
    const rad = g.round ? Math.max(w, h) / 2 : 14;
    if (g.round) {
        // Cerc: latura mare pentru amandoua, centrat pe element.
        const side = Math.max(w, h);
        x = r.left + r.width / 2 - side / 2;
        y = r.top + r.height / 2 - side / 2;
        w = h = side;
    }

    [el.hole, el.ring].forEach(n => {
        n.setAttribute('x', x); n.setAttribute('y', y);
        n.setAttribute('width', w); n.setAttribute('height', h);
        n.setAttribute('rx', rad);
    });

    // Fisa se aseaza in jumatatea opusa elementului, ca sa nu-l acopere.
    const vh = window.innerHeight;
    const below = y + h < vh * 0.45;
    el.card.style.top = 'auto'; el.card.style.bottom = 'auto';
    const cardH = Math.min(el.card.offsetHeight || 200, vh - 28);
    // 58px de spatiu intre fisa si element: sub atat, sageata iese un carlig
    // scurt in loc de o sageata care chiar arata directia.
    const GAP = 58;
    const top = below ? Math.min(y + h + GAP, vh - cardH - 14)
                      : Math.max(y - cardH - GAP, 14);
    // Whatever the element, the card stays whole on the screen.
    el.card.style.top = Math.max(14, Math.min(top, vh - cardH - 14)) + 'px';

    // Sageata: din marginea fisei catre element, cu o mica curba ca sa nu
    // fie o linie dreapta care pare o eroare de desen.
    const cr = el.card.getBoundingClientRect();
    const tx = x + w / 2;
    const ty = below ? y + h + 6 : y - 6;
    const sx = Math.max(cr.left + 26, Math.min(tx, cr.right - 26));
    const sy = below ? cr.top - 8 : cr.bottom + 8;
    // Curbura creste cu departarea pe orizontala, ca sageata sa arate la fel
    // de bine si cand elementul e fix sub fisa, si cand e intr-un colt.
    const bow = Math.max(18, Math.min(46, Math.abs(tx - sx) * 0.45));
    const mx = (sx + tx) / 2 + (tx > sx ? bow : -bow);
    const my = (sy + ty) / 2;
    el.line.setAttribute('d', 'M' + sx + ' ' + sy + ' Q' + mx + ' ' + my + ' ' + tx + ' ' + ty);
}

function openGuide() {
    guideStep = 0;
    coachEls().wrap.classList.add('show');
    renderGuide();
}

function guideNext() {
    if (guideStep < GUIDE.length - 1) { guideStep++; renderGuide(); return; }
    closeGuide();
}

function guideBack() { if (guideStep) { guideStep--; renderGuide(); } }

function closeGuide() {
    coachEls().wrap.classList.remove('show');
    const chip = document.getElementById('rec-chip');
    if (guideDemoChip && !activeSession) chip.classList.add('hidden');
    guideDemoChip = false;
    try { localStorage.setItem(GUIDE_KEY, '1'); } catch (e) {}
    // Semnul de intrebare dispare dupa ce ghidul a fost parcurs. Reluarea
    // ramane disponibila din Control, unde nu incurca antetul.
    const help = document.getElementById('btn-help');
    if (help) help.classList.add('hidden');
}

// Rotirea telefonului sau tastatura care se deschide muta elementul de sub
// reflector; fara asta gaura ar ramane peste un loc gol.
window.addEventListener('resize', () => {
    if (coachEls().wrap.classList.contains('show')) renderGuide();
});

function usbIntroSeen() {
    try { return localStorage.getItem(USB_INTRO_KEY) === '1'; } catch (e) { return true; }
}

function maybeShowGuide() {
    // The tour and USB setup remain available under Settings > App.
    // Never cover emergency controls with a scheduled walkthrough.
    document.getElementById('btn-help').classList.add('hidden');
}



// =====================================================================
// TRIMITEREA UNEI RUTE CATRE CARDUL GLYPH
//
// Bucata pleaca, aparatul confirma, pleaca urmatoarea. Fara asta,
// receptia lui - care are un singur sertar - ar pierde bucati in rafala
// si fisierul ar ajunge corupt fara niciun semn.
// =====================================================================

// Cat de mare e o bucata de fisier trimisa aparatului, in octeti bruti.
//
// NU e o constanta: aparatul o anunta la conectare prin SYS_BUF, fiindca
// depinde de marimea sertarului lui de receptie. Valoarea de aici e cea
// prudenta, care merge si cu firmware mai vechi. Am invatat asta pe pielea
// noastra: aplicatia noua trimitea bucati de 168 de octeti catre un aparat
// cu sertar de 192, comanda venea taiata si base64 esua cu "DECODE".
const UPLOAD_CHUNK_SAFE = 120;
let uploadChunkBytes = UPLOAD_CHUNK_SAFE;

function setDeviceChunkSize(n) {
    if (!isFinite(n) || n < 32 || n > 512) return;
    uploadChunkBytes = n;
}
let up = null;

function utf8ToBytes(str) { return new TextEncoder().encode(str); }

function bytesToB64(bytes) {
    let bin = '';
    for (let i = 0; i < bytes.length; i++) bin += String.fromCharCode(bytes[i]);
    return btoa(bin);
}

// The device keeps 600 points of an overlay (MAX_KML_CACHE_POINTS) and its
// card refuses a file over 256 KB. A route from OSRM comes at full
// precision - thousands of points, past 250 KB on a long leg - so the
// upload died with TOO BIG or crawled until it timed out. What leaves the
// phone is the same line, resampled to what the device can draw.
const DEVICE_MAX_ROUTE_POINTS = 600;
const DEVICE_MAX_UPLOAD_BYTES = 262144;
// A route in GLYPH's own memory (ROUTE_MEM_MAX_BYTES in the firmware); 600
// points make about 15 KB.
const DEVICE_MAX_MEMORY_BYTES = 40960;

function thinRoute(points, max) {
    if (points.length <= max) return points;
    const out = [];
    for (let i = 0; i < max; i++) {
        out.push(points[Math.round(i * (points.length - 1) / (max - 1))]);
    }
    return out;
}

// target 'mem': into GLYPH's memory, shown whole on its map at once (no card
// needed). 'sd': onto its card only, for later; nothing opens. Firmware
// before 04.10.26 (no "routemem") keeps every route on the card and shows it.
// The relief that follows the route in the same send: made before the
// route leaves, uploaded as soon as the route is on GLYPH.
let terrainPending = null;
// Why a route went without relief, said once it is there.
let terrainNote = '';
// The route on its way up, kept on the phone when it arrives (syncGlyphRoute).
let routeSending = null;

async function sendRouteToDevice(target) {
    if (!isConnected) { showToast('Connect to GLYPH first', 'warning'); return; }
    if (legacyBlocked('Sending routes to the card')) return;
    if (up) { showToast('An upload is already running', 'warning'); return; }
    if (routePoints.length < 2) { showToast('Draw at least two points first', 'warning'); return; }
    const memory = deviceCaps.has('routemem');
    if (target === 'sd' && !memory) {
        showAlert('Update GLYPH first', 'Saving a route on the card without opening it needs '
            + 'GLYPH firmware 04.10.26 or newer. <b>Send to GLYPH</b> puts it on the card and shows it.');
        return;
    }
    if ((target === 'sd' || !memory) && !sdPresent) {
        showAlert('No memory card', target === 'sd'
            ? 'Put a card in GLYPH to keep routes on it. <b>Send to GLYPH</b> works without one.'
            : 'This GLYPH keeps routes on its card. Put one in, or update GLYPH: from 04.10.26 '
              + 'a route goes into its own memory.');
        return;
    }
    const mode = target === 'sd' ? 'sd' : memory ? 'mem' : '';

    const forDevice = thinRoute(routePoints, DEVICE_MAX_ROUTE_POINTS);
    const kml = getKMLString(forDevice);

    let name = (document.getElementById('filename').value || '').trim() || 'My_Route';
    name = name.replace(/[^A-Za-z0-9_.-]/g, '_').slice(0, 40);
    if (!/\.kml$/i.test(name)) name += '.kml';
    // Kept on the phone once it is on GLYPH, under the name GLYPH reports it by.
    routeSending = { file: (mode === 'mem' ? 'mem:' : '') + name, pts: forDevice.map(p => [p.lat, p.lng]) };

    const bytes = utf8ToBytes(kml);
    const limit = mode === 'mem' ? DEVICE_MAX_MEMORY_BYTES : DEVICE_MAX_UPLOAD_BYTES;
    if (bytes.length > limit) {
        showAlert('Route too large',
            'The file is ' + Math.round(bytes.length / 1024) + ' KB and GLYPH takes '
          + Math.round(limit / 1024) + ' KB. Shorten the name or the route, or save it on the card.');
        return;
    }

    // Route and relief go together, in one send: the heights for its area
    // are fetched first (a few seconds, needs internet once), then the route
    // and its relief go up one after the other under the same bar.
    terrainPending = null;
    terrainNote = '';
    const label = name + ' · ' + forDevice.length + ' points · ' + Math.max(1, Math.round(bytes.length / 1024)) + ' KB';
    const withRelief = mode !== 'sd' && deviceCaps.has('terrain') && typeof makeTerrainForRoute === 'function';
    if (withRelief) {
        up = { preparing: true };                 // no second send meanwhile
        const bar = document.getElementById('up-bar');
        bar.classList.remove('hidden');
        document.getElementById('up-name').innerText = 'Preparing the relief for ' + name.replace(/\.kml$/i, '') + '…';
        document.getElementById('up-fill').style.width = '0%';
        const relief = await makeTerrainForRoute(forDevice);
        up = null;
        if (!isConnected) { bar.classList.add('hidden'); showToast('Connect to GLYPH first', 'warning'); return; }
        if (relief.bytes) terrainPending = relief;
        else if (relief.offline) terrainNote = 'without relief: no internet for the heights';
    }
    startFileUpload(name, bytes, label + (terrainPending ? ' · then the relief' : ''), 'route', mode);
}

// Sends a file to the card, chunk by chunk, each one acknowledged. Routes
// show progress in the route panel, books in the Books section.
async function startFileUpload(name, bytes, label, kind, mode) {
    if (!isConnected) { showToast('Connect to GLYPH first', 'warning'); return false; }
    if (up) { showToast('An upload is already running', 'warning'); return false; }
    const ui = kind === 'book'
        ? { bar: 'book-bar', name: 'book-name', fill: 'book-fill' }
        : { bar: 'up-bar', name: 'up-name', fill: 'up-fill' };
    up = { name, bytes, sent: 0, timer: null, t0: Date.now(), kind, ui, label, mode: mode || '' };
    document.getElementById(ui.bar).classList.remove('hidden');
    document.getElementById(ui.name).innerText = label;
    document.getElementById(ui.fill).style.width = '0%';

    armUploadTimeout();
    const ok = await sendCmd('CMD_PUT:' + name + '|' + bytes.length + (mode ? '|' + mode : ''), { quiet: true });
    if (!ok && up) failUpload('the phone could not send over Bluetooth');
    return ok;
}

function hideUploadBar(u) {
    if (u && u.ui) document.getElementById(u.ui.bar).classList.add('hidden');
}

// Un transfer care se opreste are trei explicatii, si aplicatia le poate
// deosebi: legatura a cazut, aparatul s-a resetat, sau chiar nu raspunde.
// Sunt lucruri diferite si se repara diferit, deci merita numite.
function stallReason(since) {
    if (!isConnected)                       return 'the Bluetooth link dropped';
    if (lastRebootAt && lastRebootAt >= (since || 0)) return 'the device restarted';
    return 'no answer from the device';
}

// Daca aparatul nu raspunde, nu ramanem agatati la nesfarsit cu o bara de
// progres inghetata: renuntam si spunem de ce.
function armUploadTimeout() {
    if (!up) return;
    clearTimeout(up.timer);
    up.timer = setTimeout(() => {
        if (!up) return;
        if (isConnected) sendCmd('CMD_PUTABORT', { quiet: true });
        failUpload(stallReason(up.t0));
    }, 9000);
}

// The counter moves only after the write has actually gone out, and a
// failed write fails the upload with a reason instead of a frozen bar.
async function sendNextUploadChunk() {
    if (!up) return;
    armUploadTimeout();

    if (up.sent >= up.bytes.length) {
        const done = await sendCmd('CMD_PUTEND', { quiet: true });
        if (up && !done) failUpload('the phone could not send the last piece');
        return;
    }

    const slice = up.bytes.slice(up.sent, up.sent + uploadChunkBytes);
    const ok = await sendCmd('CMD_PUTD:' + bytesToB64(slice), { quiet: true });
    if (!up) return;                       // cancelled or failed meanwhile
    if (!ok) { failUpload('a Bluetooth write failed'); return; }

    up.sent += slice.length;
    const pct = Math.round(up.sent * 100 / up.bytes.length);
    document.getElementById(up.ui.fill).style.width = pct + '%';
    // Long files (books) say how long is left; a route takes seconds.
    if (up.bytes.length > 20000) {
        const secs = (Date.now() - up.t0) / 1000;
        const left = secs > 3 ? Math.round(secs * (up.bytes.length - up.sent) / up.sent) : null;
        document.getElementById(up.ui.name).innerText = up.label + ' · ' + pct + '%'
            + (left !== null ? ' · ' + (left >= 60 ? Math.round(left / 60) + ' min' : left + ' s') + ' left' : '');
    }
}

function finishUploadUI(name) {
    const u = up;
    if (u) clearTimeout(u.timer);
    up = null;
    hideUploadBar(u);
    if (name === 'terrain.glc') {
        const msg = 'Route and relief sent — GLYPH is showing them';
        showToast(msg, 'success');
        notify('done', 'Route sent', msg, { tag: 'glyph-up' });
        logEvent('file', 'uploaded the relief for the route');
        if (isConnected) setTimeout(requestSDList, 400);
        return;
    }
    if (routeSending && u && u.kind === 'route') {
        rememberSentRoute(routeSending.file, routeSending.pts);
        if (u.mode !== 'sd') showGlyphRoute(routeSending.file, routeSending.pts);
        routeSending = null;
    }
    // The route is on GLYPH: its relief goes right after, under the same bar.
    const relief = terrainPending;
    terrainPending = null;
    if (relief && isConnected && !(u && u.mode === 'sd')) {
        logEvent('file', 'uploaded ' + name);
        startFileUpload('terrain.glc', relief.bytes, relief.label, 'route', 'mem');
        return;
    }
    const isBook = /^books\//.test(name);
    const onCard = u && u.mode === 'sd';
    const msg = isBook ? 'Book is on GLYPH — open it under Books'
              : onCard ? 'Saved on GLYPH\'s card — choose it there under Routes'
              : 'Route sent — GLYPH is showing it whole' + (terrainNote ? ' (' + terrainNote + ')' : '');
    showToast(msg, 'success');
    notify('done', isBook ? 'Book sent' : onCard ? 'Route saved' : 'Route sent', msg, { tag: 'glyph-up' });
    logEvent('file', 'uploaded ' + name);
    // Cardul are un fisier in plus: lista trebuie sa-l arate.
    if (isConnected) setTimeout(requestSDList, 400);
}

function failUpload(why) {
    const u = up;
    if (u) clearTimeout(u.timer);
    up = null;
    terrainPending = null;
    hideUploadBar(u);
    // The route got there; only its relief did not.
    if (u && u.name === 'terrain.glc') showToast('Route sent, but not its relief: ' + why, 'warning');
    else showToast('Upload failed: ' + why, 'error');
}

function cancelUpload() {
    const u = up;
    if (!u) return;
    sendCmd('CMD_PUTABORT', { quiet: true });
    clearTimeout(u.timer);
    up = null;
    hideUploadBar(u);
    showToast('Upload cancelled');
}

// =====================================================================
// CONFIRMARI VENITE PE RADIO
//

// =====================================================================
// SOS: starea raportata de aparat
// =====================================================================
let sosState = 0;      // 0 oprit, 1 difuzeaza, 2 in pauza intre reluari

function setSosState(kind, arg) {
    sosState = kind;
    if (kind) { clearTimeout(sosWait); sosWait = null; }
    const el = document.getElementById('sos-banner');
    if (!el) return;
    if (kind === 0) {
        el.classList.add('hidden');
        document.body.classList.remove('sos-on');
        return;
    }
    el.classList.remove('hidden');
    document.body.classList.add('sos-on');
    document.getElementById('sos-text').innerText = (kind === 1)
        ? 'SOS active · round ' + arg
        : 'SOS armed · will repeat';
    el.classList.toggle('standby', kind === 2);
}

function stopSos() {
    showConfirm('Stop SOS',
        'This stops the distress call completely. It will not repeat again.',
        () => sendCmd('CMD_SOS_STOP'));
}

// =====================================================================
// MASURAREA RAZEI
// =====================================================================
const rangeSamples = [];

function sendRangePing() {
    if (!isConnected) { showToast('Connect to GLYPH first', 'warning'); return; }
    sendCmd('CMD_PING');
    showToast('Ping sent — waiting for replies');
}

function noteRangeReply(line) {
    // "NUME|rssi|snr|corp"
    const p = line.split('|');
    if (p.length < 3) return;
    rangeSamples.unshift({
        peer: p[0], rssi: parseFloat(p[1]), snr: parseFloat(p[2]), t: Date.now()
    });
    if (rangeSamples.length > 50) rangeSamples.pop();
    renderRange();
    showToast(p[0] + ' answered: ' + p[1] + ' dBm', 'success');
}

// toLocaleTimeString().slice(0,5) da "3:23:" la ore cu o singura cifra.
function fmtClock(ts) {
    const d = new Date(ts);
    return String(d.getHours()).padStart(2, '0') + ':' + String(d.getMinutes()).padStart(2, '0');
}

function renderRange() {
    const box = document.getElementById('range-list');
    if (!box) return;
    if (!rangeSamples.length) {
        box.innerHTML = '<div class="empty">No replies yet.<br>'
            + 'Ping asks every GLYPH in range to answer with how well it heard you.</div>';
        return;
    }
    box.innerHTML = rangeSamples.map(s => {
        // Sub -15 dB SNR esti la limita a ce poate decoda radioul.
        const cls = s.snr > -5 ? 'good' : (s.snr > -15 ? '' : 'bad');
        return `<div class="file-row">
            <div class="file-main">
              <div class="file-name">${escapeHtml(s.peer)}</div>
              <div class="file-sub">${fmtClock(s.t)}</div>
            </div>
            <span class="row-value ${cls}">${s.rssi} dBm</span>
            <span class="row-value ${cls}">${s.snr} dB</span>
          </div>`;
    }).join('');
}

// =====================================================================
// DIAGNOSTIC
// =====================================================================
const diagLines = [];

function requestDiag() {
    if (!isConnected) { showToast('Connect to GLYPH first', 'warning'); return; }
    diagLines.length = 0;
    document.getElementById('diag-body').innerHTML = '<div class="empty">Asking the device…</div>';
    sendCmd('CMD_DIAG');
}

function noteDiagLine(line) {
    const i = line.indexOf('|');
    if (i < 0) return;
    diagLines.push({ k: line.slice(0, i), v: line.slice(i + 1) });
}

function renderDiag() {
    const box = document.getElementById('diag-body');
    if (!box) return;
    if (!diagLines.length) { box.innerHTML = '<div class="empty">No answer.</div>'; return; }
    box.innerHTML = diagLines.map(d =>
        '<div class="row stack"><span class="row-label">' + escapeHtml(d.k) + '</span>'
        + '<span class="row-value" style="font-size:12.5px">' + escapeHtml(d.v) + '</span></div>'
    ).join('');
}

function copyDiag() {
    const text = diagLines.map(d => d.k + ': ' + d.v).join('\n');
    copyText(text, 'Copied');
}

// One way to copy: the app's own clipboard inside the Android app, the
// browser's elsewhere, and a dialog showing the text when neither works.
function copyText(text, okMsg) {
    const done = () => showToast(okMsg || 'Copied', 'success');
    const fallback = () => showAlert('Copy', '<span style="user-select:all">' + escapeHtml(text) + '</span>');
    if (window.GlyphNative && window.GlyphNative.copy) {
        window.GlyphNative.copy(text).then(done).catch(fallback);
    } else if (navigator.clipboard) {
        navigator.clipboard.writeText(text).then(done).catch(fallback);
    } else {
        fallback();
    }
}

// =====================================================================
// ACTUALIZAREA FIRMWARE-ULUI, PRIN WI-FI
//
// Telefonul nu mai carauseste imaginea. Ducea 1,4 MB in bucati de 168 de
// octeti, fiecare confirmata: zece minute de tinut telefonul nemiscat langa
// aparat, si totul de la capat daca legatura clipea o data. Aparatul are
// Wi-Fi; peste Wi-Fi acelasi fisier ajunge in sub un minut. Telefonul doar
// spune in ce retea sa intre si de unde sa ia fisierul.
//
// Aparatul scrie in partitia de aplicatie INACTIVA si comuta pe ea abia
// dupa ce imaginea trece verificarea, deci o intrerupere la mijloc il lasa
// pe firmware-ul pe care il avea, functional.
// =====================================================================

let ota = null;                  // see startWifiUpdate
let otaSlotOk = null;            // second app partition? null = not reported
let otaSlotBytes = 0;
let otaProto = 0;                // Wi-Fi update protocol the firmware speaks
let otaCapsKnown = false;        // the CMD_STATE answer has finished

const WIFI_SSID_KEY = 'glyph_wifi_ssid';
const WIFI_PASS_KEY = 'glyph_wifi_pass';

// SYS_OTASLOT:<1|0>|<bytes>[|<protocol>]
function noteOtaSlot(raw) {
    const p = String(raw).split('|');
    otaSlotOk    = p[0] === '1';
    otaSlotBytes = parseInt(p[1], 10) || 0;
    otaProto     = parseInt(p[2], 10) || 1;
    otaCapsKnown = true;
    renderFirmwareState();
}

// Firmware that never says SYS_OTASLOT predates updates over Wi-Fi, and
// does not know CMD_WOTA. Such a build used to treat an unknown line as a
// chat message and broadcast it over LoRa - with the Wi-Fi password in it.
// Nothing is sent to it.
function otaUnsupported() { return otaCapsKnown && otaSlotOk === null; }

function otaSlotBlocked() {
    if (otaUnsupported()) {
        showAlert('This GLYPH cannot update itself yet',
            'The firmware it runs (<b>' + escapeHtml(deviceVersion || '?') + '</b>) is '
          + 'older than updates over Wi-Fi, so it would not understand the request.'
          + '<br><br><b>It needs a cable once.</b> On a computer open ' + FLASHER_LINK + ', '
          + 'connect GLYPH over USB and write the published build. Then start Wi-Fi updates '
          + 'from this screen.');
        return true;
    }
    if (otaSlotOk !== false) return false;
    showAlert('This device cannot update itself',
        'Its partition table has a single application slot, so there is '
      + 'nowhere to write an update except over the firmware that is running.'
      + '<br><br>Flash it once over USB from ' + FLASHER_LINK + ' with the current '
      + 'build - it carries the two-slot table - then start Wi-Fi updates '
      + 'from this screen.');
    return true;
}

function openWifiForm() {
    const form = document.getElementById('wifi-form');
    try {
        document.getElementById('wifi-ssid').value = localStorage.getItem(WIFI_SSID_KEY) || '';
        const pass = localStorage.getItem(WIFI_PASS_KEY);
        document.getElementById('wifi-pass').value = pass || '';
        document.getElementById('wifi-remember').checked = !!pass;
    } catch (e) {}
    document.getElementById('wifi-note').textContent =
        'Use 2.4 GHz Wi-Fi with internet. Keep the hotspot on.'
        + (retryImageUrl && pendingFirmware?.url !== retryImageUrl ? ' Trying the alternate server.' : '');
    form.classList.remove('hidden');
    form.scrollIntoView({ block: 'nearest', behavior: 'smooth' });
    document.getElementById('wifi-ssid').focus();
}

function closeWifiForm() {
    document.getElementById('wifi-form').classList.add('hidden');
}

// The longest line the link takes in one write, worked out from the chunk
// size the device derived from the negotiated MTU (see SYS_BUF).
function maxLineBytes() {
    return Math.floor(uploadChunkBytes / 3) * 4 + 10;
}

let pendingFirmware = null;      // { url, len, sha } from checkPublishedImage

async function startWifiUpdate() {
    if (!isConnected) { showToast('Connect to GLYPH first', 'warning'); return; }
    if (ota) { showToast('An update is already running', 'warning'); return; }
    if (!otaCapsKnown || otaSlotBlocked() || !pendingFirmware || usbFlashing) return;
    if (otaProto >= 2 && !/^[0-9a-f]{64}$/i.test(pendingFirmware.sha || '')) {
        showAlert('Missing checksum', 'Refresh the published build or update via USB.');
        return;
    }

    const ssid = document.getElementById('wifi-ssid').value;
    const pass = document.getElementById('wifi-pass').value;
    if (!ssid.trim()) { showToast('Which network?', 'warning'); return; }
    if (utf8ToBytes(ssid).length > 32) { showToast('A network name is at most 32 bytes', 'warning'); return; }
    if (pass.length && (pass.length < 8 || utf8ToBytes(pass).length > 63)) {
        showToast('A Wi-Fi password is 8 to 63 characters', 'warning'); return;
    }

    if (pendingFirmware.link !== txChar || pendingFirmware.protocol !== otaProto) {
        closeWifiForm();
        showToast('Connection changed. Check for updates again.', 'warning');
        return;
    }
    const url = pendingFirmware.url;
    let lines;
    if (otaProto >= 2) {
        lines = [
            'CMD_WOTA2N:' + bytesToB64(utf8ToBytes(ssid)) + '|' + bytesToB64(utf8ToBytes(pass)),
            'CMD_WOTA2:' + bytesToB64(utf8ToBytes(url)) + '|' + (pendingFirmware.sha || '')
        ];
    } else {
        // The first firmware with Wi-Fi updates splits on '|' and trims the
        // line: such characters would arrive mangled and it would fail to
        // join with no clue why. Say so up front.
        if (/\|/.test(ssid + pass) || pass !== pass.trim()) {
            showAlert('This password cannot be sent to this firmware',
                'GLYPH runs <b>' + escapeHtml(deviceVersion || '?') + '</b>, which cannot receive '
              + 'a "|" or spaces at the start or end of the network name or password. '
              + 'Use another network (a phone hotspot works) for this one update; '
              + 'the next firmware takes any password.');
            return;
        }
        lines = ['CMD_WOTA:' + ssid + '|' + pass + '|' + url];
    }
    if (lines.some(l => utf8ToBytes(l).length + 1 > maxLineBytes())) {
        showAlert('Too long for this Bluetooth link',
            'Reconnect to GLYPH and try again. If Bluetooth still cannot carry the request, use USB-C.');
        return;
    }

    try {
        localStorage.setItem(WIFI_SSID_KEY, ssid);
        if (document.getElementById('wifi-remember').checked) localStorage.setItem(WIFI_PASS_KEY, pass);
        else localStorage.removeItem(WIFI_PASS_KEY);
    } catch (e) {}

    closeWifiForm();
    const transfer = ota = {
        timer: null, pct: 0, t0: Date.now(), advanced: Date.now(), phase: 'request',
        fromVersion: deviceVersion, toVersion: pendingFirmware.version,
        url, linkLost: false, expectReboot: false, link: txChar, protocol: otaProto
    };
    document.getElementById('ota-bar').classList.remove('hidden');
    document.getElementById('btn-fw-site').classList.add('hidden');
    document.getElementById('ota-fill').style.width = '0%';
    document.getElementById('ota-stop').disabled = false;
    setOtaText('Sending request', 'Bluetooth · Keep GLYPH nearby');
    armOtaTimeout(4000);

    for (let i = 0; i < lines.length; i++) {
        if (ota !== transfer || transfer.stopping) return;
        if (!isConnected || txChar !== transfer.link || transfer.linkLost) return;
        // A GATT write only confirms delivery to the BLE stack. From protocol
        // 3 wait until GLYPH has decoded the network before sending the URL.
        const ack = i === 0 && transfer.protocol >= 3
            ? new Promise(resolve => { transfer.netAck = resolve; }) : null;
        if (!(await sendCmd(lines[i], { quiet: true }))) {
            if (ota === transfer && !transfer.linkLost) failOta('Bluetooth could not send the request. Reconnect to GLYPH');
            return;
        }
        if (ota !== transfer) return;
        if (ack) {
            await ack;
        } else if (i + 1 < lines.length) {
            await new Promise(resolve => setTimeout(resolve, 200));
        }
    }
}

function setOtaText(title, detail = '') {
    document.getElementById('ota-name').innerText = title;
    document.getElementById('ota-detail').textContent = detail;
}

let retryImageUrl = '';
function otaPhase(phase) {
    if (ota.phase !== phase) {
        ota.phase = phase;
        ota.advanced = Date.now();
    }
    ota.linkLost = false;
}

// Only real progress extends a deadline. Old boards can repeat 0% forever.
// Do not abort a radio transfer just because a BLE notification went missing.
function armOtaTimeout(ms = 6000) {
    if (!ota) return;
    const active = ota;
    clearTimeout(ota.timer);
    ota.timer = setTimeout(() => {
        if (ota !== active) return;
        const age = Math.floor((Date.now() - ota.t0) / 1000);
        const quiet = Math.floor((Date.now() - ota.advanced) / 1000);
        const phase = ota.phase;
        const limit = { request: 18, joining: 40, server: 75, flash: 40, data: 60, check: 45 }[phase] || 60;
        if (!isConnected || ota.linkLost || ota.expectReboot || age >= 200 || quiet >= limit) {
            const linkInterrupted = ota.expectReboot || ota.linkLost || !isConnected;
            if (!linkInterrupted && (phase === 'server' || phase === 'data')) retryImageUrl = ota.url;
            const reason = linkInterrupted ? 'Bluetooth disconnected or GLYPH restarted.'
                : phase === 'request' ? 'No Bluetooth confirmation from GLYPH.'
                : phase === 'joining' ? 'GLYPH did not confirm a Wi-Fi connection. Check the 2.4 GHz hotspot and password.'
                : phase === 'server' ? 'No reply about the firmware server. Check internet access on the hotspot.'
                : phase === 'data' ? 'Last download report at ' + ota.pct + '%. No further progress confirmed.'
                : 'No confirmation from GLYPH during ' + (phase === 'check' ? 'verification.' : 'storage preparation.');
            closeOtaBar();
            showAlert('Check the installed version', reason + '<br><br>Keep power and Wi-Fi on. Reconnect to check the version before retrying.'
                + (retryImageUrl ? ' The next attempt will try a different server first.' : '')
                + (NATIVE_USB ? '<br><br>Once idle, use Settings → App → Install firmware over USB-C.' : ''));
            return;
        }
        if (otaProto >= 3 && !ota.stopping) {
            ota.queried = true;
            sendCmd('CMD_WOTA?', {quiet:true});
        }
        const detail = phase === 'request' ? 'No Bluetooth confirmation yet'
            : phase === 'joining' ? 'Check 2.4 GHz and password'
            : phase === 'server' ? 'Check hotspot internet access'
            : phase === 'data' && !ota.pct && !ota.bytes ? 'No data confirmed yet'
            : 'No new progress reported';
        document.getElementById('ota-detail').textContent = detail + ' · ' + quiet + 's';
        armOtaTimeout();
    }, ms);
}

function noteOtaState(text) {
    if (!ota) return;
    if (/^verified/.test(text)) { noteOtaDone(); return; }
    if (ota.expectReboot || ota.dlStart) return;
    if (/^joining/.test(text)) {
        if (ota.phase !== 'request' && ota.phase !== 'joining') return;
        otaPhase('joining');
        setOtaText('Joining Wi-Fi', 'GLYPH received the request · 2.4 GHz');
    } else if (text === 'clearing space') {
        otaPhase('flash');
        setOtaText('Preparing storage', 'Server connected · Keep power on');
    } else {
        otaPhase('server');
        setOtaText('Opening firmware server', 'Wi-Fi connected · Keep the hotspot on');
    }
    armOtaTimeout();
}

function noteOtaSize(bytes) {
    if (!ota || ota.expectReboot || !Number.isSafeInteger(bytes) || bytes <= 0) return;
    ota.total = bytes;
    if (ota.pct > 0) return;
    ota.dlStart ||= Date.now();
    otaPhase('data');
    setOtaText('Waiting for first data', 'File size confirmed · ' + Math.ceil(bytes / 1024) + ' KiB');
    armOtaTimeout();
}

function noteOtaBytes(raw) {
    if (!ota || !ota.queried || ota.expectReboot || !/^\d+\|\d+$/.test(raw)) return;
    const [got, total] = raw.split('|').map(Number);
    if (!Number.isSafeInteger(total) || total < 65536 || got > total ||
        (ota.total && ota.total !== total) || got < (ota.bytes || 0)) return;
    const pct = Math.floor(got * 100 / total);
    if (pct < ota.pct) return;
    if (got > (ota.bytes || 0)) ota.advanced = Date.now();
    ota.bytes = got;
    ota.total = total;
    noteOtaProgress(pct);
}

function noteOtaProgress(pct) {
    if (!ota || ota.expectReboot || !Number.isInteger(pct) || pct < ota.pct || pct > 100) return;
    otaPhase(pct === 100 ? 'check' : 'data');
    if (pct > ota.pct) ota.advanced = Date.now();
    ota.pct = pct;
    ota.dlStart ||= Date.now();
    document.getElementById('ota-fill').style.width = pct + '%';
    const elapsed = (Date.now() - ota.dlStart) / 1000;
    const left = pct > 5 && elapsed > 2 ? Math.round(elapsed * (100 / pct - 1)) : 0;
    const speed = elapsed >= 2 && pct > 0 && ota.total > 0
        ? Math.round(ota.total * pct / (100 * 1024 * elapsed)) : 0;
    if (pct === 0) {
        setOtaText(ota.bytes ? 'Receiving firmware' : 'Waiting for first data',
            ota.bytes ? ota.bytes + ' bytes received' : 'Download requested · Keep Wi-Fi on');
    } else {
        setOtaText(pct === 100 ? '100% · Checking firmware' : pct + '% · Wi-Fi'
            + (speed ? ' · ' + speed + ' KiB/s' : '') + (left ? ' · ~' + left + 's left' : ''),
            'Keep power on');
    }
    // A repeated status packet must not postpone the watchdog indefinitely.
    armOtaTimeout(Math.max(1, Math.min(6000, ota.advanced + (pct === 100 ? 45000 : 60000) - Date.now(),
        (ota.t0 || Date.now()) + 200000 - Date.now())));
}

// The image checked out and the device is about to restart into it. The
// real confirmation is the version it reports after reconnecting.
function noteOtaDone() {
    if (!ota) { showToast('GLYPH installed an update and is restarting', 'success'); return; }
    ota.expectReboot = true;
    document.getElementById('ota-stop').disabled = true;
    document.getElementById('ota-fill').style.width = '100%';
    setOtaText('verified — restarting into the new firmware…');
    armOtaTimeout(120000);
}

function otaOnLinkLost() {
    if (!ota) return;
    // Only the device can confirm that verification succeeded.
    ota.linkLost = true;
    setOtaText(ota.expectReboot ? 'restarting into the new firmware…'
                                : 'Bluetooth offline · Keep Wi-Fi on and reconnect to check the version.');
    armOtaTimeout(120000);
}

// After a reconnect the version decides how the update ended.
function otaOnVersion(v) {
    if (!ota || !(ota.linkLost || ota.expectReboot)) return;
    const restarted = ota.expectReboot || (lastRebootAt && lastRebootAt >= ota.t0);
    const matches = ota.toVersion ? v === ota.toVersion : !!ota.fromVersion;
    if (matches && (restarted || ota.fromVersion !== v)) {
        finishOtaUI(v);
        return;
    }
    if (restarted) {
        failOta('GLYPH restarted but is still running ' + v + ', so the new image was not accepted');
        return;
    }
    // Link back mid-download: the device is still at it.
    ota.linkLost = false;
    setOtaText('Reconnected', 'Checking update status');
    armOtaTimeout(2000);
}

function closeOtaBar() {
    if (ota) {
        clearTimeout(ota.timer);
        ota.netAck?.();
    }
    document.getElementById('btn-fw-site').classList.remove('hidden');
    ota = null;
    document.getElementById('ota-bar').classList.add('hidden');
    document.getElementById('ota-fill').style.width = '0%';
}

function finishOtaUI(v) {
    retryImageUrl = '';
    closeOtaBar();
    showAlert('Update complete',
        'GLYPH checked the image, switched to it and is now running <b>'
      + escapeHtml(v || deviceVersion || 'the new build') + '</b>.');
    logEvent('ota', 'updated to ' + (v || '?'));
}

function failOta(why) {
    const running = !!ota;
    const target = ota?.toVersion;
    const networkFailure = ota && ['joining','data','server'].includes(ota.phase)
        && !/already running|charge GLYPH|prioritised/i.test(why);
    if (networkFailure && ota.phase !== 'joining') retryImageUrl = ota.url;
    closeOtaBar();
    if (!running && /already running/.test(why)) return;   // our own double tap
    const message = escapeHtml(why) + (/[.!?]$/.test(why) ? '' : '.');
    if (networkFailure && NATIVE_USB && target && appFirmware?.version === target) {
        showConfirm('Update stopped', message + '<br><br>Install ' + escapeHtml(target)
            + ' with a USB-C data cable instead?', () => openUsbSetup(false), 'USB-C setup');
        return;
    }
    showAlert('Update failed', message
      + (NATIVE_USB ? '<br><br>Offline option: Settings → App → Install firmware over USB-C.' : ''));
}

function cancelOta() {
    if (!ota || ota.expectReboot || ota.stopping) return;
    ota.stopping = true;
    const active = ota;
    sendCmd('CMD_WOTAABORT', { quiet: true }).then(sent => {
        if (ota !== active) return;
        if (!sent) { active.stopping = false; showToast('Reconnect to stop the update', 'warning'); return; }
        closeOtaBar();
        showToast('Stop requested');
    });
}

// A line the firmware did not recognise. Usually the app is newer than the
// device; the device now says so instead of treating it as a message.
let unknownWarned = false;
function noteUnknownCommand(name) {
    logEvent('link', 'device did not know ' + name);
    if (unknownWarned) return;
    unknownWarned = true;
    showToast('GLYPH did not understand "' + name + '" - its firmware is older than the app', 'warning');
}

// =====================================================================
// FIRMWARE-UL DE PE SITE
//
// Aplicatia sta la dashboard/glyph.html, binarul la flasher/firmware.bin,
// pe acelasi site - deci il poate citi direct, fara ca tu sa cauti fisiere
// prin telefon. Langa el, firmware.json spune ce versiune este.
//
// De ce exista firmware.json: dintr-un .bin nu se poate citi de afara ce
// versiune contine, fara sa scormonesti prin octeti dupa un sir de
// caractere - fragil si gata sa minta. Un fisier de descriere e cinstit,
// cu conditia sa fie actualizat; de aceea aplicatia verifica si
// dimensiunea, si spune deschis cand descrierea nu se potriveste cu
// binarul, in loc sa te lase sa crezi ceva gresit.
// =====================================================================

// Doua fisiere, doua drumuri. Imaginea contopita e pentru cablu: pagina de
// flash scrie de la offsetul 0, deci ii trebuie bootloader si tabela de
// partitii. Prin Bluetooth se scrie DOAR in partitia de aplicatie, deci
// acolo pleaca imaginea de aplicatie - un sfert din date pe o legatura care
// e oricum partea inceata.
// firmware.bin (~4 MB, contopit) e pentru cablu si il foloseste pagina de
// flash, nu aplicatia. Aplicatia trimite aparatul dupa imaginea de aplicatie.
//
// The page is not always on the site. The Android app serves its own copy
// from 127.0.0.1, with no flasher folder next to it, and a developer may
// serve it from localhost; neither is an address GLYPH can download from.
// Off the site, firmware therefore comes from the site's full address.
// The site (GitHub Pages, tools/build-site.js) holds the flasher and the
// published firmware; GLYPH checks a download by its SHA-256, not by the host.
const SITE_ROOT   = 'https://mqr1oo.github.io/GLYPH_/';
function siteUrl(path) { return SITE_ROOT + path; }
const FW_APP_URL  = siteUrl('flasher/firmware.app.bin');   // Wi-Fi, ~1,4 MB
const FW_META_URL = siteUrl('flasher/firmware.json');
const FLASHER_URL = siteUrl('flasher/');
// The flasher needs a computer, so the hint shows an address worth typing.
const FLASHER_LINK = '<a href="' + FLASHER_URL + '" target="_blank" rel="noopener">'
                   + FLASHER_URL.replace(/^https:\/\//, '') + '</a>';

// A request with no answer must not hang a button: with one bar of signal a
// fetch can wait for minutes before it fails.
async function fetchWithin(url, opts, ms) {
    const ctl = new AbortController();
    const timer = setTimeout(() => ctl.abort(), ms);
    try {
        return await fetch(url, Object.assign({}, opts, { signal: ctl.signal }));
    } finally {
        clearTimeout(timer);
    }
}

let deviceVersion = null;    // ce ruleaza aparatul acum
let siteFirmware  = null;    // ce e publicat pe site
// Why siteFirmware is null: 'offline' (no answer at all) or 'missing' (the
// site answered without a usable firmware.json).
let siteFirmwareErr = null;
let siteFirmwareLoading = null;

// =====================================================================
// FIRMWARE PREA VECHI PENTRU CE CERE APLICATIA
//
// Trimiterea rutelor pe card si actualizarea prin Bluetooth sunt comenzi
// adaugate in firmware. Un aparat pe o compilare mai veche pur si simplu
// nu le cunoaste: nu raspunde nimic, iar aplicatia ramanea cu o bara de
// progres care nu inainta. De vina nu e telefonul.
//
// Se recunoaste dupa CMD_STATE: firmware-ul nou raspunde intotdeauna cu
// SYS_VER. Daca in cateva secunde nu vine nimic, aparatul e pe o compilare
// dinainte de aceste comenzi, si o spunem pe fata, o singura data.
// =====================================================================

let deviceLegacy = false;
let legacyProbe  = null;
let sawDeviceReply = false;   // at least one SYS_ line arrived

// =====================================================================
// LINK DROPPED, OR DID THE DEVICE RESTART?
//
// From the phone both look the same. The device reports its uptime; if,
// after allowing for the time that passed, it is SMALLER than before, the
// device booted again in between. Every reboot drops the link, so the
// comparison has to survive reconnects - it is anchored to the clock.
// =====================================================================
let lastUptimeSec = null;
let lastUptimeAt  = 0;
let lastRebootAt  = 0;

function noteUptime(sec) {
    if (isNaN(sec)) return;
    const now = Date.now();
    if (lastUptimeSec !== null) {
        const expected = lastUptimeSec + (now - lastUptimeAt) / 1000;
        if (sec + 15 < expected) {
            lastRebootAt = now;
            logEvent('link', 'device restarted');
            if (ota && (ota.expectReboot || ota.linkLost)) {
                // The update did that; otaOnVersion() reports the result.
            } else if (up || dl) {
                showAlert('GLYPH restarted',
                    'The device rebooted while a transfer was running, so the transfer '
                  + 'could not finish. That is not a Bluetooth problem: the firmware or '
                  + 'the power reset. A battery too low to hold up under the radio, or '
                  + 'a loose battery connector, are the usual causes.');
            } else {
                showToast('GLYPH restarted since it was last connected');
            }
        }
    }
    lastUptimeSec = sec;
    lastUptimeAt  = now;
}

const LEGACY_HTML =
    'The GLYPH you are connected to is running a firmware build made before '
  + 'these features existed, so it does not understand the commands the app '
  + 'is sending. Nothing is broken — the device simply cannot do it yet.'
  + '<br><br><b>It needs a cable once.</b> On a computer open ' + FLASHER_LINK + ', '
  + 'connect GLYPH over USB and write <code>firmware.bin</code>. From then on '
  + 'routes and updates work without it.';

// New firmware always answers CMD_STATE with SYS_VER. One answer can still
// be lost in a busy moment, so before concluding "old firmware" the app
// asks a second time.
function armLegacyProbe() {
    clearTimeout(legacyProbe);
    deviceLegacy = false;
    sawDeviceReply = false;
    let retried = false;
    const check = () => {
        if (!isConnected || deviceVersion !== null) return;
        // Total silence proves nothing: the device may not have spoken yet.
        if (!sawDeviceReply) return;
        if (!retried) {
            retried = true;
            sendCmd('CMD_STATE', { quiet: true });
            legacyProbe = setTimeout(check, 4000);
            return;
        }
        deviceLegacy = true;
        renderFirmwareState();
        showAlert('This GLYPH needs a cable, once', LEGACY_HTML);
    };
    legacyProbe = setTimeout(check, 6000);
}

function noteDeviceAnswered() {
    clearTimeout(legacyProbe);
    deviceLegacy = false;
}

function noteDeviceSpoke() { sawDeviceReply = true; }

function legacyBlocked(what) {
    if (!deviceLegacy) return false;
    showAlert(what + ' needs newer firmware', LEGACY_HTML);
    return true;
}

// Versiunile sunt de forma ZZ.LL.AA - o data, nu un numar de versiune.
// Comparate ca text, "09.01.27" ar iesi mai mica decat "10.08.26", ceea ce
// e pe dos. Le transformam in an-luna-zi si comparam ca numere.
// DD.MM.YY, with .N for a later build on the same day (03.10.26.2 comes
// after 03.10.26).
function versionKey(v) {
    const m = String(v || '').trim().match(/^(\d{1,2})\.(\d{1,2})\.(\d{2,4})(?:\.(\d{1,2}))?$/);
    if (!m) return null;
    let year = parseInt(m[3], 10);
    if (year < 100) year += 2000;
    const build = m[4] ? parseInt(m[4], 10) : 1;
    return (year * 10000 + parseInt(m[2], 10) * 100 + parseInt(m[1], 10)) * 100 + build;
}

// -1 aparatul e mai vechi, 0 la fel, 1 aparatul e mai nou, null necomparabile
function compareVersions(devVer, siteVer) {
    const a = versionKey(devVer), b = versionKey(siteVer);
    if (a === null || b === null) return null;
    return a < b ? -1 : (a > b ? 1 : 0);
}

function validRelease(meta) {
    return !!meta && versionKey(meta.version) !== null && Number.isSafeInteger(meta.app_size)
        && meta.app_size > 65536 && /^[0-9a-f]{64}$/i.test(meta.app_sha256 || '');
}

function loadSiteFirmwareInfo() {
    if (siteFirmwareLoading) return siteFirmwareLoading;
    siteFirmwareLoading = (async () => {
        const urls = [FW_META_URL, 'https://glyph.cinevacuceva256.workers.dev/flasher/firmware.json'];
        let reason = 'offline';
        const releases = await Promise.all(urls.map(async address=>{
            try {
                const r = await fetchWithin(address+'?check='+Date.now(), { cache: 'no-store' }, 6500);
                if (r.ok) {
                    const meta=await r.json();
                    if(validRelease(meta)) return meta;
                }
                reason='missing';
            } catch (_) { /* the other official endpoint can still respond */ }
            return null;
        }));
        siteFirmware=releases.filter(Boolean).sort((a,b)=>versionKey(b.version)-versionKey(a.version))[0] || null;
        siteFirmwareErr=siteFirmware ? null : reason;
    })().finally(() => { siteFirmwareLoading = null; renderFirmwareState(); });
    renderFirmwareState();
    return siteFirmwareLoading;
}
// Opened with no signal, the check runs again once there is one.
window.addEventListener('online', () => { if (!siteFirmware) loadSiteFirmwareInfo(); });

function renderFirmwareState() {
    const box = document.getElementById('fw-state');
    const btn = document.getElementById('btn-fw-site');
    if (!box) return;

    const dev = deviceVersion || '--';

    if (!siteFirmware) {
        // Deschis de pe disc, sau site fara firmware.json: nu inventam nimic.
        box.className = 'fw-state' + (deviceLegacy || otaSlotOk === false ? ' behind' : '');
        box.innerHTML = '<div class="fw-line"><span>On the device</span><b>' + escapeHtml(dev) + '</b></div>'
            + '<div class="fw-note">' + (deviceLegacy
                ? 'The device did not report a version, so it is on a build older '
                  + 'than these features. Flash it once over USB; after that it can '
                  + 'update itself.'
                : otaSlotOk === false
                ? 'This device has a single application partition and cannot update '
                  + 'itself. Flash once over USB with the two-slot table.'
                : siteFirmwareLoading
                ? 'Checking the version published on the site&hellip;'
                : siteFirmwareErr === 'offline'
                ? 'No internet, so the published version cannot be checked. Updates '
                  + 'need a connection; everything else works without one.'
                : 'Could not read the version published on the site, so there is '
                  + 'nothing to compare against.') + '</div>';
        // With no signal the button stays usable: tapping it asks again.
        if (btn) btn.disabled = !isConnected || !!siteFirmwareLoading;
        return;
    }

    if (btn) btn.disabled = (!isConnected || !!siteFirmwareLoading || otaSlotOk === false);
    const cmp = compareVersions(deviceVersion, siteFirmware.version);
    let cls = '', note = '';

    if (otaUnsupported()) {
        cls = 'behind';
        note = 'Missing update status. Retry once, then use USB-C if needed.';
    } else if (deviceLegacy) {
        cls = 'behind';
        note = 'The device did not answer with a version, so it is on a build '
             + 'older than these features. It has to be flashed once over USB '
             + 'before it can update itself.';
    } else if (otaSlotOk === false) {
        cls = 'behind';
        note = 'This device has a single application partition, so it cannot '
             + 'update itself at all — there is nowhere to write except over '
             + 'the running firmware. Flash once over USB with the two-slot '
             + 'table (Arduino/partitions.csv) to fix it for good.';
    } else if (!deviceVersion) {
        note = 'Connect to GLYPH to compare with what it is running.';
    } else if (cmp === -1) {
        cls = 'behind';
        note = 'Update available · Use 2.4 GHz Wi-Fi.';
    } else if (cmp === 0) {
        cls = 'ok';
        note = 'The device is up to date.';
    } else if (cmp === 1) {
        cls = 'ahead';
        note = 'GLYPH is newer than the published version. Nothing to do.';
    } else {
        note = 'Versions cannot be compared (unexpected format).';
    }

    box.className = 'fw-state ' + cls;
    box.innerHTML =
        '<div class="fw-line"><span>On the device</span><b>' + escapeHtml(dev) + '</b></div>'
      + '<div class="fw-line"><span>On the site</span><b>' + escapeHtml(siteFirmware.version || '--')
      + (siteFirmware.built ? ' <em>' + escapeHtml(siteFirmware.built) + '</em>' : '') + '</b></div>'
      + '<div class="fw-note">' + note + '</div>';
}

// Verifica din telefon ca fisierul chiar exista si are marimea anuntata,
// INAINTE sa trimitem aparatul dupa el. Un cap de cerere costa nimic; un
// aparat care intra in retea, sterge partitia si abia apoi descopera un 404
// costa un minut si o repornire degeaba.
async function checkPublishedImage(meta) {
    if (!validRelease(meta)) return {ok:false,why:'Check for updates again.'};
    const sha = meta.app_sha256.toLowerCase();
    const hashed = siteUrl(sha.slice(0,12)+'.bin');
    const mirror = 'https://glyph.cinevacuceva256.workers.dev/'+sha.slice(0,12)+'.bin';
    const hosts = retryImageUrl === hashed ? [mirror, hashed] : [hashed, mirror];
    for (const url of [...hosts, FW_APP_URL]) {
        try {
            const r = await fetchWithin(url, {method:'HEAD',cache:'no-store'},6000);
            if(!r.ok || (r.headers.get('content-type')||'').includes('text/html')) continue;
            const size = Number(r.headers.get('content-length'));
            // Cross-origin HEAD can hide content encoding. Only compare known raw sizes.
            if (size && r.headers.get('content-encoding')==='identity' && size!==meta.app_size) continue;
            return {ok:true,url,len:meta.app_size,sha,version:meta.version};
        } catch (_) { /* try the next published address */ }
    }
    return {ok:false,why:'The file is unavailable. Try again shortly or use the USB-C installer.'};
}

let checkingImage = false;
async function updateFromSite() {
    if (!isConnected) { showToast('Connect to GLYPH first', 'warning'); return; }
    if (legacyBlocked('Updating')) return;
    if (!otaCapsKnown || otaUnsupported()) {
        sendCmd('CMD_STATE', {quiet:true});
        showToast('Checking device support · retry in a few seconds', 'warning');
        return;
    }
    if (otaSlotBlocked() || checkingImage || ota || usbFlashing) return;
    checkingImage=true;
    const link=txChar, protocol=otaProto;
    let chk;
    try {
        closeWifiForm();
        pendingFirmware=null;
        showToast('Checking the published build…');
        await loadSiteFirmwareInfo();
        if (!siteFirmware) {
            showAlert('Cannot check firmware', 'Check your internet connection and retry. The Android app also supports offline installation over USB-C.');
            return;
        }
        chk=await checkPublishedImage(siteFirmware);
    } finally { checkingImage=false; }
    if (!isConnected || link!==txChar || protocol!==otaProto || !otaSlotOk || ota || usbFlashing) return;
    if (!chk.ok) { showAlert('Cannot download',chk.why); return; }
    if (otaSlotBytes && chk.len && chk.len > otaSlotBytes) {
        showAlert('Too big for the slot',
            'The published image is ' + Math.round(chk.len / 1024) + ' KB but the '
          + 'spare partition is only ' + Math.round(otaSlotBytes / 1024) + ' KB.');
        return;
    }
    pendingFirmware = {...chk, link, protocol};

    const cmp = compareVersions(deviceVersion, chk.version);
    if (cmp === 0) {
        showConfirm('Already on this build',
            'GLYPH is running <b>' + escapeHtml(chk.version) + '</b>, the same '
          + 'version published here. Send it again anyway?', openWifiForm);
        return;
    }
    if (cmp === 1) {
        showConfirm('This would go backwards',
            'GLYPH is running <b>' + escapeHtml(deviceVersion) + '</b>, which is NEWER '
          + 'than the <b>' + escapeHtml(chk.version) + '</b> published here. '
          + 'Sending it would move the device back.<br><br>Continue?', openWifiForm);
        return;
    }

    showConfirm('Update over Wi-Fi',
        'GLYPH will join a Wi-Fi network, download version <b>'
      + escapeHtml(chk.version) + '</b> ('
      + Math.round((chk.len || 0) / 1024) + ' KiB) and restart.'
      + '<br><br>Update while idle. Allow a few minutes, then reconnect to check the version.', openWifiForm);
}

// =====================================================================
// FILLING THE GAP AFTER A RECONNECT
//
// While the link is down the phone records nothing, so its copy of the
// track has a hole that would be drawn as a straight line across it. The
// device kept writing to its card the whole time, so its file is complete.
// On reconnect the phone fetches that file and adopts it as the session.
// =====================================================================

let recordingFile = null;    // name of the file the device is writing
let gapFillPending = false;

function noteRecordingFile(name) {
    recordingFile = name && name.length ? name : null;
    if (gapFillPending) { gapFillPending = false; fillTrackGap(); }
}

// Called after the link comes back while a session is still open.
function requestGapFill() {
    if (!activeSession) return;
    // Ask for the file name first; the fetch starts when the answer lands.
    gapFillPending = true;
    sendCmd('CMD_STATE');
    setTimeout(() => {
        if (gapFillPending) {
            gapFillPending = false;
            showToast('Could not ask the device for the missing part', 'warning');
        }
    }, 9000);
}

function fillTrackGap() {
    if (!activeSession || !recordingFile) return;
    if (dl) return;                       // a download is already running
    showToast('Fetching the part recorded while offline…');
    dl = { name: recordingFile, action: 'gapfill', chunks: [], total: 0, got: 0 };
    document.getElementById('dl-bar').classList.remove('hidden');
    document.getElementById('dl-name').innerText = recordingFile;
    document.getElementById('dl-fill').style.width = '0%';
    sendCmd('CMD_GET:' + recordingFile);
}

// The device's file is the authoritative track: it has no hole. Timestamps
// are not in the KML, so they are spread evenly between the session start
// and now, which is enough for distance and for drawing.
// Every point of a KML file as [lat, lon], the empty and impossible ones left out.
function kmlLatLons(kmlText) {
    const pts = [];
    const doc = new DOMParser().parseFromString(kmlText, 'text/xml');
    const nodes = doc.getElementsByTagName('coordinates');
    for (const node of nodes) {
        let first = true;
        for (const tok of (node.textContent || '').trim().split(/\s+/)) {
            const p = tok.split(',');
            if (p.length < 2) continue;
            const lon = parseFloat(p[0]), lat = parseFloat(p[1]);
            if (isNaN(lat) || isNaN(lon) || (lat === 0 && lon === 0)) continue;
            if (Math.abs(lat) > 90 || Math.abs(lon) > 180) continue;
            const point = [lat,lon];
            if (first && pts.length) point[3] = true;
            pts.push(point);
            first = false;
        }
    }
    return pts;
}

function adoptDeviceTrack(kmlText) {
    const pts = kmlLatLons(kmlText);
    if (pts.length < 2) { showToast('The device track was empty', 'warning'); return; }

    const before = activeSession.points.length;
    const t0 = activeSession.startedAt, span = Math.max(1, Date.now() - t0);
    activeSession.points = pts.map((p, i) =>
        [p[0], p[1], t0 + Math.round(span * i / (pts.length - 1)), !!p[3]]);

    // Redraw from scratch: the live line still has the straight jump in it.
    clearLiveTrack();
    for (const p of activeSession.points) addLiveTrackPoint(p[0], p[1],p[3]);
    dbPut('sessions', activeSession).catch(() => {});
    renderRecBanner();

    showToast('Track completed from the device — '
              + before + ' points became ' + pts.length, 'success');
    logEvent('gapfill', before + ' -> ' + pts.length);
}

// =====================================================================
// PORNIRE
// =====================================================================
(function initGlyphExtras() {
    // Comenzile catre aparat pleaca stinse: fara legatura n-au ce sa faca.
    setControlsEnabled(false);
    renderSecureBadge();
    recoverSessions().then(renderSessions).catch(() => {});
    // Cronometrul din banda de inregistrare: minutele trec si fara pozitii noi.
    setInterval(renderRecBanner, 30000);
    renderQuickBar();
    renderRange();
    renderBattPill(null);
    loadSiteFirmwareInfo();
    restoreChat().catch(() => {});
    maybeShowGuide();
    setTimeout(() => askNotifyAfterLaunch(0), 4000);
})();


// =====================================================================
// NOTIFICATIONS
//
// One switch turns them on and asks the browser at that moment, three more
// choose what is worth a notification. They go through the service worker:
// Android Chrome refuses `new Notification()` outright, which is why the old
// code showed nothing there. Inside the GLYPH app from the store the native
// side posts them instead (window.GlyphNative).
// =====================================================================

const NOTIFY_KEY = 'glyph_notify_v1';
let notifyPrefs = { on: false, msg: true, alert: true, done: true, asked: false };

function loadNotifyPrefs() {
    try { Object.assign(notifyPrefs, JSON.parse(localStorage.getItem(NOTIFY_KEY) || '{}')); } catch (e) {}
    const blocked = !window.GlyphNative && 'Notification' in window && Notification.permission === 'denied';
    if (blocked) notifyPrefs.on = false;
    if (!window.GlyphNative && 'Notification' in window && Notification.permission === 'granted' && !notifyPrefs.asked) {
        notifyPrefs.on = true;      // allowed before this switch existed
    }
    const set = (id, v) => { const el = document.getElementById(id); if (el) el.checked = !!v; };
    set('ntf-on', notifyPrefs.on);
    set('ntf-msg', notifyPrefs.msg);
    set('ntf-alert', notifyPrefs.alert);
    set('ntf-done', notifyPrefs.done);
    // The three choices matter only once notifications are on, as on an iPhone.
    document.querySelectorAll('.ntf-sub').forEach(r => r.classList.toggle('hidden', !notifyPrefs.on));
    const foot = document.getElementById('ntf-foot');
    if (foot) {
        foot.innerText = blocked
            ? 'Notifications are blocked for this site. Allow them in the browser\'s site settings, then switch this on.'
            : (!window.GlyphNative && !('Notification' in window))
              ? 'This browser cannot show notifications. Install the app, or use Chrome.'
              : 'Alerts arrive while the app is in the background and GLYPH is connected.';
    }
}

function storeNotifyPrefs() {
    try { localStorage.setItem(NOTIFY_KEY, JSON.stringify(notifyPrefs)); } catch (e) {}
}

function saveNotifyPrefs() {
    notifyPrefs.msg = document.getElementById('ntf-msg').checked;
    notifyPrefs.alert = document.getElementById('ntf-alert').checked;
    notifyPrefs.done = document.getElementById('ntf-done').checked;
    storeNotifyPrefs();
}

async function setNotifyEnabled(on) {
    notifyPrefs.asked = true;
    if (on && !window.GlyphNative) {
        if (!('Notification' in window)) {
            showAlert('Not available', 'This browser cannot show notifications. Install GLYPH as an app, or open it in Chrome.');
            on = false;
        } else if (Notification.permission !== 'granted') {
            let p = 'default';
            try { p = await Notification.requestPermission(); } catch (e) {}
            if (p !== 'granted') {
                showToast('Notifications are blocked in the browser', 'warning');
                on = false;
            }
        }
    }
    if (on && window.GlyphNative && window.GlyphNative.requestNotify) {
        try { on = await window.GlyphNative.requestNotify(); } catch (e) { on = false; }
    }
    notifyPrefs.on = on;
    storeNotifyPrefs();
    loadNotifyPrefs();
    if (on) showToast('Notifications on', 'success');
}

// Asked once, at the first connection, which is a tap and the moment they
// start to matter.
function maybeAskNotifyOnConnect() {
    if (notifyPrefs.asked) return;
    if (window.GlyphNative) { setNotifyEnabled(true); return; }
    if (!('Notification' in window) || Notification.permission === 'denied') return;
    setNotifyEnabled(true);
}

// In the app, asked once a few seconds after it opens, when nothing else is
// on screen (the welcome, the guide, a dialog). Later: Control > Advanced.
function anyOverlayOpen() {
    if (document.querySelector('#custom-modal.show, [role="dialog"][aria-hidden="false"]')) return true;
    const coach = document.querySelector('#coach.show');
    return !!coach;

}

function askNotifyAfterLaunch(tries) {
    if (!window.GlyphNative || notifyPrefs.asked) return;
    if (anyOverlayOpen()) {
        if (tries < 40) setTimeout(() => askNotifyAfterLaunch(tries + 1), 3000);
        return;
    }
    showConfirm('Allow notifications?',
        'GLYPH can tell you about new messages, an SOS and a low battery while the app is in the '
      + 'background. You can change this later in Control &rarr; Advanced.',
        () => setNotifyEnabled(true));
    // "Cancel" is an answer too: it is not asked again.
    notifyPrefs.asked = true;
    storeNotifyPrefs();
}

// Control > Advanced: notifications, range check and diagnostics, out of the way.
function toggleAdvanced(open) {
    const body = document.getElementById('advanced-body');
    const btn = document.getElementById('btn-advanced');
    if (!body || !btn) return;
    const show = typeof open === 'boolean' ? open : body.classList.contains('hidden');
    body.classList.toggle('hidden', !show);
    btn.setAttribute('aria-expanded', show ? 'true' : 'false');
    btn.classList.toggle('open', show);
    if (show) setTimeout(() => body.scrollIntoView({ block: 'start', behavior: 'smooth' }), 50);
}

// kind: 'msg' | 'alert' | 'done'. Shown only when the app is not in view,
// unless evenIfVisible (an SOS).
function notify(kind, title, body, opts) {
    opts = opts || {};
    if (!notifyPrefs.on || !notifyPrefs[kind]) return;
    const inView = document.visibilityState === 'visible' && (!document.hasFocus || document.hasFocus());
    if (inView && !opts.evenIfVisible) return;

    const tag = opts.tag || ('glyph-' + kind);
    if (window.GlyphNative && window.GlyphNative.notify) {
        try { window.GlyphNative.notify(title, body, kind, tag, opts.tab || null); } catch (e) {}
        return;
    }
    if (!('Notification' in window) || Notification.permission !== 'granted') return;
    const options = {
        body, tag, renotify: true,
        icon: 'icon-192.png', badge: 'icon-192.png',
        vibrate: kind === 'alert' ? [300, 120, 300, 120, 300] : [120, 60, 120],
        requireInteraction: !!opts.urgent,
        data: { tab: opts.tab || null }
    };
    const fallback = () => { try { new Notification(title, options); } catch (e) {} };
    if (!('serviceWorker' in navigator)) { fallback(); return; }
    navigator.serviceWorker.getRegistration()
        .then(reg => { if (reg) reg.showNotification(title, options); else fallback(); })
        .catch(fallback);
}

// Tapping a notification opens the screen it is about.
if ('serviceWorker' in navigator) {
    navigator.serviceWorker.addEventListener('message', (e) => {
        if (e.data && e.data.type === 'open-tab' && e.data.tab) switchTab(e.data.tab);
    });
}

loadNotifyPrefs();
