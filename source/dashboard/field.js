// Field tools are local. Only a deliberately marked base persists across restarts.
const fieldEl = id => document.getElementById(id);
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
    const course = fresh && Date.now()-lastReading.at < 12000 ? lastReading.course : -1;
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
    nav.classList.toggle('hidden',!fresh || !Number.isFinite(lastReading.accuracy));
    if (fresh && Number.isFinite(lastReading.accuracy)) {
        const hasCourse = validCourse && Number.isFinite(lastReading.speed);
        nav.textContent = 'GPS ~'+Math.ceil(lastReading.accuracy)+' m'+(hasCourse
            ? ' · '+Math.round(course)%360+'° · '+lastReading.speed.toFixed(1)+' km/h' : '');
    }
    if (!fresh && lastDeviceFix) lastDeviceFix = null;
    if (!fresh && deviceMarker) { deviceMarker.remove(); deviceMarker=null; }
    if (!fresh && baseLine) baseLine.remove();
    fieldEl('field-state').textContent = isConnected ? 'GNSS  /  '+(fresh ? 'LIVE' : 'SEARCHING') : 'GNSS  /  OFFLINE';
    fieldEl('field-connect').classList.toggle('hidden', isConnected);
    fieldEl('field-fix').textContent = fresh ? coords(lastReading) : isConnected ? 'Waiting for GPS' : 'Find your position';
    fieldEl('field-age').textContent = fresh ? 'Updated '+Math.floor((Date.now()-lastReading.at)/1000)+' s ago' :
        lastReading ? 'Last known · '+coords(lastReading)+' · '+stamp(lastReading) : isConnected ? 'Move to open sky' : 'Connect GLYPH outdoors';
    fieldEl('file-base').disabled = fieldEl('btn-copy-pos').disabled = fieldEl('mark-base').disabled = !fresh;
    fieldEl('mark-base').textContent = basePoint ? 'Reset base' : 'Set base';
    fieldEl('base-panel').classList.toggle('hidden', !basePoint);
    if (basePoint) {
        const w = fresh && personWhere({lat:basePoint.lat,lon:basePoint.lng});
        fieldEl('base-vector').textContent = !w ? 'Base · waiting for GPS' : w.km<.015 ? 'Within 15 m of base' :
            (w.km<1 ? Math.round(w.km*1000)+' m' : w.km.toFixed(2)+' km')+' to base · '+ Math.round(w.bearing)%360+'° true';
        fieldEl('base-note').textContent = coords(basePoint)+' · '+stamp(basePoint)+'\nStraight line only. Terrain and obstacles unknown.';
    }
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
    switchTab('tab-control'); fieldEl('settings-search').value = ''; findSettings();
    fieldEl('card-medical').classList.remove('folded');
    openMedical(true); fieldEl('card-medical').scrollIntoView();
}
function findSettings() {
    const q = fieldEl('settings-search').value.trim().toLowerCase();
    fieldEl('tab-control').classList.toggle('searching', !!q);
    let matches = 0;
    for (const section of document.querySelectorAll('#tab-control section.group')) {
        const hit = !q || (section.id !== 'card-more' && section.textContent.toLowerCase().includes(q));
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
    fieldEl('dew').textContent = rh > 0 && rh <= 100 && t >= -40 && t <= 60 ?
        'Dew point ~'+(b*g/(a-g)).toFixed(1)+'°C' : 'relative';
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
    fieldEl('dm-bar').classList.toggle('hidden',!directId);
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
    fieldEl('quick-bar').classList.toggle('hidden',inbox);
    if (inbox) {
        fieldEl('dm-bar').textContent='Private history · Choose a node ›';
        input.placeholder='Select a node to reply';
    } else if (directId) {
        fieldEl('dm-bar').textContent = (p ? p.name+' · ' : '')+directId+' · '+(p?.key?'Key received':'Waiting for key')+' ›';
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
    if (recentFix()) baseLine = L.polyline([lastDeviceFix,pos], {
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
for (const section of document.querySelectorAll('#tab-control > section.group')) {
    if (['card-more','card-medical','card-mtpos'].includes(section.id)) continue;
    const head = section.querySelector('.group-head');
    if (!head || head.querySelector('button')) continue;
    const btn = document.createElement('button');
    btn.className = 'settings-row';
    const icon = section.querySelector('.sq svg')?.cloneNode(true) || document.createElementNS('http://www.w3.org/2000/svg','svg');
    if (!icon.childElementCount || section.id === 'card-shortcuts') {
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
            fieldEl('settings-search').value=''; findSettings(); section.classList.remove('folded');
        } else section.classList.toggle('folded');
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
addInfo(document.querySelector('#tab-files .page-head'),'Offline files','Tracks stay on the phone. SD card and Books use Bluetooth. Save detailed maps before leaving coverage.');
addInfo(document.querySelector('#tab-control .page-head'),'Settings','Tap a section to expand it or search by name. Connect GLYPH to see supported features. Find the guide and USB install under App.');
addInfo(fieldEl('offline-note'),'Offline map','Use saved areas and local town search. Automatic routing needs internet. Straight lines may cross obstacles.');
addInfo(document.querySelector('.t-hum .tile-label'),'Dew point','Estimated from the temperature and humidity at GLYPH. Body heat or a closed bag can affect readings.');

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
    explain('Battery · '+pct,'Voltage-based estimate. Charging and radio bursts affect it. Eco turns off Bluetooth and slows GPS. Stealth disables radio messaging. Use Settings → Team and power.');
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

updateField();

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
    if (!recentFix()) return explain('GPS course','Connect GLYPH outdoors. Walk steadily to see your direction of travel. The dial points north up and does not track phone rotation.');
    const details = [coords(p), 'Received '+stamp(p)];
    if (altitudeLabel(p)) details.push('Altitude MSL  '+altitudeLabel(p)+' ± '+Math.ceil(p.vertical)+' m');
    if (p.pdop > 0) details.push('Satellite geometry · PDOP '+p.pdop.toFixed(2)+' (lower is better)');
    if (p.course >= 0 && Date.now()-p.at < 12000) details.push('Course over ground  '+Math.round(p.course)%360+'° true ± '+Math.ceil(p.error)+'°');
    details.push('North is up. The arrow shows travel direction only while moving.',
        'Sunset uses the phone clock and a flat horizon. Mountains can block sunlight earlier.');
    explain('GNSS details', details.join('\n'));
}
