#!/usr/bin/env python3
"""Publish a compiled GLYPH build to the site.

Copies the two images the site serves and rewrites firmware.json to match:

  flasher/firmware.bin       merged 4 MB image, written over USB from offset 0
  flasher/firmware.app.bin   application image alone, downloaded by the device
                             itself when it updates over Wi-Fi
  flasher/firmware.json      version, sizes, SHA-256 of the app image, date

Usage
  python flasher/publish.py <build folder>

The build folder is where Arduino IDE puts "Sketch > Export Compiled Binary"
(<sketch>/build/esp32.esp32.esp32s3) or where arduino-cli --build-path points.
It must contain the application image (GLYPH_.ino.bin) and the merged image
(GLYPH_.ino.merged.bin); firmware.app.bin / firmware.bin are accepted too.

Nothing is written unless every check passes. The checks exist because each
one is a way a published build has already gone wrong:

  * the merged image must carry a partition table with TWO app slots - a
    "Huge APP / No OTA" build flashed over USB produces a device that can
    never update itself again;
  * the app image must be the one inside the merged image, so the cable and
    the Wi-Fi path install the same thing;
  * OS_VERSION must change whenever the image changes - two different builds
    under one version make the app say "up to date" when it is not.
"""

import datetime
import hashlib
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
SKETCH = os.path.join(REPO, 'Arduino', 'GLYPH_.ino')

ESP_MAGIC = 0xE9
APP_OFFSET = 0x10000
PART_TABLE = 0x8000


def die(msg):
    print('\nNOT PUBLISHED: ' + msg + '\n', file=sys.stderr)
    sys.exit(1)


def find(folder, *names):
    for n in names:
        p = os.path.join(folder, n)
        if os.path.isfile(p):
            return p
    return None


def app_partitions(merged):
    apps = []
    for o in range(PART_TABLE, PART_TABLE + 0x1000, 32):
        if merged[o:o + 2] != b'\xaa\x50':
            break
        if merged[o + 2] == 0x00:
            name = merged[o + 12:o + 28].split(b'\0')[0].decode('ascii', 'replace')
            size = int.from_bytes(merged[o + 8:o + 12], 'little')
            apps.append((name, size))
    return apps


def os_version():
    with open(SKETCH, encoding='utf-8') as f:
        m = re.search(r'OS_VERSION\s*=\s*"([^"]+)"', f.read())
    if not m:
        die('OS_VERSION not found in ' + SKETCH)
    v = m.group(1).strip()
    # DD.MM.YY, plus .N for a second build on the same day (03.10.26.2).
    if not re.fullmatch(r'\d{2}\.\d{2}\.\d{2}(\.\d{1,2})?', v):
        die('OS_VERSION "%s" is not DD.MM.YY[.N] - the app compares versions as dates.' % v)
    # The app reads "03.10.26" and "03.10.26.1" as the same build.
    if v.endswith('.1') and v.count('.') == 3:
        die('OS_VERSION "%s": the second build of a day is .2; .1 equals no suffix.' % v)
    return v


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        sys.exit(2)
    folder = sys.argv[1]

    app_p = find(folder, 'GLYPH_.ino.bin', 'firmware.app.bin')
    merged_p = find(folder, 'GLYPH_.ino.merged.bin', 'firmware.bin')
    if not app_p or not merged_p:
        die('expected GLYPH_.ino.bin and GLYPH_.ino.merged.bin in ' + folder)

    app = open(app_p, 'rb').read()
    merged = open(merged_p, 'rb').read()

    if len(app) < 65536 or app[0] != ESP_MAGIC:
        die(app_p + ' is not an ESP32 application image.')
    if len(merged) <= APP_OFFSET or merged[0] != ESP_MAGIC:
        die(merged_p + ' is not a merged image (bootloader at offset 0).')
    if merged[APP_OFFSET:APP_OFFSET + len(app)] != app:
        die('the application inside the merged image is not ' + os.path.basename(app_p)
            + '. They come from different builds.')

    apps = app_partitions(merged)
    if len(apps) < 2:
        die('the partition table has %d app slot(s): %s. A device flashed with it '
            'could never update itself. Select "Minimal SPIFFS (1.9MB APP with OTA)" '
            '(or keep Arduino/partitions.csv) and build again.' % (len(apps), apps))
    slot = min(size for _, size in apps)
    if len(app) > slot:
        die('the application (%d bytes) is larger than an update slot (%d bytes).'
            % (len(app), slot))

    version = os_version()
    sha = hashlib.sha256(app).hexdigest()

    meta_p = os.path.join(HERE, 'firmware.json')
    old = {}
    if os.path.isfile(meta_p):
        with open(meta_p, encoding='utf-8') as f:
            old = json.load(f)
    if old.get('version') == version and old.get('app_sha256') not in (None, sha):
        die('OS_VERSION is still %s but the image changed. Bump OS_VERSION in '
            'Arduino/GLYPH_.ino and build again.' % version)

    meta = {
        '_comment': [
            'Written by flasher/publish.py - do not edit by hand.',
            'version     OS_VERSION of the build (DD.MM.YY[.N]), what the device reports',
            'size        bytes of firmware.bin, the merged image written over USB',
            'app_size    bytes of firmware.app.bin, what the device downloads itself',
            'app_sha256  checked by the device before it switches to a downloaded image',
            'built       publication date, YYYY-MM-DD'
        ],
        'version': version,
        'size': len(merged),
        'app_size': len(app),
        'app_sha256': sha,
        'built': datetime.date.today().isoformat(),
        'notes': ''
    }
    if old.get('notes') and old.get('version') == version:
        meta['notes'] = old['notes']

    with open(os.path.join(HERE, 'firmware.app.bin'), 'wb') as f:
        f.write(app)
    with open(os.path.join(HERE, 'firmware.bin'), 'wb') as f:
        f.write(merged)
    with open(meta_p, 'w', encoding='utf-8', newline='\n') as f:
        json.dump(meta, f, indent=2)
        f.write('\n')

    man_p = os.path.join(HERE, 'manifest.json')
    if os.path.isfile(man_p):
        with open(man_p, encoding='utf-8') as f:
            man = json.load(f)
        man['version'] = version
        with open(man_p, 'w', encoding='utf-8', newline='\n') as f:
            json.dump(man, f, indent=2)
            f.write('\n')

    print('Published %s' % version)
    print('  firmware.bin      %8d bytes  (USB, %d app slots of %d KB)'
          % (len(merged), len(apps), slot // 1024))
    print('  firmware.app.bin  %8d bytes  (Wi-Fi, %d%% of a slot)'
          % (len(app), len(app) * 100 // slot))
    print('  sha256            %s' % sha)
    print('\nCommit flasher/ and push; the site picks it up on the next deploy.')


if __name__ == '__main__':
    main()
