#!/usr/bin/env python3
"""Makes GLYPH's offline map: a PMTiles archive of OpenStreetMap vector tiles
(the Protomaps basemap, ODbL, "(c) OpenStreetMap contributors").

    python tools/make-maps.py

The whole world to zoom 6 (countries, cities, main roads, water, forests),
about 45 MB, into mobile/maps/world.pmtiles. It ships inside the Android app
(plugins/withGlyphWeb.js), so the map works with no internet anywhere.

The tiles are cut from the newest Protomaps daily build of the planet with
the pmtiles tool (github.com/protomaps/go-pmtiles), which reads only the part
of the planet it needs. The tool is downloaded into tools/.cache on first use.
"""

import datetime as dt
import hashlib
import json
import os
import platform
import subprocess
import sys
import urllib.request
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CACHE = os.path.join(ROOT, 'tools', '.cache')
PMTILES_VERSION = '1.31.2'
BUILDS = 'https://build.protomaps.com/'
WORLD_MAXZOOM = 6
UA = {'User-Agent': 'glyph-make-maps'}   # Python's default one is turned away (403)


def download(url, path):
    if not os.path.exists(path):
        os.makedirs(os.path.dirname(path), exist_ok=True)
        print('Downloading', url)
        data = urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=600).read()
        with open(path, 'wb') as f:
            f.write(data)
    return path


def pmtiles_tool():
    exe = os.path.join(CACHE, 'pmtiles.exe' if os.name == 'nt' else 'pmtiles')
    if os.path.exists(exe):
        return exe
    system = {'Windows': 'Windows', 'Linux': 'Linux', 'Darwin': 'Darwin'}[platform.system()]
    arch = 'arm64' if platform.machine().lower() in ('arm64', 'aarch64') else 'x86_64'
    ext = 'zip' if system != 'Linux' else 'tar.gz'
    url = ('https://github.com/protomaps/go-pmtiles/releases/download/v%s/go-pmtiles_%s_%s_%s.%s'
           % (PMTILES_VERSION, PMTILES_VERSION, system, arch, ext))
    archive = download(url, os.path.join(CACHE, os.path.basename(url)))
    if ext == 'zip':
        with zipfile.ZipFile(archive) as z, z.open(os.path.basename(exe)) as src, open(exe, 'wb') as dst:
            dst.write(src.read())
    else:
        import tarfile
        with tarfile.open(archive) as t, t.extractfile('pmtiles') as src, open(exe, 'wb') as dst:
            dst.write(src.read())
        os.chmod(exe, 0o755)
    return exe


_build = None


def latest_build():
    """The newest daily planet build (they appear a day or so late)."""
    global _build
    if _build:
        return _build
    day = dt.date.today()
    for _ in range(14):
        url = BUILDS + day.strftime('%Y%m%d') + '.pmtiles'
        try:
            if urllib.request.urlopen(urllib.request.Request(url, method='HEAD', headers=UA), timeout=30).status == 200:
                _build = url
                return url
        except Exception:
            pass
        day -= dt.timedelta(days=1)
    sys.exit('No Protomaps build found in the last two weeks at ' + BUILDS)


def extract(out, maxzoom):
    cmd = [pmtiles_tool(), 'extract', latest_build(), out, '--maxzoom=%d' % maxzoom]
    print(' '.join(cmd))
    subprocess.run(cmd, check=True)


def sha256(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for block in iter(lambda: f.read(1 << 20), b''):
            h.update(block)
    return h.hexdigest()


def describe(path, extra=None):
    info = {'source': latest_build(), 'bytes': os.path.getsize(path), 'sha256': sha256(path)}
    info.update(extra or {})
    with open(path[:-len('.pmtiles')] + '.json', 'w', encoding='utf-8', newline='\n') as f:
        json.dump(info, f, indent=2, ensure_ascii=False)
        f.write('\n')
    print('%s: %.1f MB' % (os.path.relpath(path, ROOT), info['bytes'] / 1048576))
    return info


def main():
    out = os.path.join(ROOT, 'mobile', 'maps', 'world.pmtiles')
    os.makedirs(os.path.dirname(out), exist_ok=True)
    extract(out, WORLD_MAXZOOM)
    describe(out, {'maxzoom': WORLD_MAXZOOM})


if __name__ == '__main__':
    main()
