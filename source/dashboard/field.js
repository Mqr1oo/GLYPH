// Field tools are local. Only a deliberately marked base persists across restarts.
const fieldEl = id => document.getElementById(id);
let ackFix=null, ackLayer=null, routeAudit='';
let boardHeading=null;
let pendingNav = null, lastReading = null, basePoint = null, sosWait;
try {
    const b = JSON.parse(localStorage.getItem('glyph.base'));
    if (b && Number.isFinite(b.lat) && Number.isFinite(b.lng) && Math.abs(b.lat)<=90 && Math.abs(b.lng)<=180 && Number.isFinite(b.at)) basePoint = b;
} catch {}
const coords = p => p.lat.toFixed(5) + ', ' + p.lng.toFixed(5);
const stamp = p => new Date(p.at).toLocaleString();
function recentFix() {
    return isConnected && lastDeviceFix && lastReading && Date.now() >= lastReading.at && Date.now()-lastReading.at < 30000;
}
function updateField() {
    const fresh = recentFix();
    fieldEl('mesh-band').textContent = isConnected && deviceCaps.has('mt') ? 'Meshtastic · LongFast' : 'Meshtastic';
    fieldEl('mesh-peers').textContent = people.size ? 'People ('+people.size+')' : 'People';
    const magnetic=isConnected && boardHeading && Date.now()>=boardHeading.at && Date.now()-boardHeading.at<3500;
    const course = magnetic ? boardHeading.deg : fresh && Date.now()-lastReading.at < 12000 ? lastReading.course : -1;
    const validCourse = Number.isFinite(course) && course >= 0 && course < 360;
    fieldEl('course-needle').classList.toggle('hidden', !validCourse);
    fieldEl('course-needle').setAttribute('transform', 'rotate('+(validCourse ? course : 0)+' 50 50)');
    fieldEl('course-dial').classList.toggle('valid', validCourse);
    fieldEl('sky-row').classList.toggle('hidden', !fresh);
    if (fresh) {
        const altitude = altitudeLabel(lastReading);
        fieldEl('alt-read').classList.toggle('hidden', !altitude);
        fieldEl('sky-alt').textContent = altitude;
        fieldEl('sky-sun').textContent = daylight(lastReading);
    } else {
        fieldEl('val-sats').textContent = '–';
        if (isConnected) setFixText('searching', 'warn');
    }
    const nav = fieldEl('field-course');
    nav.classList.toggle('hidden',!magnetic && (!fresh || !Number.isFinite(lastReading.accuracy)));
    if (magnetic) nav.textContent='MAG / IMU · '+course+'° · GLYPH';
    else if (fresh && Number.isFinite(lastReading.accuracy)) {
        const hasCourse = validCourse && Number.isFinite(lastReading.speed);
        nav.textContent = 'GPS ~'+Math.ceil(lastReading.accuracy)+' m'+(hasCourse
            ? ' · '+Math.round(course)%360+'° · '+lastReading.speed.toFixed(1)+' km/h' : '');
    }
    if (!fresh && lastDeviceFix) lastDeviceFix = null;
    if (!fresh && deviceMarker) { deviceMarker.remove(); deviceMarker=null; }
    if (!fresh && baseLine) baseLine.remove();
    const home = fieldEl('tab-status');
    home.classList.toggle('without-device', !isConnected);
    home.classList.toggle('gps-live', !!fresh);
    fieldEl('field-state').textContent = fresh ? 'Live GPS' : isConnected ? 'Acquiring signal' : 'Bluetooth';
    fieldEl('field-connect').classList.toggle('hidden', isConnected);
    fieldEl('field-fix').textContent = fresh ? coords(lastReading) : isConnected ? 'Waiting for GPS' : 'Connect your GLYPH';
    fieldEl('field-age').textContent = fresh ? 'Updated '+Math.floor((Date.now()-lastReading.at)/1000)+' s ago' :
        lastReading ? 'Last known · '+coords(lastReading)+' · '+stamp(lastReading) : isConnected ? 'Move to open sky' : 'Use GPS and radio without mobile data.';
    fieldEl('file-base').disabled = fieldEl('btn-copy-pos').disabled = fieldEl('mark-base').disabled = !fresh;
    fieldEl('mark-base').textContent = basePoint ? 'Reset base' : 'Set base';
    fieldEl('base-panel').classList.toggle('hidden', !basePoint);
    if (basePoint) {
        const w = fresh && personWhere({lat:basePoint.lat,lon:basePoint.lng});
        fieldEl('base-vector').textContent = !w ? 'Base · waiting for GPS' : w.km<.015 ? 'Within 15 m of base' :
            (w.km<1 ? Math.round(w.km*1000)+' m' : w.km.toFixed(2)+' km')+' to base · '+ Math.round(w.bearing)%360+'° true';
        fieldEl('base-note').textContent = coords(basePoint)+' · '+stamp(basePoint)+'\nStraight line only. Terrain and obstacles unknown.';
    }
    updateReturnButtons();
    updateReturn();
    if(fieldEl('help-sheet').open) previewHelp();
    if(ackFix && (Date.now()<ackFix.at || Date.now()-ackFix.at>=86400000)) removeAck();
    fieldEl('help-test').disabled=!!(sosState || sosWait || fieldEl('check-in').open);
    fieldEl('rescue-pos').textContent = lastReading ? (fresh ? 'GPS · ' : 'Last known · ')+coords(lastReading) : 'No GPS reading this session';
    fieldEl('rescue-age').textContent = lastReading ? 'Received '+stamp(lastReading) : 'Check the screen on GLYPH.';
    fieldEl('rescue-qr').disabled = fieldEl('rescue-copy').disabled = !lastReading;
    fieldEl('rescue-target').textContent = isConnected ? sosAudience() : '';
    fieldEl('rescue-send').disabled = !isConnected || !!sosState || !!sosWait;
    fieldEl('rescue-link').textContent = !isConnected ? 'Bluetooth disconnected. Use B + C on GLYPH.' : sosState ? 'SOS is active. See the SOS banner.' : sosWait ? 'Waiting for GLYPH…' : lastHealthState.includes('RADIO') ? 'Radio unavailable' : 'Radio delivery is not guaranteed.';
    fieldEl('rescue-med').classList.toggle('hidden',!deviceCaps.has('med'));
}
function openRescue() { updateField(); fieldEl('rescue').showModal(); }
function copyRescue() {
    updateField();
    if (lastReading) copyText(fieldEl('rescue-pos').textContent+' · '+fieldEl('rescue-age').textContent, 'Copied');
}
async function requestSOS() {
    if (!isConnected || sosWait || sosState) return openRescue();
    sosWait = setTimeout(() => {
        sosWait = null;
        showAlert('SOS unconfirmed', 'Check GLYPH now. If SOS is inactive, hold B + C on the device.');
    }, 6000);
    if (!await sendCmd('BC@') && sosWait) {
        clearTimeout(sosWait); sosWait = null;
        showAlert('Bluetooth failed', 'Check GLYPH. If SOS is inactive, hold B + C on the device.');
    }
}
function armTimer(m) {
    showConfirm('Start safety timer?', 'Check in after '+m+' minutes. If you miss the 3-minute warning, GLYPH sends an SOS, even without the phone.', () => startSafety(m), 'Start timer');
}
function markBase() {
    if (!recentFix()) return;
    const point = lastReading;
    showConfirm('Save base on this phone?', coords(point)+' stays here until cleared.'+(basePoint?' This replaces your previous base.':''), () => {
        try { localStorage.setItem('glyph.base', JSON.stringify(point)); basePoint = point; updateField(); drawBase(); }
        catch { showAlert('Base not saved','Phone storage unavailable.'); }
    },'Save base');
}
function clearBase() {
    showConfirm('Clear base?', 'Remove this point from the phone?', () => {
        localStorage.removeItem('glyph.base'); basePoint = null; updateField(); drawBase();
    },'Clear');
}
function showMedical() {
    switchTab('tab-control'); settingsArea('field');
    for(const group of document.querySelectorAll('#tab-control .foldable')){
        group.classList.toggle('folded',group.id!=='card-medical');
        group.querySelector('.settings-row').setAttribute('aria-expanded',String(group.id==='card-medical'));
    }
    openMedical(true); fieldEl('card-medical').scrollIntoView();
}
let settingsChoice='device';
function settingsArea(area) {
    settingsChoice=area;
    fieldEl('settings-search').value='';
    findSettings();
}
function findSettings() {
    const q = fieldEl('settings-search').value.trim().toLowerCase();
    fieldEl('tab-control').classList.toggle('searching', !!q);
    for (const button of fieldEl('settings-seg').children) {
        const active=!q && button.dataset.area===settingsChoice;
        button.classList.toggle('active',active);
        button.setAttribute('aria-pressed',String(active));
    }
    let matches = 0;
    for (const section of document.querySelectorAll('#tab-control section.group')) {
        const area = ['card-kit','card-medical','card-field','card-trip'].includes(section.id) ? 'field' :
            section.closest('#advanced-body') || ['card-app','card-more'].includes(section.id) ? 'app' : 'device';
        const hit = q ? section.id !== 'card-more' && section.textContent.toLowerCase().includes(q) : area===settingsChoice;
        section.classList.toggle('filtered', !hit);
        if (hit && !section.classList.contains('hidden')) matches++;
    }
    fieldEl('settings-empty').classList.toggle('hidden', !q || !!matches);
}

