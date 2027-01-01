// glyph-books.js - books for the e-ink reader on GLYPH.
//
// The library is a handful of public-domain adventure classics kept next to
// the app (books/index.json), already cleaned. Any EPUB or TXT from the phone
// goes through the same cleaning here before it is sent: one paragraph per
// line, only characters the device fonts can draw (Latin-1), so GLYPH never
// has to understand a file format. Loaded after glyph.js and uses its upload
// routine, its toasts and its connection state.

const BOOK_DEVICE_MAX = 3145728;     // SD_BOOK_MAX_BYTES in the firmware
let bookLibrary = [];
let sdListedThisLink = false;

function fmtSize(bytes) {
    return bytes >= 1048576 ? (bytes / 1048576).toFixed(1) + ' MB' : Math.max(1, Math.round(bytes / 1024)) + ' KB';
}

async function loadBookLibrary() {
    try {
        const r = await fetch('books/index.json');
        bookLibrary = (await r.json()).books || [];
    } catch (e) {
        bookLibrary = [];
    }
    renderBooks();
}

function booksOnDevice() {
    const m = new Map();
    for (const f of sdFiles) if (/^books\//.test(f.name)) m.set(f.name.substring(6), f.size);
    return m;
}

function renderBooks() {
    const box = document.getElementById('books-list');
    if (!box) return;
    if (!bookLibrary.length) {
        box.innerHTML = '<div class="empty">The library could not load. Open the app once with internet.</div>';
        return;
    }
    const onDev = booksOnDevice();
    box.innerHTML = bookLibrary.map((b, i) => {
        const there = onDev.has(b.file);
        return `<div class="file-row" data-book="${i}">
            <div class="file-main">
              <div class="file-name">${escapeHtml(b.title)}</div>
              <div class="file-sub">${escapeHtml(b.author)} · ${fmtSize(b.bytes)}</div>
            </div>
            ${there ? '<span class="file-badge">On GLYPH</span>'
                    : `<button class="mini" data-act="send"${isConnected ? '' : ' disabled'}>Send</button>`}
          </div>`;
    }).join('');
}

document.getElementById('books-list').addEventListener('click', (e) => {
    const btn = e.target.closest('button[data-act="send"]');
    const row = e.target.closest('.file-row');
    if (!btn || !row) return;
    const b = bookLibrary[parseInt(row.dataset.book, 10)];
    if (b) sendLibraryBook(b);
});

// The book list says which ones are already on the card, so read the card
// once per connection when Files is opened.
(function hookFilesTab() {
    const orig = window.switchTab;
    window.switchTab = function (tabId, btn) {
        orig(tabId, btn);
        if (tabId === 'tab-files' && isConnected && !sdListedThisLink && !sdListing) {
            sdListedThisLink = true;
            requestSDList();
        }
    };
})();
document.getElementById('btn-connect').addEventListener('click', () => { sdListedThisLink = false; });

function booksReady() {
    if (!isConnected) { showToast('Connect to GLYPH first', 'warning'); return false; }
    if (!deviceCaps.has('books')) {
        showAlert('Update GLYPH first',
            'Books need firmware <b>03.10.26.2</b> or newer on the device. '
          + 'Update it under Control &rarr; Firmware, then send the book again.');
        return false;
    }
    if (!sdPresent) { showAlert('No memory card', 'Books are kept on the card inside GLYPH. Put one in first.'); return false; }
    return true;
}

async function sendLibraryBook(b) {
    if (!booksReady()) return;
    let bytes;
    try {
        const r = await fetch('books/' + b.file);
        if (!r.ok) throw new Error('HTTP ' + r.status);
        bytes = new Uint8Array(await r.arrayBuffer());
    } catch (e) {
        showToast('Could not load the book: ' + e.message, 'error');
        return;
    }
    startFileUpload('books/' + b.file, bytes, b.title + ' · ' + fmtSize(bytes.length), 'book');
}

// ---------------------------------------------------------------------
// Your own book: EPUB or TXT from the phone
// ---------------------------------------------------------------------

async function handleBookFile(event) {
    const file = event.target.files && event.target.files[0];
    event.target.value = '';
    if (!file) return;
    if (!booksReady()) return;

    showToast('Preparing ' + file.name + '…');
    let book;
    try {
        const buf = await file.arrayBuffer();
        book = /\.epub$/i.test(file.name) ? await epubToBook(buf) : txtToBook(buf, file.name);
    } catch (e) {
        showAlert('Cannot read this book', escapeHtml(e.message || String(e))
            + '<br><br>EPUB without DRM and plain TXT files work.');
        return;
    }

    const text = toLatin1(book.paragraphs.join('\n')) + '\n';
    const bytes = new TextEncoder().encode(text);
    if (bytes.length < 200) { showAlert('Empty book', 'No readable text was found in that file.'); return; }
    if (bytes.length > BOOK_DEVICE_MAX) {
        showAlert('Book too long', 'This one is ' + fmtSize(bytes.length) + ' of text; GLYPH takes up to 3 MB per book.');
        return;
    }
    const name = bookFileName(book.title || file.name.replace(/\.[^.]+$/, ''));
    startFileUpload('books/' + name, bytes, (book.title || name) + ' · ' + fmtSize(bytes.length), 'book');
}

function bookFileName(title) {
    let s = String(title).normalize('NFKD').replace(/[̀-ͯ]/g, '')
        .replace(/[^A-Za-z0-9]+/g, '_').replace(/^_+|_+$/g, '').slice(0, 48);
    return (s || 'Book') + '.txt';
}

// Curly quotes, dashes and the Romanian letters outside Latin-1 become their
// plain forms; anything else that the device fonts lack is dropped.
const LATIN1_MAP = {
    '‘': "'", '’': "'", '‚': "'", '‛': "'",
    '“': '"', '”': '"', '„': '"', '«': '"', '»': '"',
    '–': '-', '—': '--', '―': '--', '‒': '-', '‐': '-', '‑': '-',
    '…': '...', ' ': ' ', ' ': ' ', ' ': ' ', ' ': ' ', ' ': ' ',
    'Ș': 'S', 'ș': 's', 'Ț': 'T', 'ț': 't', 'Ş': 'S', 'ş': 's',
    'Ţ': 'T', 'ţ': 't', 'Ă': 'A', 'ă': 'a', 'Œ': 'OE', 'œ': 'oe',
    '•': '*', '­': '', '﻿': ''
};

function toLatin1(text) {
    let out = '';
    for (const ch of text) {
        if (LATIN1_MAP[ch] !== undefined) { out += LATIN1_MAP[ch]; continue; }
        const c = ch.codePointAt(0);
        if (c < 256) { out += (c < 32 && ch !== '\n') ? ' ' : ch; continue; }
        const base = ch.normalize('NFKD').replace(/[̀-ͯ]/g, '');
        if (base && [...base].every(x => x.codePointAt(0) < 256)) out += base;
    }
    return out;
}

function txtToBook(buf, fileName) {
    let text;
    try { text = new TextDecoder('utf-8', { fatal: true }).decode(buf); }
    catch (e) { text = new TextDecoder('windows-1252').decode(buf); }
    text = text.replace(/\r\n?/g, '\n');

    // A Project Gutenberg file: keep only the book between its markers.
    const start = text.match(/\*\*\* ?START OF (THE|THIS) PROJECT GUTENBERG[^\n]*\n/i);
    if (start) text = text.substring(start.index + start[0].length);
    const end = text.match(/\*\*\* ?END OF (THE|THIS) PROJECT GUTENBERG/i);
    if (end) text = text.substring(0, end.index);

    text = text.replace(/_([^_\n]+)_/g, '$1');
    const paragraphs = [];
    for (const block of text.split(/\n\s*\n/)) {
        const lines = block.split('\n').map(l => l.trim()).filter(Boolean);
        if (!lines.length) continue;
        // Short lines (verse, lists) keep their breaks; prose is re-joined.
        if (lines.length > 1 && Math.max(...lines.map(l => l.length)) < 45) paragraphs.push(...lines);
        else paragraphs.push(lines.join(' ').replace(/\s+/g, ' '));
    }
    return { title: fileName.replace(/\.[^.]+$/, '').replace(/[_-]+/g, ' '), paragraphs };
}

// ---- EPUB: a ZIP of XHTML pages in the order its OPF spine gives ----

async function epubToBook(buf) {
    const zip = readZip(buf);
    const container = await zip.text('META-INF/container.xml');
    if (!container) throw new Error('Not an EPUB (no container.xml).');
    const cdoc = new DOMParser().parseFromString(container, 'application/xml');
    const rootfile = cdoc.querySelector('rootfile');
    const opfPath = rootfile && rootfile.getAttribute('full-path');
    if (!opfPath) throw new Error('The EPUB does not say where its content is.');

    const opfText = await zip.text(opfPath);
    if (!opfText) throw new Error('The EPUB content list is missing.');
    if (zip.has('META-INF/encryption.xml')) throw new Error('This EPUB is protected (DRM).');
    const opf = new DOMParser().parseFromString(opfText, 'application/xml');
    const base = opfPath.includes('/') ? opfPath.substring(0, opfPath.lastIndexOf('/') + 1) : '';

    const byTag = (tag) => opf.getElementsByTagNameNS('*', tag)[0];
    const titleEl = byTag('title'), authorEl = byTag('creator');
    const title = titleEl ? titleEl.textContent.trim() : '';
    const author = authorEl ? authorEl.textContent.trim() : '';

    const manifest = {};
    for (const it of opf.getElementsByTagNameNS('*', 'item')) manifest[it.getAttribute('id')] = it.getAttribute('href');
    const paragraphs = [];
    if (title) paragraphs.push(title.toUpperCase());
    if (author) paragraphs.push('by ' + author);

    for (const ref of opf.getElementsByTagNameNS('*', 'itemref')) {
        const href = manifest[ref.getAttribute('idref')];
        if (!href) continue;
        const path = resolvePath(base, decodeURIComponent(href.split('#')[0]));
        const html = await zip.text(path);
        if (html) paragraphs.push(...htmlToParagraphs(html));
    }
    if (paragraphs.length < 3) throw new Error('No text found in this EPUB.');
    return { title: title || 'Book', paragraphs };
}

function resolvePath(base, rel) {
    const parts = (base + rel).split('/');
    const out = [];
    for (const p of parts) {
        if (p === '..') out.pop();
        else if (p !== '.' && p !== '') out.push(p);
    }
    return out.join('/');
}

function htmlToParagraphs(html) {
    const doc = new DOMParser().parseFromString(html, 'text/html');
    doc.querySelectorAll('script,style,head,svg,img').forEach(n => n.remove());
    const BLOCK = /^(P|DIV|H[1-6]|LI|BLOCKQUOTE|PRE|TR|SECTION|ARTICLE|HEADER|FOOTER|DD|DT|FIGCAPTION|TABLE|UL|OL|HR)$/;
    let text = '';
    (function walk(n) {
        for (const c of n.childNodes) {
            if (c.nodeType === 3) { text += c.nodeValue; continue; }
            if (c.nodeType !== 1) continue;
            if (c.tagName === 'BR') { text += '\n'; continue; }
            const blk = BLOCK.test(c.tagName);
            if (blk) text += '\n';
            walk(c);
            if (blk) text += '\n';
        }
    })(doc.body || doc.documentElement);
    return text.split('\n').map(s => s.replace(/\s+/g, ' ').trim()).filter(Boolean);
}

// A small ZIP reader: the central directory says where each file is; stored
// files are copied, deflated ones go through the browser's own inflater.
function readZip(buf) {
    const dv = new DataView(buf);
    let eocd = -1;
    for (let i = buf.byteLength - 22; i >= Math.max(0, buf.byteLength - 65557); i--) {
        if (dv.getUint32(i, true) === 0x06054b50) { eocd = i; break; }
    }
    if (eocd < 0) throw new Error('Not a ZIP/EPUB file.');
    const count = dv.getUint16(eocd + 10, true);
    let off = dv.getUint32(eocd + 16, true);
    const entries = new Map();
    const dec = new TextDecoder();
    for (let n = 0; n < count && off + 46 <= buf.byteLength; n++) {
        if (dv.getUint32(off, true) !== 0x02014b50) break;
        const method = dv.getUint16(off + 10, true);
        const csize = dv.getUint32(off + 20, true);
        const nameLen = dv.getUint16(off + 28, true);
        const extraLen = dv.getUint16(off + 30, true);
        const commentLen = dv.getUint16(off + 32, true);
        const local = dv.getUint32(off + 42, true);
        const name = dec.decode(new Uint8Array(buf, off + 46, nameLen));
        entries.set(name, { method, csize, local });
        off += 46 + nameLen + extraLen + commentLen;
    }

    async function bytes(name) {
        const e = entries.get(name);
        if (!e) return null;
        const lnl = dv.getUint16(e.local + 26, true), lel = dv.getUint16(e.local + 28, true);
        const data = new Uint8Array(buf, e.local + 30 + lnl + lel, e.csize);
        if (e.method === 0) return data;
        if (e.method !== 8) throw new Error('Unsupported compression in the EPUB.');
        if (typeof DecompressionStream === 'undefined') throw new Error('This browser cannot unpack EPUB files; use TXT.');
        const stream = new Blob([data]).stream().pipeThrough(new DecompressionStream('deflate-raw'));
        return new Uint8Array(await new Response(stream).arrayBuffer());
    }

    return {
        has: (name) => entries.has(name),
        bytes,
        text: async (name) => { const b = await bytes(name); return b ? new TextDecoder('utf-8').decode(b) : null; }
    };
}

loadBookLibrary();
