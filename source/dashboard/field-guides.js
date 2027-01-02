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