// The destination is separate from editable text, even for quick replies and map pins.
let directId = null, channelPending = null, channelTimeout, modeKnown = false;
function fieldBadge(el) {
    if (!directId && chatMode !== 2) return false;
    el.classList.add('on');
    el.textContent = directId ? 'PRIVATE' : 'GROUP';
    return true;
}
async function requestChannel(mode) {
    if (channelPending !== null) return;
    if (!isConnected) return showToast('Connect GLYPH first','warning');
    channelPending = mode;
    channelTimeout = setTimeout(() => {
        channelPending = null; modeKnown = false;
        showToast('Channel unconfirmed. Select it again.','warning');
    },5000);
    if (!await sendCmd(mode === 2 ? 'CMD_CHAT:2' : 'CMD_SEC:'+(mode ? 'ON':'OFF'))) {
        clearTimeout(channelTimeout); channelPending = null;
        showToast('Channel change failed','error');
    }
}
function confirmChannel(mode) {
    if (![0,1,2].includes(mode)) return;
    if (channelPending === mode) {
        directId = null; channelPending = null; clearTimeout(channelTimeout);
    }
    modeKnown = true;
    chatMode = mode;
    applySecureState(mode === 1);
    syncComposer();
}
function updateHumidity(t,rh) {
    // Magnus approximation for the device sensor, not a weather forecast.
    const a = 17.62, b = 243.12;
    const g = Math.log(rh/100)+a*t/(b+t);
    noteClimate(t,rh,t-b*g/(a-g));
    fieldEl('dew').textContent = rh > 0 && rh <= 100 && t >= -40 && t <= 60 ?
        (t-b*g/(a-g)<=2 ? 'Near dew · ' : 'Dew point ~')+(b*g/(a-g)).toFixed(1)+'°C' : 'relative';
}
const drafts = new Map();
let draftKey = 'public';
function destination() { return directId || (chatMode === 2 ? 'group' : isSecureMode ? 'team' : 'public'); }
function syncComposer() {
    const input = fieldEl('msg-input'), next = destination();
    if (draftKey !== next) {
        drafts.set(draftKey,input.value);
        input.value = drafts.get(next) || '';
        draftKey = next;
    }
    const p = people.get(directId);
    fieldEl('person-hint').textContent=directId && directId!=='inbox' ? (p?.name||directId)+' · '+(p?.key?'Key received':'Waiting for key') : 'Private · choose a node';
    fieldEl('group-bar').classList.toggle('hidden',!!directId || chatMode !== 2);
    for (const [id,active] of Object.entries({dm:!!directId,pub:next==='public',sec:next==='team',grp:next==='group'})) {
        const btn = fieldEl('sec-'+id);
        btn.classList.toggle('active',active);
        btn.classList.toggle('secure-on',active && id!=='pub');
        btn.setAttribute('aria-pressed',String(active));
    }
    fieldEl('btn-send-msg').classList.toggle('secure',next!=='public');
    const inbox = directId === 'inbox';
    input.disabled = inbox;
    fieldEl('btn-send-msg').disabled = inbox;
    fieldEl('open-quick').disabled=inbox;
    fieldEl('recipient-title').textContent=inbox?'Private inbox':directId?(p?.name||directId):next==='team'?'My team':next==='group'?(group?.name||'Group'):'Public';
    fieldEl('recipient-detail').textContent=inbox?'Choose a person':directId?'Private · '+directId+(p?.key?'':' · No key'):next==='team'?('GLYPH · '+currentTeam):next==='group'?'Meshtastic group':'Open channel';
    if (fieldEl('quick-sheet').open && fieldEl('quick-sheet').dataset.to!==next) fieldEl('quick-sheet').close();
    if (inbox) {
        input.placeholder='Select a node to reply';
    } else if (directId) {
        input.placeholder = 'Private message…';
    } else input.placeholder = next==='team' ? 'Message to your GLYPH team…' : next==='group' ? 'Message to '+(group?.name || 'group')+'…' : 'Public on Meshtastic…';
    renderSecureBadge();
    filterChat();
}
function openPeople(query='') {
    fieldEl('node-query').value = query;
    drawContacts(); fieldEl('people-dialog').showModal();
    if (deviceCaps.has('mt')) refreshNodes();
}
function refreshNodes() {
    if (deviceCaps.has('mt')) sendCmd('CMD_NODES', {quiet:true});
    else drawContacts();
}
function drawContacts() {
    const q = fieldEl('node-query').value.toLowerCase().trim(), box = fieldEl('contacts');
    box.replaceChildren();
    for (const p of [...people.values()].sort((a,b)=>b.at-a.at)) {
        if (![p.name,p.short,p.id].join(' ').toLowerCase().includes(q)) continue;
        const b = document.createElement('button');
        b.textContent = p.name+' · '+p.id;
        const sub = document.createElement('small');
        sub.textContent = (p.key?'Key received':'No key yet')+' · '+agoText(Date.now()-p.at);
        b.append(sub);
        b.onclick = () => { fieldEl('people-dialog').close(); startDirectMessage(p.id); };
        box.append(b);
    }
    if (!box.childElementCount) box.textContent = !isConnected ? 'Connect GLYPH over Bluetooth first.' : !deviceCaps.has('mt') ? 'Waiting for Meshtastic support from GLYPH.' : q ? 'No matching nodes.' : 'No nodes heard. Check band and LongFast on both radios.';
}
function startDirectMessage(id) {
    if (!people.has(id)) return openPeople(id);
    clearTimeout(channelTimeout); channelPending = null;
    directId = id; switchTab('tab-comms'); syncComposer();
    fieldEl('msg-input').focus();
}
function resetField() {
    clearTrail();
    closeExercises();
    boardHeading=null;
    clearTimeout(medIdleTimer);
    fieldEl('med-idle-row').classList.add('hidden');
    fieldEl('med-idle').checked=false;
    fieldEl('med-gps-row').classList.add('hidden');
    delete fieldEl('med-gps').dataset.supported;
    fieldEl('med-gps').checked=false;
    fieldState = null;
    clearTimeout(fieldPending?.timer);
    fieldPending = null;
    climateSamples.length = 0;
    fieldEl('card-field').classList.add('hidden');
    fieldEl('card-trip').classList.add('hidden');
    fieldEl('trip-summary').replaceChildren();
    delete fieldEl('trip-summary').dataset.alert;
    closePicker(); fieldEl('quick-sheet').close();
    clearClimate();
    updateReturnButtons();
    lastDeviceFix = null; pendingNav = null;
    if (fieldEl('check-in').open) {
        fieldEl('check-left').textContent='Bluetooth lost';
        fieldEl('check-detail').textContent='Respond on GLYPH now. The timer may still send SOS.';
    }
    if (deviceMarker) { deviceMarker.remove(); deviceMarker = null; }
    isSecureMode = false; renderSecureBadge();
    for (const [id,m] of Object.entries(peopleMarkers)) { m.remove(); delete peopleMarkers[id]; }
    clearTimeout(channelTimeout); channelPending = null; modeKnown = false;
    fieldEl('val-hum').textContent='--%'; fieldEl('val-temp').textContent='--°C';
    fieldEl('dew').textContent='relative'; fieldEl('val-trange').textContent='';
    if (baseLine) baseLine.remove();
    people.clear(); group = null; chatMode = 0; safePhase = 0;
    medSaved.fill(''); openMedical(false); medSummary();
    fieldEl('group-link').value = ''; fieldEl('group-qr').replaceChildren(); closeGroup();
    fieldEl('people-dialog').close();
    fieldEl('msg-input').value = ''; drafts.clear(); directId = null;
    peopleCaps(); groupCaps(); safetyCaps(); syncComposer(); updateField();
}
fieldEl("chat-box").dataset.ready = "1";
setInterval(()=>{ if (!document.hidden) updateField(); },2000);

