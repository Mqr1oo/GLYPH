// glyph-safety.js - the safety timer and the medical card. Loaded after
// glyph.js. Firmware 01.01.27.4 and later ("safe" in SYS_CAPS,
// Arduino/glyph_safety.ino). GLYPH keeps the time, with the phone away too:
//   CMD_SAFE:<minutes>, CMD_SAFEOK, CMD_SAFE?  -> SYS_SAFE:<phase>|<seconds left>

let safePhase = 0, safeEnds = 0;            // 0 off, 1 running, 2 asking, 3 SOS sent
let safeWarned = false;

function safetyLine(val) {
    if (val.startsWith('SYS_MED')) return medLine(val);
    if (!val.startsWith('SYS_SAFE:')) return false;
    const [phase, left] = val.substring(9).split('|').map(Number), before = safePhase;
    safePhase = phase;
    safeEnds = Date.now() + left * 1000;
    if (phase !== 1 || left > 600) safeWarned = false;
    if (phase === 2 && before !== 2) {
        notify('alert', 'Are you OK?', 'Answer in 3 minutes, or GLYPH sends an SOS', { tag: 'glyph-safe', tab: 'tab-status', urgent: true, evenIfVisible: true });
    }
    if (phase === 3) showToast('Timer expired · Check SOS on GLYPH', 'error');
    if (safePhase === 2 && before !== 2) {
        fieldEl('check-detail').textContent = 'No reply triggers radio SOS.';
        closeExercises();
        fieldEl('check-in').showModal();
    } else if (safePhase !== 2) fieldEl('check-in').close();
    renderSafety();
    return true;
}

function safetyCaps() {
    const safe = deviceCaps.has('safe'), med = deviceCaps.has('med');
    document.getElementById('card-safety').classList.toggle('hidden', !safe);
    document.getElementById('card-medical').classList.toggle('hidden', !med);
    if (safe) setTimeout(() => sendCmd('CMD_SAFE?', { quiet: true }), 1400);
    if (med) setTimeout(() => sendCmd('CMD_MED?', { quiet: true }), 1800);
}

function renderSafety() {
    const left = Math.max(0, safeEnds - Date.now()), m = Math.ceil(left / 60000);
    const box = document.getElementById('card-safety');
    box.classList.toggle('asking', safePhase === 2);
    document.getElementById('safe-off').classList.toggle('hidden', safePhase === 1 || safePhase === 2);
    document.getElementById('safe-on').classList.toggle('hidden', safePhase !== 1 && safePhase !== 2);
    if (safePhase === 1) {
        document.getElementById('safe-big').textContent = m >= 60 ? Math.floor(m / 60) + ' h ' + (m % 60) + ' min' : m + ' min';
        document.getElementById('safe-sub').textContent = 'GLYPH asks if you are OK at '
            + new Date(safeEnds).toLocaleTimeString([], { hour: '2-digit', minute: '2-digit' });
        if (left < 600000 && left > 0 && !safeWarned) {
            safeWarned = true;
            notify('alert', 'Safety timer', '10 minutes left. Back already? Stop it in the app', { tag: 'glyph-safe', tab: 'tab-status' });
        }
    } else if (safePhase === 2) {
        const s = Math.ceil(left / 1000);
        document.getElementById('safe-big').textContent = 'Are you OK?';
        document.getElementById('safe-sub').textContent = 'SOS in ' + Math.floor(s / 60) + ':' + String(s % 60).padStart(2, '0');
    }
    fieldEl('check-left').textContent = left ? fieldEl('safe-sub').textContent : 'Check GLYPH now';
    document.getElementById('btn-safe-more').classList.toggle('hidden', safePhase === 2);
    document.getElementById('btn-safe-ok').textContent = safePhase === 2 ? 'I am OK' : 'I am back';
}

function startSafety(minutes) { sendCmd('CMD_SAFE:' + minutes); }
function moreSafety() { sendCmd('CMD_SAFE:' + (Math.ceil((safeEnds - Date.now()) / 60000) + 30)); }
function stopSafety() { sendCmd(safePhase === 2 ? 'CMD_SAFEOK' : 'CMD_SAFE:0'); }

