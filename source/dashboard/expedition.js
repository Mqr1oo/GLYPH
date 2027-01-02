// Session-only instruments except explicitly enabled radio history.
let kitData=null,lostFix=null,backupLayer=null,radioLayer=null;
const guardNodes=new Map(), radioPending=new Map();
const modes=['Normal','Eco','Tracking','Rescue','Standby'];
const climateFlags=['','Cold limit','Heat limit','Rapid change','Condensation possible'];
const routeFlags=['','Possible loop','Low progress','Repeatedly off route','Reverse progress'];
const radioKey='glyph.radioHistory.v1';
let radioSamples=[];
function validCoord(p) {
    return p && Number.isFinite(p.lat) && Number.isFinite(p.lng) && Math.abs(p.lat)<=90 && Math.abs(p.lng)<=180 &&
        Number.isFinite(p.at) && p.at>0 && p.at<=Date.now()+1000;
}
try {
    const saved=JSON.parse(localStorage.getItem(radioKey));
    if(Array.isArray(saved)) {
        fieldEl('radio-log').checked=true;
        radioSamples=saved.filter(p=>validCoord(p) && ['heard','silent'].includes(p.state)).slice(-100);
    }
} catch {}
function kitReport(line) {
    const v=line.split('|').map(Number);
    if(!isConnected || v.length!==13 || !v.every(Number.isFinite))return;
    const [box,ok,low,high,env,min,max,...rest]=v;
    if(!kitData || kitData.low!==low || kitData.high!==high) {
        fieldEl('kit-cold').value=low;fieldEl('kit-hot').value=high;
    }
    const route=rest.pop();
    const warning=[climateFlags[env],routeFlags[route]].filter(Boolean).join(' / ');
    if(warning && warning!==kitData?.warning)notify('alert','GLYPH / Field check',warning,{tag:'field-kit',tab:'tab-control',evenIfVisible:true});
    kitData={box,ok,low,high,env,min,max,rest,warning};
    drawKit();
}
function drawKit() {
    const k=kitData;
    fieldEl('kit-status').textContent=k?.warning || 'Guardian, radio history and backup GPS';
    fieldEl('kit-env').textContent=!k?'Connect GLYPH 02.01.27.6':k.min>k.max?'No sensor sample':
        'Range '+k.min+' to '+k.max+' C / '+(climateFlags[k.env] || 'No current flag');
    fieldEl('kit-save').disabled=!k;
    fieldEl('kit-box').textContent=!k?'Connect GLYPH':!k.box?'Black box off':k.ok?'Black box recording':'Log pending / check SD';
    fieldEl('kit-rates').replaceChildren(...modes.map((name,i)=>{
        const row=document.createElement('p'),m=k?.rest[i];
        row.textContent=name+' / '+(m>=0?Math.floor(m/60)+'h '+m%60+'m':k?'No estimate':'Offline');
        return row;
    }));
    fieldEl('lost-link').disabled=!lostFix;
    fieldEl('lost-link').textContent=lostFix?'Last fix / '+stamp(lostFix):'No linked position yet';
    const ack=radioSamples.slice().reverse().find(p=>p.state==='heard');
    const range=ack && recentFix() && personWhere({lat:ack.lat,lon:ack.lng});
    fieldEl('radio-count').textContent=radioSamples.length+' samples / blue recent, amber older, red no confirmation after 90s'+
        (range?' / Last ACK: '+Math.round(range.km*1000)+' m, '+Math.round(range.bearing)%360+' deg':'');
    fieldEl('radio-show').disabled=!radioSamples.length;
}
function saveLimits() {
    const a=fieldEl('kit-cold').valueAsNumber,b=fieldEl('kit-hot').valueAsNumber;
    if(![a,b].every(Number.isInteger) || a>=b || a< -40 || b>80) return showToast('Choose limits from -40 to 80 C, low first','warning');
    if(kitData && isConnected)sendCmd('CMD_LIMIT:'+a+'|'+b);
}
function openKit(page) {
    drawKit();renderGuard();
    for(const d of fieldEl('kit').querySelectorAll('details'))d.open=d.id==='kit-'+page;
    fieldEl('kit').showModal();fieldEl('kit').scrollTop=0;
}
function kitDisconnected() {
    if(validCoord(lastReading))lostFix={lat:lastReading.lat,lng:lastReading.lng,at:lastReading.at};
    kitData=null;guardNodes.clear();radioPending.clear();renderGuard();drawKit();
}
function guardianCheck(p) {
    const age=Math.floor((Date.now()-p.at)/60000);
    const valid=Number.isFinite(p.lat)&&Number.isFinite(p.lon)&&Math.abs(p.lat)<=90&&Math.abs(p.lon)<=180;
    const w=valid && recentFix()?personWhere(p):null;
    const distance=fieldEl('guard-limit').valueAsNumber, silence=fieldEl('guard-min').valueAsNumber;
    const alarm=age>=(silence>=1 && silence<=120?silence:15)?'Radio silent':
        w && w.km*1000>(distance>=50 && distance<=50000?distance:500)?'Beyond limit':'';
    return {alarm,text:(alarm?alarm+' / ':'')+age+'m since radio'+(w?' / '+Math.round(w.km*1000)+' m / '+Math.round(w.bearing)%360+' deg':' / no range')+
        (valid?' / '+p.lat.toFixed(5)+', '+p.lon.toFixed(5):'')};
}
function renderGuard() {
    const list=fieldEl('guard-list');
    const ids=new Set([...guardNodes.keys(),...people.keys()]);
    list.replaceChildren();
    if(!ids.size || !isConnected){list.textContent='No nodes connected';return;}
    for(const id of ids) {
        const p=people.get(id)||guardNodes.get(id)?.node;
        if(!p)continue;
        const l=document.createElement('label'),input=document.createElement('input'),s=document.createElement('small');
        input.type='checkbox';input.checked=guardNodes.has(id);
        input.onchange=()=>{if(input.checked)guardNodes.set(id,{node:p,flag:''});else guardNodes.delete(id);};
        s.textContent=guardianCheck(p).text;
        l.append(input,' '+p.name+' / '+id,s);list.append(l);
    }
}
function guardTick() {
    if(!isConnected)return;
    for(const [id,item] of guardNodes) {
        const p=people.get(id)||item.node;item.node=p;
        const {alarm,text}=guardianCheck(p);
        if(alarm && item.flag!==alarm)notify('alert','Guardian / '+p.name,text,{tag:'guard-'+id,tab:'tab-control',evenIfVisible:true});
        item.flag=alarm;
    }
    if(fieldEl('kit').open && fieldEl('kit-guardian').open)renderGuard();
}
setInterval(guardTick,15000);
setInterval(()=>{if(isConnected && guardNodes.size && !sosState && deviceCaps.has('mt'))sendCmd('CMD_NODES',{quiet:true});},90000);
function storeRadio() {
    radioSamples=radioSamples.slice(-100);
    try {localStorage.setItem(radioKey,JSON.stringify(radioSamples));} catch {showToast('Radio history in RAM only','warning');}
    drawKit();
}
function wipeRadio() {
    radioSamples=[];radioPending.clear();radioLayer?.remove();radioLayer=null;
    try{localStorage.removeItem(radioKey);}catch{showToast('Cannot clear storage','warning');}
    fieldEl('radio-log').checked=false;drawKit();
}
function radioOpt(enabled) { if(enabled)storeRadio();else wipeRadio(); }
function markTransmission(id,status) {
    if(!fieldEl('radio-log').checked || !isConnected)return;
    if(status==='sent' && recentFix() && validCoord(lastReading)) {
        const point={lat:lastReading.lat,lng:lastReading.lng,at:Date.now()};
        radioPending.set(id,point);
        setTimeout(()=>{
            if(radioPending.get(id)!==point)return;
            radioPending.delete(id);
            if(isConnected && fieldEl('radio-log').checked) {radioSamples.push({...point,state:'silent'});storeRadio();}
        },90000);
    } else if(status==='heard' && radioPending.has(id)) {
        radioSamples.push({...radioPending.get(id),state:'heard'});radioPending.delete(id);storeRadio();
    } else if(status==='failed' || status==='rejected')radioPending.delete(id);
}
function kitMap() {
    fieldEl('kit').close();switchTab('tab-map');initMapIfNeeded();
    followDevice=false;updateFollowButton();
}
function showRadioMap() {
    if(!radioSamples.length)return;
    kitMap();radioLayer?.remove();radioLayer=L.layerGroup().addTo(map);
    const dots=[];
    for(const p of radioSamples) {
        const color=p.state==='silent'?'#ff5362':Date.now()-p.at<3600000?'#285bff':'#efa831';
        const pos=[p.lat,p.lng];dots.push(pos);
        L.circleMarker(pos,{radius:12,color,fillOpacity:.4,weight:2}).addTo(radioLayer)
            .bindPopup((p.state==='heard'?'Radio ACK':'No ACK in 90s')+'<br>'+escapeHtml(stamp(p)));
    }
    map.fitBounds(dots,{maxZoom:16,padding:[40,40]});
}
function showBackup(p,title) {
    kitMap();backupLayer?.remove();
    const pos=[p.lat,p.lng];
    backupLayer=L.circleMarker(pos,{radius:9,color:'#f9a825',fillOpacity:.8}).addTo(map)
        .bindPopup(title+'<br>'+coords(p)+'<br>'+escapeHtml(stamp(p)));
    map.setView(pos,15,{animate:false});backupLayer.openPopup();
}
function showLost() { if(lostFix)showBackup(lostFix,'Last GLYPH fix before disconnect'); }
function importBackup() {
    const parts=fieldEl('backup-pos').value.trim().split(',');
    const [lat,lng,at,acc]=parts.map(Number),p={lat,lng,at};
    if(parts.length!==4 || parts.some(s=>!s.trim()) || !validCoord(p) || !(acc>=0 && acc<100000) || Date.now()-at>300000) {
        fieldEl('backup-error').textContent='Use a phone reading less than 5 min old.';return;
    }
    fieldEl('backup-error').textContent='';fieldEl('backup-pos').value='';
    showBackup(p,'Phone snapshot / +/- '+Math.ceil(acc)+' m');
}