// Always keep the device, return point, scale and bearing usable on an empty basemap.
let baseMarker, baseLine;
function drawBase() {
    if (!map) return;
    if (baseMarker) baseMarker.remove();
    if (baseLine) baseLine.remove();
    if (!basePoint) return;
    const pos = [basePoint.lat,basePoint.lng];
    baseMarker = L.marker(pos,{icon:L.divIcon({className:'base-pin',html:'Base',iconSize:[48,25]})})
        .addTo(map).bindPopup('Base · '+coords(basePoint));
    if (recentFix() && !returnTrip) baseLine = L.polyline([lastDeviceFix,pos], {
        color:'#ffb45c',weight:2,dashArray:'4 8',interactive:false
    }).addTo(map);
}
function fitBase() {
    if (basePoint) { followDevice = false; updateFollowButton(); }
    if (basePoint && recentFix()) map.fitBounds([basePoint,lastDeviceFix],{padding:[65,100],maxZoom:17});
    else if (basePoint) map.setView(basePoint,15);
    else showToast('Save a base on Home to see your return bearing');
}
function setupFieldMap() {
    L.control.scale({position:'bottomleft',imperial:false,maxWidth:80}).addTo(map);
    let timer;
    function inspectMap() {
        clearTimeout(timer);
        timer = setTimeout(()=>{
            const missing = vectorMaps && !isSatellite ? missingDetail() :
                !fieldEl('map').querySelector('.leaflet-tile-loaded');
            fieldEl('grid-info').classList.toggle('hidden',!missing);
            const el = fieldEl('map-grid');
            el.classList.toggle('grid-only',missing);
            if (!missing) return;
            const size = map.getSize(), center = size.divideBy(2);
            const mpp = map.distance(map.containerPointToLatLng(center),
                map.containerPointToLatLng(center.add([1,0])));
            if (!(mpp > 0)) return;
            const target = 64*mpp, decade = 10 ** Math.floor(Math.log10(target));
            const step = [1,2,5,10].find(n => n*decade >= target)*decade;
            const pixels = step/mpp;
            const anchor = map.latLngToContainerPoint(basePoint ? [basePoint.lat,basePoint.lng] : [0,0]);
            el.style.setProperty('--step',pixels+'px');
            el.style.setProperty('--origin',(anchor.x % pixels)+'px '+(anchor.y % pixels)+'px');
            fieldEl('grid-info').textContent = 'N ↑ · No map · ~'+(step>=1000 ? step/1000+' km' : Math.round(step)+' m')+'/cell'+(basePoint?' · Base ↗':'');
        },450);
    }
    inspectDetail = inspectMap;
    for (const layer of [streetLayer,satelliteLayer]) layer.on('tileerror load tileload',inspectMap);
    map.on('movestart',()=>fieldEl('map-grid').classList.remove('grid-only'));
    map.on('moveend layeradd resize',inspectMap);
    window.addEventListener('offline',inspectMap);
    drawBase(); inspectMap();
}

