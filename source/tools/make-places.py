#!/usr/bin/env python3
"""Makes dashboard/places/places.txt: every town and village in the world with
at least 500 people, for finding a place with no internet (route planning in
the app). Source: GeoNames cities500 (CC BY 4.0, https://www.geonames.org).

    python tools/make-places.py

One place per line, most populous first (the order is the ranking), fields
separated by tabs:

    name  other names (";")  lat  lon  country code  region (or "")

Other names (the "Viena" and "Londra" people type for Wien and London) are
kept for places of at least ALT_MIN_POP people, in Latin script only. The
region is kept only where a country has more than one place of that name.
"""

import io
import os
import unicodedata
import urllib.request
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CACHE = os.path.join(ROOT, 'tools', '.cache')
OUT = os.path.join(ROOT, 'dashboard', 'places', 'places.txt')
DUMP = 'https://download.geonames.org/export/dump/'
ALT_MIN_POP = 100000
MAX_ALTS = 80
SKIP_CODES = {'PPLX', 'PPLH', 'PPLQ', 'PPLW', 'PPLCH'}


def fetch(name):
    path = os.path.join(CACHE, name)
    if not os.path.exists(path):
        os.makedirs(CACHE, exist_ok=True)
        print('Downloading', DUMP + name)
        req = urllib.request.Request(DUMP + name, headers={'User-Agent': 'glyph-make-places'})
        with open(path, 'wb') as f:
            f.write(urllib.request.urlopen(req, timeout=300).read())
    return path


def fold(s):
    s = unicodedata.normalize('NFD', s)
    return ''.join(c for c in s if unicodedata.category(c) != 'Mn').lower()


def latin(s):
    for c in s:
        if c.isalpha() and not ('LATIN' in unicodedata.name(c, '')):
            return False
    return True


def main():
    with zipfile.ZipFile(fetch('cities500.zip')) as z:
        rows = z.read('cities500.txt').decode('utf-8').splitlines()
    regions = {}
    for line in open(fetch('admin1CodesASCII.txt'), encoding='utf-8'):
        code, name, *_ = line.rstrip('\n').split('\t')
        regions[code] = name

    places = []
    for line in rows:
        f = line.split('\t')
        # Left out: parts of a city (Paris 15, London boroughs), and places
        # that are historical, abandoned or destroyed.
        if f[7] in SKIP_CODES:
            continue
        name, ascii_name, alts = f[1], f[2], f[3]
        lat, lon, cc, admin1, pop = float(f[4]), float(f[5]), f[8], f[10], int(f[14] or 0)
        if not name.strip():
            continue
        keep = []
        if pop >= ALT_MIN_POP:
            seen = {fold(name), fold(ascii_name)}
            for a in alts.split(','):
                a = a.strip()
                k = fold(a)
                if (2 <= len(a) <= 40 and k not in seen and latin(a)
                        and not any(ch.isdigit() for ch in a) and not (a.isupper() and len(a) <= 4)):
                    seen.add(k)
                    keep.append(a.replace(';', ' '))
                if len(keep) >= MAX_ALTS:
                    break
        elif fold(ascii_name) != fold(name):
            keep.append(ascii_name)
        places.append([name, keep, lat, lon, cc, admin1, pop])

    # Districts that GeoNames lists as places of their own ("Paris 15
    # Vaugirard", "Lyon 3e Arrondissement"): a numbered name whose city is
    # right there in the same country.
    import math
    import re
    numbered = re.compile(r'^(.*\S)\s+\d{1,2}(e|er|eme|ème)?(\s|$)')
    where = {}
    for p in places:
        where.setdefault((fold(p[0]), p[4]), []).append((p[2], p[3]))

    def near(a, b):
        dy = (a[0] - b[0]) * 111
        dx = (a[1] - b[1]) * 111 * math.cos(math.radians(a[0]))
        return dx * dx + dy * dy < 25 * 25

    def district(p):
        m = numbered.match(p[0])
        return bool(m) and any(near((p[2], p[3]), c) for c in where.get((fold(m.group(1)), p[4]), []))

    places = [p for p in places if not district(p)]

    # A region only where the name alone is ambiguous inside the country.
    count = {}
    for p in places:
        k = (fold(p[0]), p[4])
        count[k] = count.get(k, 0) + 1
    places.sort(key=lambda p: -p[6])

    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, 'w', encoding='utf-8', newline='\n') as out:
        for name, keep, lat, lon, cc, admin1, pop in places:
            region = regions.get(cc + '.' + admin1, '') if count[(fold(name), cc)] > 1 else ''
            # Three decimals is about 100 m: plenty for the end of a route.
            out.write('%s\t%s\t%.3f\t%.3f\t%s\t%s\n'
                      % (name, ';'.join(keep), lat, lon, cc, region))
    print('%s: %d places, %.1f MB' % (os.path.relpath(OUT, ROOT), len(places), os.path.getsize(OUT) / 1048576))


if __name__ == '__main__':
    main()
