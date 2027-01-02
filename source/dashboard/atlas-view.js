// Same indexed Natural Earth bitplanes as the device. Never overwrite GNSS state.
const politicalCache=[], politicalCanvas=fieldEl('borders');
let polLevel=1,polLat=45.94,polLon=24.97,polDrag=null,polCenter='',polScale=1;
function homePolitical() {
    const gps=recentFix() && lastReading.lat>=30 && lastReading.lat<85 && lastReading.lng>=-30 && lastReading.lng<75;
    polLat=gps?lastReading.lat:45.94;polLon=gps?lastReading.lng:24.97;
    polCenter=gps?'GLYPH fix at '+stamp(lastReading):'Romania preview';
    return politicalLevel(1);
}
function openPolitical() {
    fieldEl('political-view').showModal();
    return homePolitical();
}
async function politicalLevel(level) {
    polLevel=level;
    fieldEl('political-view').querySelectorAll('nav button').forEach((el,i)=>el.setAttribute('aria-pressed',String(level===i)));
    const note=fieldEl('border-note');
    note.textContent='Opening map...';
    politicalCanvas.getContext('2d').clearRect(0,0,politicalCanvas.width,politicalCanvas.height);
    try {
        if(!politicalCache[level]) {
            const response=await fetch('political'+level+'.glp');
            if(!response.ok)throw Error();
            const bytes=new Uint8Array(await response.arrayBuffer());
            const data=new DataView(bytes.buffer),sx=[2,9,48][level],sy=[2,14,72][level];
            const w=105*sx,h=55*sy,stride=Math.ceil(w/8),end=12+stride*h;
            if(data.getUint32(0)!==0x474c5031 || data.getUint16(4,true)!==w || data.getUint16(6,true)!==h ||
                end+data.getUint32(8,true)*20!==bytes.length)throw Error();
            const labels=[];
            for(let i=end;i<bytes.length;i+=20) {
                const name=String.fromCharCode(...bytes.slice(i+5,i+20)).split('\0')[0];
                labels.push([data.getUint16(i,true),data.getUint16(i+2,true),bytes[i+4],name]);
            }
            politicalCache[level]={bytes,sx,sy,w,h,stride,labels};
        }
        if(polLevel===level)drawPolitical();
    } catch { if(polLevel===level)note.textContent='Map unavailable. Reopen after updating GLYPH.'; }
}
function drawPolitical() {
    const source=politicalCache[polLevel];
    if(!source || !fieldEl('political-view').open)return;
    const {w,h,sx,sy,stride,labels,bytes}=source;
    const c=politicalCanvas,W=c.clientWidth,H=c.clientHeight;
    const ctx=c.getContext('2d');
    c.width=W*2;c.height=H*2;ctx.scale(2,2);
    const scale=polScale=polLevel===0?Math.min(W/w,H/h):1.55;
    const limit=(v,span)=>span<0?span/2:Math.min(Math.max(0,v),span);
    const left=limit((polLon+30)*sx-W/(2*scale),w-W/scale);
    const top=limit((85-polLat)*sy-H/(2*scale),h-H/scale);
    ctx.fillStyle='#9cbdf8';
    for(let y=Math.max(0,Math.floor(top));y<Math.min(h,top+H/scale);y++) {
        for(let x=Math.max(0,Math.floor(left));x<Math.min(w,left+W/scale);x++) {
            if(bytes[12+y*stride+(x>>3)] & (128>>(x%8)))ctx.fillRect((x-left)*scale,(y-top)*scale,scale,scale);
        }
    }
    const used=[];
    for(const [x,y,t,label] of labels) {
        const px=(x-left)*scale,py=(y-top)*scale;
        if(px<0||py<8||px>W||py>H-8)continue;
        ctx.font=t?'12px system-ui':'bold 11px system-ui';
        const width=ctx.measureText(label).width+8,l=t?px+4:px-width/2;
        if(l<0||l+width>W||used.some(([a,b,r])=>Math.abs(py-b)<18&&l<r+3&&l+width+3>a))continue;
        used.push([l,py,l+width]);
        ctx.fillStyle=t?'#102040':'#2454c9';ctx.fillRect(l,py-8,width,16);
        ctx.fillStyle='#fff';ctx.fillText(label,l+4,py+4);
        if(t)ctx.fillRect(px-1.5,py-1.5,3,3);
    }
    fieldEl('border-note').textContent=polLevel===0?'Europe / country codes':polCenter+' / drag to explore';
}
politicalCanvas.onpointerdown=e=>{
    if(!polLevel || !politicalCache[polLevel])return;
    politicalCanvas.setPointerCapture(e.pointerId);
    polDrag=[e.clientX,e.clientY];
};
politicalCanvas.onlostpointercapture=()=>{polDrag=null;};
politicalCanvas.onpointermove=e=>{
    if(!polDrag || !polLevel)return;
    const {sx,sy}=politicalCache[polLevel];
    polLon=Math.max(-30,Math.min(75,polLon-(e.clientX-polDrag[0])/(sx*polScale)));
    polLat=Math.max(30,Math.min(85,polLat+(e.clientY-polDrag[1])/(sy*polScale)));
    polDrag=[e.clientX,e.clientY];polCenter='Explore';drawPolitical();
};
window.addEventListener('resize',drawPolitical);

async function openGuides() {
    const list=fieldEl('en-topics');
    fieldEl('guide-query').value='';
    fieldEl('en-guides').showModal();
    fieldEl('en-guides').scrollTop=0;
    list.textContent='Opening guides...';
    try {
        const topics=await (await fetch('guides-en.json')).json();
        list.replaceChildren();
        for(const {title,body,sources} of topics) {
            const d=document.createElement('details'),head=document.createElement('summary'),p=document.createElement('p');
            head.textContent=title;p.textContent=body;d.append(head,p);
            for(const url of sources) {
                const a=document.createElement('a');a.href=url;a.textContent='Source / '+new URL(url).hostname;
                a.target='_blank';a.rel='noopener noreferrer';d.append(a);
            }
            list.append(d);
        }
        filterGuides();
    } catch {list.textContent='Guides unavailable. Check your offline update.';}
}
function filterGuides() {
    const q=fieldEl('guide-query').value.trim().toLowerCase();
    for(const item of fieldEl('en-topics').children)item.hidden=!item.textContent.toLowerCase().includes(q);
}
