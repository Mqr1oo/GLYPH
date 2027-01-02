"""Validate a generated Romania archive, including a known central Bucharest tile."""
from pathlib import Path
import struct
import sys
import zipfile

total = 0
central = False
with zipfile.ZipFile(sys.argv[1]) as z:
    assert z.testzip() is None
    assert b"ODbL" in z.read("GLYPH/ROADS.txt")
    for path in z.namelist():
        if path == "GLYPH/ROADS.txt":
            continue
        data = z.read(path)
        magic, y, x = struct.unpack_from("<4shh", data)
        prefix = Path(path).name[0]
        side = {"R": 50, "M": 10}[prefix]
        assert magic == b"GLR1" and path == f"GLYPH/{prefix}{y:02}E{x:03}.GLR"
        offsets = struct.unpack_from(f"<{side*side+1}I", data, 8)
        assert offsets[0] == 12+side*side*4 and offsets[-1] == len(data)
        for a, b in zip(offsets, offsets[1:]):
            assert 0 <= b-a <= 900000 and (b-a)%9 == 0
        total += (len(data)-offsets[0])//9
        kinds = set(data[offsets[0]::9])
        assert kinds <= ({1, 2, 3} if side == 50 else {1})
        if path == "GLYPH/R44E026.GLR":
            k = 21*50+5
            central = set(data[offsets[k]:offsets[k+1]:9]) == {1, 2, 3}
assert central and total > 1000000
print(total, "segments verified")