// Short settings index. Search opens matching sections without losing their previous state.
const settingIcons = {
    'card-device':'M3 7h8m4 0h6M3 17h3m4 0h11M15 7a2 2 0 1 1-4 0 2 2 0 1 1 4 0ZM10 17a2 2 0 1 1-4 0 2 2 0 1 1 4 0Z',
    'card-mtpos':'M12 12v9m-4 0h8M8 8a6 6 0 0 0 0 8M16 8a6 6 0 0 1 0 8M5 5a10 10 0 0 0 0 14M19 5a10 10 0 0 1 0 14M14 12a2 2 0 1 1-4 0 2 2 0 0 1 4 0Z',
    'card-kit':'M2 19 10 4l5 10 3-5 5 10ZM7 10l3 2 3-2',
    'card-shortcuts':'M3 5h18v13H3zM7 21h10M7 9h6m-6 4h3',
    'card-field':'M12 3 3 7v5c0 5 5 8 9 10 4-2 9-5 9-10V7ZM8 12l3 3 5-6',
    'card-trip':'M9 5H5v16h14V5h-4M9 3h6v4H9ZM8 13l3 3 5-5',
    'card-fw':'M12 3v12l5-5m-5 5-5-5M4 16v5h16v-5',
    'card-medical':'M9 3h6v6h6v6h-6v6H9v-6H3V9h6Z',
    'card-app':'M6 3h12v18H6ZM10 17h4'
};
for (const section of document.querySelectorAll('#tab-control > section.group')) {
    if (section.id === 'card-more') continue;
    const head = section.querySelector('.group-head');
    if (!head || head.querySelector('button')) continue;
    const btn = document.createElement('button');
    btn.className = 'settings-row';
    const icon = section.querySelector('.sq svg')?.cloneNode(true) || document.createElementNS('http://www.w3.org/2000/svg','svg');
    if (settingIcons[section.id]) {
        icon.setAttribute('viewBox','0 0 24 24');
        icon.innerHTML='<path fill="none" stroke="currentColor" stroke-width="1.8" stroke-linejoin="round" stroke-linecap="round" d="'+settingIcons[section.id]+'"/>';
    } else if (!icon.childElementCount) {
        icon.setAttribute('viewBox','0 0 24 24');
        icon.innerHTML = '<path fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" d="M3 7h6m4 0h8M3 17h11m4 0h3M9 4v6m7 4v6"/>';
    }
    btn.textContent = head.textContent.trim();
    if (icon) { icon.setAttribute('aria-hidden','true'); btn.prepend(icon); }
    head.replaceChildren(btn);
    section.classList.add('foldable','folded');
    btn.setAttribute('aria-expanded','false');
    btn.onclick = () => {
        if (fieldEl('settings-search').value) {
            settingsArea(['card-kit','card-medical','card-field','card-trip'].includes(section.id)?'field':section.id==='card-app'?'app':'device');
            section.classList.remove('folded');
        } else section.classList.toggle('folded');
        if(!section.classList.contains('folded')) {
            for(const other of document.querySelectorAll('#tab-control .foldable')) if(other!==section) {
                other.classList.add('folded');
                other.querySelector('.settings-row').setAttribute('aria-expanded','false');
            }
        }
        btn.setAttribute('aria-expanded',String(!section.classList.contains('folded')));
    };
}

function answerCheck() {
    fieldEl('check-detail').textContent = 'Waiting for confirmation. If this stays open, respond on GLYPH.';
    if (isConnected && safePhase === 2) sendCmd('CMD_SAFEOK',{quiet:true});
}
function explain(title,detail) {
    fieldEl('info-title').textContent = title;
    fieldEl('info-detail').textContent = detail;
    fieldEl('info-code').replaceChildren();
    fieldEl('field-info').showModal();
}
function openRescueGuide() {
    explain('Rescue on GLYPH','Open Rescue on the device. A back · B select · C next. Firmware 02.01.27.10 or later.');
    const box=fieldEl('info-code');
    for (const [label,body] of [
        ['Find Me','B opens a warning. B again starts public Meshtastic broadcasts for 30 minutes. Return to Find Me and press B to stop. Every 5 minutes it attempts to send battery and recent GPS with UTC, or “NO GPS FIX”. TX counts transmissions, not receipts. Nearby compatible radios are needed. No emergency service is called.'],
        ['Rescue Mode','B twice switches to Eco GPS and keeps LoRa listening. Standby starts after 45 seconds of eligible inactivity. Fall sensing pauses in standby. Recording, movement and a connected phone can keep GLYPH awake. Repeat to restore power mode. Leave Stealth first.'],
        ['Last Seen','B twice enables a local history. Open again and press C for older fixes. Anyone holding GLYPH can view up to 12 samples, at least one minute apart. B twice inside history stops and clears it. Reboot clears it too.'],
        ['Medical Passport','C cycles labels in six languages. Your text stays as entered. B opens the editor. C chooses a field and B opens it. A and C browse letter groups or actions. B picks a group and then a letter. SAVE and B confirm. A from the first group reaches CANCEL. Saved details appear at controlled low-battery shutdown.']
    ]){
        const item=document.createElement('details');
        item.name='rescue-help';
        const title=document.createElement('summary');
        title.textContent=label;
        const text=document.createElement('p');
        text.textContent=body;
        item.append(title,text);box.append(item);
    }
}
function showFixCode() {
    if (!lastReading) return;
    const label = 'GLYPH · Last known GPS (WGS84)'+String.fromCharCode(10)+coords(lastReading)
        +String.fromCharCode(10)+'Received '+new Date(lastReading.at).toISOString();
    explain('GPS snapshot',label);
    drawCode('info-code',label,'Coordinates and time');
}
function addInfo(host,title,detail) {
    const b = document.createElement('button');
    b.className = 'info-dot';
    b.type = 'button';
    b.setAttribute('aria-label','About '+title);
    b.innerHTML = '<svg width="20" height="20" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" aria-hidden="true"><circle cx="12" cy="12" r="10"/><path d="M12 11v5m0-9v.3"/></svg>';
    b.onclick = () => explain(title,typeof detail === 'function' ? detail() : detail);
    host.append(b);
}
for (const section of document.querySelectorAll('section.group')) {
    const notes = [...section.querySelectorAll(':scope > .group-foot')].filter(n => !n.querySelector('a'));
    const head = section.querySelector('.group-head');
    if (!notes.length || !head) continue;
    notes.forEach(n => n.classList.add('info-only'));
    addInfo(head,head.textContent.trim(),()=>notes.map(n=>n.textContent.trim()).join(' '));
}
addInfo(fieldEl('card-safety').querySelector('.group-head'),'Safety timer','Check in before time runs out. After a 3-minute warning, GLYPH sends a radio SOS even without your phone. The timer can override Stealth.');
addInfo(document.querySelector('.comms-top'),'Messages','Public reaches the open channel. Team uses your GLYPH team. Group uses a shared Meshtastic key. Private addresses one node. Verify its ID with the person. A key alone does not prove identity. Sent on air means the radio transmitted. Relayed means another node repeated it. A radio ACK never proves a person read it.');
addInfo(fieldEl('atlas-europe').querySelector('.group-head'),'Europe on e-paper','Download with internet. Merge both GLYPH folders at the microSD root (1 GB free). In Romania use 200M or 1KM for streets and dashed paths. Insert the card before startup. Open Map and press B. On GLYPH open Political directly from the main menu. Countries work without SD. PREVIEW shows Romania without a GPS marker. B opens Cities using POL2.GLP. 5KM and 20KM show terrain. W is a reported water point, H a mountain hut. Check water quality and availability locally. Borders and terrain are approximate. Not for marine navigation.');
addInfo(document.querySelector('#tab-files .page-head'),'Offline files','Tracks stay on the phone. SD card and Books use Bluetooth. Save detailed maps before leaving coverage.');
addInfo(document.querySelector('#tab-control .page-head'),'Settings','Tap a section to expand it or search by name. Connect GLYPH to see supported features. Find the guide and USB install under App.');
addInfo(fieldEl('offline-note'),'Offline map','Use saved areas and local town search. Automatic routing needs internet. Straight lines may cross obstacles.');
addInfo(document.querySelector('.t-hum .tile-label'),'Condensation',climateDetail);
addInfo(fieldEl('card-field').querySelector('.group-head'),'Field tools','Reserve switches Normal to Eco after one minute at 20% or less. Select Normal to override. Last GPS shows the last valid coordinates and UTC time after low-battery shutdown, visible to anyone. Climate readings go to climate.csv without coordinates while GLYPH is running.');