setInterval(() => { if (safePhase === 1 || safePhase === 2) renderSafety(); }, 1000);

// ------------------------------------------------------------ medical card
const medSaved = ['', '', '', '', ''];          // as GLYPH has them

let medIdleTimer;
function changeMedIdle(box) {
    const gps=box.id==='med-gps';
    const on=box.checked;
    const mode=gps ? (on?2:1) : Number(on);
    box.checked=!on;
    const set=async()=>{
        if (!isConnected || !deviceCaps.has('med')) return;
        if(gps && (!document.getElementById('med-idle').checked ||
            document.getElementById('med-gps-row').classList.contains('hidden'))) return;
        box.disabled=true;
        clearTimeout(medIdleTimer);
        medIdleTimer=setTimeout(()=>{
            box.disabled=false;
            showToast('Check the standby setting on GLYPH','warning');
        },5000);
        if (!await sendCmd('CMD_MEDIDLE:'+mode)) {
            clearTimeout(medIdleTimer); box.disabled=false;
        }
    };
    if(gps && on) showConfirm('Show last GPS in standby?', 'Anyone near GLYPH can read your medical card, last reliable position and UTC time. The position may be old. Low-battery GPS is a separate setting.',set,'Include GPS');
    else if(on) showConfirm('Show medical card in standby?', 'Anyone nearby can read the saved card while GLYPH is asleep.',set,'Show card');
    else set();
}
function medLine(val) {
    if (/^SYS_MEDGPS:[01]$/.test(val)) {
        const gps=document.getElementById('med-gps');
        gps.dataset.supported='1';
        gps.disabled=false;
        gps.checked=val.endsWith(':1');
        document.getElementById('med-gps-row').classList.toggle('hidden',!document.getElementById('med-idle').checked);
        return true;
    }
    if (/^SYS_MEDIDLE:[01]$/.test(val)) {
        const box=document.getElementById('med-idle');
        clearTimeout(medIdleTimer); box.disabled=false;
        box.checked=val.endsWith(':1');
        const gps=document.getElementById('med-gps');
        gps.disabled=false;
        if(!box.checked) gps.checked=false;
        document.getElementById('med-gps-row').classList.toggle('hidden',!box.checked || !gps.dataset.supported);
        document.getElementById('med-idle-row').classList.remove('hidden');
        return true;
    }
    if (val.startsWith('SYS_MED:')) {
        const f = +val[8], input = document.getElementById('med-' + f);
        medSaved[f] = val.substring(10);
        if (input && document.activeElement !== input) input.value = medSaved[f];
        medSummary();
    }
    return true;
}

function medSummary() {
    const filled = medSaved.some(Boolean);
    document.getElementById('med-title').textContent = filled ? (medSaved[0] || 'Medical card') + (medSaved[1] ? ' · ' + medSaved[1] : '') : 'Fill it in';
    document.getElementById('med-summary').textContent = filled ? 'saved on GLYPH, tap to change it' : 'shown on GLYPH when the battery runs out';
}

// Closed it is one row; what was not saved goes back to what GLYPH has.
function openMedical(open) {
    document.getElementById('med-closed').classList.toggle('hidden', open);
    document.getElementById('med-open').classList.toggle('hidden', !open);
    document.getElementById('med-foot').classList.toggle('hidden', !open);
    if (!open) medSaved.forEach((v, f) => { document.getElementById('med-' + f).value = v; });
}

async function saveMedical() {
    const btn = document.getElementById('btn-med-save');
    btn.disabled = true;
    try {
        if (document.activeElement) document.activeElement.blur();
        for (let f = 0; f < 5; f++) {
            const text = document.getElementById('med-' + f).value.replace(/[\r\n|]+/g, ' ').trim();
            if (!await sendCmd('CMD_MED:' + f + ':' + text)) { showToast('Not saved: GLYPH did not get it', 'error'); return; }
            medSaved[f] = text;
        }
        medSummary();
        openMedical(false);
        sendCmd('CMD_MEDSHOW', { quiet: true });
        showToast('Saved. GLYPH is showing it now', 'success');
    } finally { btn.disabled = false; }
}
