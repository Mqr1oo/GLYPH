"""Builds dashboard/books: public-domain adventure classics, cleaned for the
GLYPH e-ink reader (one paragraph per line, only Latin-1 characters)."""
import json
import os
import re
import unicodedata
import urllib.request

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'dashboard', 'books')

BOOKS = [
    (120,   'Treasure Island',                      'Robert Louis Stevenson'),
    (521,   'Robinson Crusoe',                      'Daniel Defoe'),
    (103,   'Around the World in Eighty Days',      'Jules Verne'),
    (18857, 'A Journey to the Centre of the Earth', 'Jules Verne'),
    (215,   'The Call of the Wild',                 'Jack London'),
    (2166,  "King Solomon's Mines",                 'H. Rider Haggard'),
    (139,   'The Lost World',                       'Arthur Conan Doyle'),
    (74,    'The Adventures of Tom Sawyer',         'Mark Twain'),
]

MAP = {
    '\u2018': "'", '\u2019': "'", '\u201a': "'", '\u201b': "'",
    '\u201c': '"', '\u201d': '"', '\u201e': '"', '\u00ab': '"', '\u00bb': '"',
    '\u2013': '-', '\u2014': '--', '\u2015': '--', '\u2012': '-', '\u2010': '-', '\u2011': '-',
    '\u2026': '...', '\u00a0': ' ', '\u2009': ' ', '\u200a': ' ', '\u2002': ' ', '\u2003': ' ',
    '\u0218': 'S', '\u0219': 's', '\u021a': 'T', '\u021b': 't', '\u015e': 'S', '\u015f': 's',
    '\u0162': 'T', '\u0163': 't', '\u0102': 'A', '\u0103': 'a', '\u0152': 'OE', '\u0153': 'oe',
    '\u2022': '*', '\u00ad': '',
}


def latin1(text):
    out = []
    for ch in text:
        if ch in MAP:
            out.append(MAP[ch])
        elif ord(ch) < 256:
            out.append(ch)
        else:
            base = ''.join(c for c in unicodedata.normalize('NFKD', ch) if not unicodedata.combining(c))
            out.append(base if base and all(ord(c) < 256 for c in base) else '')
    return ''.join(out)


def clean(raw):
    text = raw.replace('\r\n', '\n').replace('\r', '\n')
    m = re.search(r'\*\*\* ?START OF (THE|THIS) PROJECT GUTENBERG[^\n]*\n', text, re.I)
    if m:
        text = text[m.end():]
    m = re.search(r'\*\*\* ?END OF (THE|THIS) PROJECT GUTENBERG', text, re.I)
    if m:
        text = text[:m.start()]
    # Credits lines at the top ("Produced by ...", transcriber notes) name the
    # project; the licence allows the text only without those references.
    lines = [l for l in text.split('\n')
             if not re.search(r'gutenberg|produced by|transcriber|e-?text prepared', l, re.I)]
    text = '\n'.join(lines)
    text = re.sub(r'_([^_\n]+)_', r'\1', text)        # _italics_
    text = text.replace('_', '')
    text = re.sub(r'\[Illustration[^\]]*\]', '', text, flags=re.I)

    paras = []
    for block in re.split(r'\n\s*\n', text):
        lines = [l.strip() for l in block.split('\n') if l.strip()]
        if not lines:
            continue
        # A table of contents: drop the dot leaders and page numbers, keep one
        # entry per line.
        if any(re.search(r'(\.\s){3,}', l) for l in lines):
            paras.extend(re.sub(r'\s*(\.\s*){3,}\d*\s*$', '', l) for l in lines)
            continue
        if len(lines) == 1 and lines[0].lower() == 'cover':
            continue
        # Short lines in a block are a poem, a table or a list: keep the breaks.
        if len(lines) > 1 and max(len(l) for l in lines) < 45:
            paras.extend(lines)
        else:
            paras.append(' '.join(lines))
    body = '\n'.join(re.sub(r'\s+', ' ', p).strip() for p in paras)
    return latin1(body).strip() + '\n'


def slug(title):
    s = re.sub(r"[^A-Za-z0-9]+", '_', title).strip('_')
    return s[:48] + '.txt'


os.makedirs(OUT, exist_ok=True)
index = []
for num, title, author in BOOKS:
    url = 'https://www.gutenberg.org/cache/epub/%d/pg%d.txt' % (num, num)
    req = urllib.request.Request(url, headers={'User-Agent': 'GLYPH-book-builder/1.0'})
    raw = urllib.request.urlopen(req, timeout=60).read().decode('utf-8', errors='replace')
    body = clean(raw)
    data = body.encode('utf-8')
    name = slug(title)
    with open(os.path.join(OUT, name), 'wb') as f:
        f.write(data)
    index.append({'file': name, 'title': title, 'author': author, 'bytes': len(data)})
    print('%-40s %7d bytes' % (title, len(data)))

with open(os.path.join(OUT, 'index.json'), 'w', encoding='utf-8', newline='\n') as f:
    json.dump({
        'note': 'Public-domain texts, cleaned for the GLYPH reader: one paragraph per line, Latin-1 characters only. Built by tools/make_books.py.',
        'books': index,
    }, f, indent=2)
    f.write('\n')
print('total', sum(b['bytes'] for b in index))