function sosAudience() {
    if (!modeKnown || channelPending !== null) return 'May include public radio.';
    return 'SOS → GLYPH team'+(group?' + group':'')+(chatMode===0?' + public':'');
}
function openInbox() {
    fieldEl('people-dialog').close();
    fieldEl('incoming-dm').classList.add('hidden');
    directId='inbox'; syncComposer();
}
function batteryDetails() {
    const pct = lastBatteryPct === null ? 'Connect GLYPH' : lastBatteryPct+'%'+(isCharging?' · charging':'');
    const state = fieldState;
    const lines = state ? [state.volts.toFixed(2)+' V · '+(['Normal','Eco','Stealth'][state.mode] || 'Unknown'),reserveNote(), 'Auto Eco '+(state.reserve?'on':'off')+' · Settings → Safety → Field tools'] : [];
    lines.push('Voltage estimate. Load and temperature affect readings. Time to 20% needs at least 30 min and a 4-point drop in one mode. Charging resets it. Eco slows GPS while keeping LoRa available.');
    explain('Battery · '+pct,lines.join('\n\n'));
}
let inspectDetail;
const detailCoverage = new Map();
function markDetail(c,ok) {
    detailCoverage.set(c.z+'/'+c.x+'/'+c.y,ok);
    if (detailCoverage.size>512) detailCoverage.delete(detailCoverage.keys().next().value);
    inspectDetail?.();
}
function missingDetail() {
    const z = Math.max(0,Math.min(DETAIL_DEEPEST,Math.round(map.getZoom())-1));
    const pt = map.project(map.getCenter(),z).divideBy(256).floor();
    return detailCoverage.get(z+'/'+pt.x+'/'+pt.y) === false;
}


// NOAA fractional-year approximation. Evaluate the solar day at this longitude,
// including at the date line. Time comes from the phone, coordinates from GNSS.
function daylight(point, now = Date.now()) {
    const day = 86400000, rad = Math.PI/180, {lat,lng} = point;
    const start = Math.floor(now/day + lng/360)*day;
    const year = new Date(start).getUTCFullYear();
    const jan = Date.UTC(year,0,1);
    const g = 2*Math.PI*(start-jan)/(Date.UTC(year+1,0,1)-jan);
    const c = Math.cos, s = Math.sin;
    const eq = 229.18*(.000075+.001868*c(g)-.032077*s(g)-.014615*c(2*g)-.040849*s(2*g));
    const dec = .006918-.399912*c(g)+.070257*s(g)-.006758*c(2*g)+.000907*s(2*g)-.002697*c(3*g)+.00148*s(3*g);
    const ratio = (c(90.833*rad)-s(lat*rad)*s(dec))/(c(lat*rad)*c(dec));
    if (Math.abs(ratio) > 1) return 'No sunset today';
    const noon = start + (720-4*lng-eq)*60000;
    const half = Math.acos(ratio)/rad*240000;
    const mins = Math.ceil((noon+half-now)/60000);
    if (now < noon-half || mins <= 0) return 'Sun below horizon';
    return 'Sunset in ~'+Math.floor(mins/60)+'h '+String(mins%60).padStart(2,'0')+'m';
}
function altitudeLabel(p) {
    return p.fixType === 3 && Number.isFinite(p.altitude) && p.vertical >= 0 ?
        Math.round(p.altitude)+' m' : '';
}
function showNavigation() {
    const p = lastReading;
    const compassHelp='Open Compass on GLYPH. Unplug USB, keep flat, press C and rotate slowly clockwise through 360°. Press B to finish. Point the top edge to known north and press B again, or walk straight forward with GPS and press C. MAG / IMU follows GLYPH while Compass is open. GPS course follows movement.';
    if (!recentFix()) return explain('Compass',compassHelp);
    const details = [coords(p), 'Received '+stamp(p)];
    if (altitudeLabel(p)) details.push('Altitude MSL  '+altitudeLabel(p)+' ± '+Math.ceil(p.vertical)+' m');
    if (p.pdop > 0) details.push('Satellite geometry · PDOP '+p.pdop.toFixed(2)+' (lower is better)');
    if (p.course >= 0 && Date.now()-p.at < 12000) details.push('Course over ground  '+Math.round(p.course)%360+'° true ± '+Math.ceil(p.error)+'°');
    details.push(compassHelp,
        'Sunset uses the phone clock and a flat horizon. Mountains can block sunlight earlier.');
    explain('GNSS details', details.join('\n'));
}

// Only confirmed device preferences are rendered as enabled.
let fieldState = null, fieldPending = null, returnTrip = null, unsavedTrail = null;
const climateSamples = [];
let envReceived = 0;
function receiveField(line) {
    const values = line.split('|').map(Number);
    if (values.length !== 10 || !values.every(Number.isFinite)) return;
    const [reserve,lastFix,climate,mins,log,volts,back,gaps,stored,mode] = values;
    fieldState = {reserve,lastFix,climate,mins,log,volts,back,gaps,stored,mode};
    markPowerMode(mode);
    fieldEl('card-field').classList.remove('hidden');
    for (const key of ['reserve','lastFix','climate']) fieldEl('sw-'+key).checked = !!fieldState[key];
    if (fieldPending && !!(fieldPending.key==='return' ? back : fieldState[fieldPending.key]) === fieldPending.on) {
        clearTimeout(fieldPending.timer);
        fieldPending = null;
        showToast('Saved on GLYPH','success');
    }
    fieldEl('hint-reserve').textContent = (reserve?'Auto Eco · ':'')+reserveNote();
    fieldEl('hint-lastFix').textContent = lastFix ? stored ? 'GPS saved in RAM · visible at shutdown' : 'Waiting for reliable GPS' : 'Off · visible to anyone if enabled';
    fieldEl('hint-climate').textContent = climate ? ({1:'Writing climate.csv · 5 min','-1':'Insert SD card','-2':'Waiting for sensor','-3':'SD write failed'})[log] || 'Waiting for first sample' : 'SD · temperature, dew and battery';
    updateReturnButtons();
}
function reserveNote() {
    if (!fieldState) return '';
    if (isCharging) return 'Charging';
    if (lastBatteryPct !== null && lastBatteryPct <= 20) return fieldState.mode === 1 ? 'Reserve · Eco' : 'Below 21%';
    const m = fieldState.mins;
    return m >= 10 ? '~'+Math.floor(m/60)+'h '+m%60+'m to 20%' : m===0 ? '<10 min to 20%' : '20% threshold · measuring';
}
async function setField(key,on) {
    if (!fieldState || !isConnected || !deviceCaps.has('field')) return;
    if (fieldPending) { showToast('Wait for GLYPH to respond'); return; }
    const timer = setTimeout(()=>{
        fieldPending = null;
        showToast('No confirmation. Check GLYPH.', 'warning');
    },6000);
    fieldPending = {key,on,timer};
    if (!await sendCmd('CMD_FIELD:'+key+'|'+Number(on)) && fieldPending?.timer === timer) {
        clearTimeout(timer);
        fieldPending = null;
        showToast('Setting not sent','error');
    }
}
function chooseField(box,key) {
    const on = box.checked;
    box.checked = !!fieldState?.[key];
    if (on && key === 'lastFix') {
        showConfirm('Show your last GPS?', 'Anyone can read the coordinates and UTC time after low-battery shutdown. GLYPH keeps the fix in RAM only. Sudden power loss cannot refresh e-ink.',()=>setField(key,true),'Show last GPS');
    } else setField(key,on);
}
function clearClimate() {
    envReceived = 0;
    fieldEl('val-temp').textContent = '–';
    fieldEl('val-hum').textContent = '–';
    fieldEl('dew').textContent = 'No reading';
    fieldEl('val-trange').textContent = '';
    document.querySelector('.t-hum').classList.remove('damp');
}
function noteClimate(t,h,gap) {
    if (![t,h,gap].every(Number.isFinite) || h<=0 || h>100 || t < -40 || t>60) return;
    envReceived = Date.now();
    const last = climateSamples.at(-1);
    const sample = {at:envReceived,t,h,gap};
    if (last && last.at > envReceived-60000) Object.assign(last,{t,h,gap});
    else climateSamples.push(sample);
    if (climateSamples.length>180) climateSamples.shift();
    document.querySelector('.t-hum').classList.toggle('damp',gap<=2);
}
function climateDetail() {
    const p = climateSamples.at(-1);
    if (!envReceived || !p) return 'Waiting for the GLYPH sensor.';
    const margins = climateSamples.filter(s=>s.at>Date.now()-3600000).map(s=>s.gap);
    return 'Air '+p.t.toFixed(1)+'°C · dew point '+(p.t-p.gap).toFixed(1)+'°C\n'
        +'Margin '+p.gap.toFixed(1)+'°C · lowest this hour '+Math.min(...margins).toFixed(1)+'°C\n\n'
        +'A surface at or below the dew point can collect moisture. Amber means the air is within 2°C of that point. GLYPH cannot measure surface temperature or detect water.\n\nSettings → Safety → Field tools → Climate log saves a sample every 5 minutes. Download climate.csv from Files → SD card.';
}
function updateReturnButtons() {
    const phone = fieldEl('active-return');
    phone.classList.toggle('hidden',!returnTrip && !(activeSession?.points.length>=2) && !unsavedTrail);
    phone.textContent = returnTrip ? 'View return path' : 'Retrace recording';
    const board = fieldEl('board-return');
    board.classList.toggle('hidden', !isConnected || !fieldState || !devRoute);
    board.textContent = fieldState?.back ? 'GLYPH · Restore forward route' : 'GLYPH · Reverse loaded route';
}
function toggleBoardTrail() {
    if (!devRoute || !fieldState) return;
    const file = devRoute.file, on = !fieldState.back;
    showConfirm(on ? 'Reverse on GLYPH?' : 'Restore forward direction?',
        escapeHtml(devRoute.name)+(fieldState.gaps?' · Track has gaps. Do not cross missing sections blindly.':'')+
        '<br>Changes the active view only. Reloading the route restores the original direction.',()=>{
            if (devRoute?.file === file) setField('return',on);
        },on?'Reverse':'Restore');
}
// Only follow a continuous run of valid fixes. Never invent a path across a gap.
function returnLegs(points) {
    const legs = [];
    let line = [];
    for (let i=points.length-1;i>=0;i--) {
        const p = points[i], prev = line.at(-1);
        const valid = p && Number.isFinite(p[0]) && Number.isFinite(p[1]) && Math.abs(p[0])<=90 && Math.abs(p[1])<=180;
        if (!valid || (prev && (trailBreak(p,prev)))) {
            if (line.length) legs.push(line);
            line=[];
        }
        if (valid) line.push([p[0],p[1],p[2],p[3]]);
    }
    if (line.length) legs.push(line);
    return legs;
}
function trailBreak(a,b) {
    return !!b[3] || b[2]-a[2]>120000 || haversineKm(a,b)>.25 || Math.abs(a[1]-b[1])>180;
}
function trackLines(points,detect=true) {
    const lines=[];
    for (let i=0;i<points.length;i++) {
        const p=points[i];
        if (!i || p[3] || (detect && trailBreak(points[i-1],p))) lines.push([]);
        lines.at(-1).push([p[0],p[1]]);
    }
    return lines;
}
async function startReturn(id,external) {
    if (!id && !external && returnTrip) { switchTab('tab-map'); return; }
    const s = id ? await findSession(id) : activeSession || unsavedTrail;
    const legs = returnLegs(external || s?.points || []);
    if (!legs.length || legs[0].length<2) { showToast('No continuous trail at the end of this track','warning'); return; }
    const line = legs[0], gap = legs.length>1;
    showConfirm('Retrace on phone?',sessionDistanceKm(line).toFixed(2)+' km · '+(gap?'GPS gap detected. Guidance stops at the gap.':'Follow the recorded path in reverse.')+'<br>Check the terrain. Your original track stays intact.',()=>{
        endReturn();
        switchTab('tab-map');
        followDevice=false; updateFollowButton();
        const layer = L.layerGroup().addTo(map);
        legs.forEach((leg,i)=>L.polyline(leg.map(p=>p.slice(0,2)),{color:i?'#93a9b5':'#789fff',weight:i?3:5,opacity:i ? .6 : 1,interactive:false}).addTo(layer));
        const goal = line.at(-1).slice(0,2);
        L.marker(goal,{icon:L.divIcon({className:'base-pin',html:gap?'Gap':'Start',iconSize:[48,25]})}).addTo(layer);
        const left = [0];
        for (let i=line.length-2;i>=0;i--) left.push(left.at(-1)+1000*haversineKm(line[i],line[i+1]));
        left.reverse();
        returnTrip = {line,left,layer,gap,index:0,off:false};
        drawBase();
        fieldEl('return-panel').classList.remove('hidden');
        fieldEl('tab-map').classList.add('returning');
        map.fitBounds(line.map(p=>p.slice(0,2)), {padding:[52,115],maxZoom:17});
        updateReturnButtons(); updateReturn();
    },'Retrace');
}
function endReturn() {
    returnTrip?.layer.remove();
    returnTrip = null;
    drawBase();
    fieldEl('return-panel').classList.add('hidden');
    fieldEl('tab-map').classList.remove('returning');
    updateReturnButtons();
}
function updateReturn() {
    if (envReceived && Date.now()-envReceived>30000) clearClimate();
    const r = returnTrip;
    if (!r) return;
    const label=fieldEl('return-label'), distance=fieldEl('return-distance'), detail=fieldEl('return-detail');
    label.textContent=r.gap?'Return · GPS gap':'Return path';
    if (!recentFix() || lastReading.accuracy>35) {
        distance.textContent='GPS needed'; detail.textContent='Waiting for a reliable position'; return;
    }
    const pos = [lastReading.lat,lastReading.lng], {line,left}=r;
    let best=r.index, d=Infinity, remaining=left[r.index];
    // Search ahead locally, without jumping across loops at a junction.
    for(let i=r.index;i<line.length && left[r.index]-left[i]<=300;i++){
        const a=line[i], b=line[i+1] || a;
        const lonScale=Math.cos(pos[0]*Math.PI/180);
        const x=(a[1]-pos[1])*lonScale, y=a[0]-pos[0];
        const dx=(b[1]-a[1])*lonScale, dy=b[0]-a[0];
        const along=Math.max(0,Math.min(1,-(x*dx+y*dy)/(dx*dx+dy*dy || 1)));
        const m=Math.hypot(x+dx*along,y+dy*along)*111195;
        if (m<d) {
            d=m; best=i;
            remaining=left[i]-along*(left[i]-(left[i+1]||0));
        }
        if (m<=5) break;
    }
    const limit=Math.max(35,2*(lastReading.accuracy||0));
    if (d>limit) {
        if (!r.off) showToast('Away from the next trail points','warning');
        r.off=true;
        distance.textContent=Math.round(d)+' m away';
        detail.textContent='Check your route · guidance paused';
        return;
    }
    r.off=false; r.index=best;
    if (remaining+d<15) {
        distance.textContent=r.gap?'Gap ahead':'Near start';
        detail.textContent=r.gap?'Guidance ends here':'Within 15 m of first point';
        return;
    }
    let next=best;
    while(next+1<line.length && remaining-left[next]<18) next++;
    const target=personWhere({lat:line[next][0],lon:line[next][1]});
    distance.textContent=fmtDist(remaining+d)+' left';
    detail.textContent=target?'Next point · '+Math.round(target.bearing)%360+'° true':'Check map';
}
updateField();

function showClimateLog(csv) {
    // All plotted values are validated numbers. No file content is injected as markup.
    const rows=[];
    for (const line of csv.trim().split(/\r?\n/).slice(-289)) {
        const cells=line.split(',');
        if (cells.length!==11 || cells.slice(2).some(x=>!x.trim())) continue;
        const [seconds,t,rh,dew,margin,v,pct,mode,charging]=cells.slice(2).map(Number);
        if (![seconds,t,rh,dew,margin,v,pct,mode,charging].every(Number.isFinite) ||
            rh<=0 || rh>100 || t < -40 || t>60 || margin<0 || margin>200 ||
            pct<0 || pct>100 || Math.abs(t-dew-margin)>.3) continue;
        rows.push({seconds,margin,pct,t,rh,charging});
    }
    if (!rows.length) return showToast('No valid climate readings','warning');
    const samples=rows.slice(-288), last=samples.at(-1);
    const low=Math.min(...samples.map(p=>p.margin));
    explain('Climate log',samples.length+' samples · latest '+last.t+'°C / '+last.rh+'%\n'
        +'Lowest margin '+low.toFixed(1)+'°C · '+samples.filter(p=>p.margin<=2).length+' near dew\n'
        +'Amber indicates a margin of 2°C or less. Surface moisture is not measured. Samples are shown in order, not elapsed time.');
    const box=fieldEl('info-code');
    for (const [field,label,unit,max] of [['margin','Dew margin','°C',Math.max(4,...samples.map(p=>p.margin))],['pct','Battery','%',100]]) {
        const block=document.createElement('div'), title=document.createElement('b');
        block.className='climate-plot';
        title.textContent=label+' · '+last[field].toFixed(field==='margin'?1:0)+unit;
        block.append(title);
        const ns='http://www.w3.org/2000/svg',svg=document.createElementNS(ns,'svg');
        svg.setAttribute('viewBox','0 0 300 68');
        svg.setAttribute('role','img');
        svg.setAttribute('aria-label',label+' by sample. Minimum '+Math.min(...samples.map(p=>p[field]))+unit);
        const bar=300/samples.length;
        samples.forEach((p,i)=>{
            const r=document.createElementNS(ns,'rect'), h=Math.max(2,64*p[field]/max);
            r.setAttribute('x',i*bar);
            r.setAttribute('y',66-h);
            r.setAttribute('width',Math.max(1,bar-.7));
            r.setAttribute('height',h);
            r.setAttribute('fill',p[field]<=(field==='margin'?2:20)?'#ffbe75':'#7199ff');
            svg.append(r);
        });
        block.append(svg); box.append(block);
    }
}

function closePicker() { fieldEl('destinations').close(); }
function openQuickReplies() {
    const sheet=fieldEl('quick-sheet');
    sheet.dataset.to=destination();
    sheet.showModal();
}
function draftQuick(text) {
    const sheet=fieldEl('quick-sheet');
    sheet.close();
    if (sheet.dataset.to!==destination()) return;
    if (text==='Send position') {
        if(!recentFix()) return showToast('No recent position from GLYPH','warning');
        text=lastDeviceFix.lat.toFixed(5)+','+lastDeviceFix.lng.toFixed(5);
    }
    const input=fieldEl('msg-input');
    const next=input.value ? input.value.trimEnd()+' '+text : text;
    if(next.length>input.maxLength) return showToast('Draft too long','warning');
    input.value=next;
    input.dispatchEvent(new Event('input',{bubbles:true}));
    input.focus();
}
function receiveTrip(raw) {
    if(!isConnected || !/^-?\d+(\|-?\d+){11}$/.test(raw)) return;
    const [gps,radio,sd,imu,fall,ack,age,sun,alert,test,elapsed,count]=raw.split('|').map(Number);
    const box=fieldEl('trip-summary');
    if(!ack || age<0 || (ackFix && Math.abs((Date.now()-ackFix.at)/60000-age)>2)) removeAck();
    const margin=returnBudget(elapsed);
    const signature=[raw,margin,routeAudit].join('/');
    if(box.dataset.sample===signature && box.childElementCount) return;
    box.dataset.sample=signature;
    const rows=[
        ['GPS',gps?'Recent fix':'Check fix'],
        ['SD card',sd===1?'Read & write OK':sd<0?'Check failed':'Not tested'],
        ['Radio',!radio?'Off':test===1?'Testing…':test===-1?'No reply':test===-2?'Queue failed':age<0?'No ACK yet':'ACK '+age+' min ago'],
        ['Fall prompt',!imu?'No sensor':fall?'On while awake':'Off'],
        ['Return watch',elapsed<0?'Start recording':sun===-2?'Sunset unknown':sun===-1?'After sunset':sun+' min to sunset'],
        ['Device pins',count+' saved'+(ack?' · ACK enabled':'')]
    ];
    if(margin) rows.push(['Return margin',margin]);
    if(routeAudit) rows.push(['EU route',routeAudit]);
    box.replaceChildren();
    for(const [name,value] of rows){
        const row=document.createElement('div'), label=document.createElement('span');
        label.textContent=value;
        row.append(name,label);box.append(row);
    }
    fieldEl('card-trip').classList.remove('hidden');
    if (fieldEl('settings-search').value) findSettings();
    if(alert===9 || alert===8) {
        closeExercises();
        const message=alert===9?'Possible fall · Press B on GLYPH if OK':'Check return time on GLYPH';
        if(!box.dataset.alert || Number(box.dataset.alert)!==alert) showToast(message,'warning');
        const banner=document.createElement('strong'); banner.textContent=message;box.prepend(banner);
    }
    box.dataset.alert=String(alert);
}
addInfo(fieldEl('card-trip').querySelector('.group-head'),'Field check',
    'On GLYPH open Field / Teren to test the SD card. C moves to the next tool. B runs the selected action. Team test sends a radio message without GPS. ACK marks your spot at confirmation, not guaranteed coverage. Fall detection is experimental, only while awake, with no automatic SOS. Return margin = estimated minutes to 20% minus recording time and 30 minutes. Assumes similar pace and drain. Sunset assumes a flat horizon. Load KML to check Europe GLA cells on the cached track. CHECK retries. GLR streets are separate. Pin distances are straight lines.');
findSettings();
syncComposer();

// Private to this BLE session. The ACK describes our receiver position.

function removeAck() {
    ackLayer?.remove(); ackLayer=null; ackFix=null;
    fieldEl('ack-place').classList.add('hidden');
}
function clearTrail() { removeAck(); routeAudit=''; }
function receiveTrail(raw) {
    if(!isConnected) return;
    const values=raw.split('|');
    if(values.length!==5 || !/^-1$|^[012]$/.test(values[0])) return;
    const [state,file,seconds,lat,lng]=values;
    routeAudit=state==='1'?'Checking SD...':state==='2'?'Cells readable':
        state==='-1'?'Check '+file.slice(0,19):'';
    const box=fieldEl('trip-summary');
    if(box.dataset.sample && box.childElementCount) receiveTrip(box.dataset.sample.split('/')[0]);
    if(box.dataset.sample?.split('|')[5]!=='1' || !/^\d+$/.test(seconds) || +seconds>=86400 ||
       ![lat,lng].every(x=>/^-?\d+(\.\d+)?$/.test(x)) ||
       Math.abs(+lat)>90 || Math.abs(+lng)>180) return removeAck();
    if(ackFix && (ackFix.lat!==+lat || ackFix.lng!==+lng || Math.abs(Date.now()-seconds*1000-ackFix.at)>3000)) removeAck();
    ackFix={lat:+lat,lng:+lng,at:Date.now()-1000*Number(seconds)};
    const btn=fieldEl('ack-place');
    btn.classList.remove('hidden');
    btn.textContent='Last ACK on map / '+new Date(ackFix.at).toLocaleTimeString();
}
function showAckPlace() {
    if(!ackFix || !isConnected || Date.now()-ackFix.at>=86400000) return removeAck();
    switchTab('tab-map'); initMapIfNeeded();
    followDevice=false; updateFollowButton();
    const pos=[ackFix.lat,ackFix.lng];
    ackLayer?.remove();
    ackLayer=L.circleMarker(pos,{radius:8,weight:3,color:'#fff',fillColor:'#2654db',fillOpacity:1})
        .addTo(map).bindPopup('My position at ACK<br>'+escapeHtml(stamp(ackFix))+'<br>'+coords(ackFix));
    map.setView(pos,15,{animate:false}); ackLayer.openPopup();
}
function returnBudget(elapsed) {
    if(elapsed<0 || !fieldState) return '';
    if(isCharging) return 'Charging';
    if(lastBatteryPct!==null && lastBatteryPct<=20) return 'At reserve';
    if(fieldState.mins<0 || lastBatteryPct===null) return 'Learning drain';
    const minutes=fieldState.mins-elapsed-30;
    return (minutes>0?'+':'')+minutes+' min'+(minutes<=0?' / LOW':'');
}

const situations=['Ajutor / Help','Ratacit / Lost','Ranire / Injury','Blocat / Stranded','Incendiu / Fire','Inundatie / Flood'];
let helpTarget='', drillStep=0;
function closeExercises() {
    fieldEl('drill').close(); fieldEl('help-sheet').close();fieldEl('kit').close();fieldEl('en-guides').close();
}
function openHelpDraft() {
    fieldEl('rescue').close();
    helpTarget=destination();
    fieldEl('help-count').value='';
    fieldEl('help-case').value='0';
    previewHelp(); fieldEl('help-sheet').showModal();
}
function previewHelp() {
    const n=fieldEl('help-count').value;
    const valid=/^[1-9]\d{0,2}$/.test(n);
    const fix=lastReading;
    const position=fix?(recentFix()?'GPS ':'ULTIM / LAST ')+coords(fix)+' '+new Date(fix.at).toISOString().slice(0,16)+'Z':'Fara GPS / No GPS '+new Date().toISOString().slice(0,16)+'Z';
    const body='SOS! '+situations[+fieldEl('help-case').value]+'. '+(valid?n:'?')+' persoane / people. '+position;
    fieldEl('help-preview').textContent=body;
    const ready=helpTarget===destination() && helpTarget!=='inbox' && isConnected && channelPending===null && (directId || modeKnown);
    fieldEl('help-to').textContent=ready?'To: '+fieldEl('recipient-title').textContent+' / '+fieldEl('recipient-detail').textContent:'Select a recipient in Messages first.';
    fieldEl('help-copy').disabled=!valid;
    fieldEl('help-chat').disabled=!valid || !ready;
}
function stageHelp() {
    previewHelp();
    if(fieldEl('help-chat').disabled) return;
    const input=fieldEl('msg-input');
    if(input.value || input.dataset.pending) {
        fieldEl('help-to').textContent='Draft already open. Copy this message instead.';
        return;
    }
    input.value=fieldEl('help-preview').textContent;
    fieldEl('help-sheet').close(); switchTab('tab-comms');
    input.focus(); showToast('Check recipient and location before sending');
}
// Deliberately isolated from the command queue, radio and real SOS controls.
function openDrill() {
    if(sosState || sosWait || fieldEl('check-in').open) return;
    fieldEl('rescue').close();
    drillStep=0; stepDrill(); fieldEl('drill').showModal();
}
function stepDrill() {
    const steps=[
        ['1 / 4   Locate your position. Sample GPS: 45.00000, 25.00000 at 14:30 UTC.','Check location and time'],
        ['2 / 4   Two people are stranded. Review the sample broadcast. Radio does not call 112.','Preview test alert'],
        ['3 / 4   TEST ONLY / Stranded, 2 people. 45.00000, 25.00000 at 14:30 UTC.','Simulate SOS'],
        ['4 / 4   Simulated repeat active. Delivery unknown. Practice stopping it.','Stop simulation'],
        ['Practice complete. No test message sent.','Done']
    ];
    if(drillStep>=steps.length) return fieldEl('drill').close();
    const [prompt,action]=steps[drillStep++];
    fieldEl('drill-prompt').textContent=prompt;
    fieldEl('drill-next').textContent=action;
}
