"""Test the Field bundle before copying to FAT32."""
import struct
import zipfile
import sys
import math

with zipfile.ZipFile(sys.argv[1]) as z:
    assert z.testzip() is None
    assert b"ODbL" in z.read("GLYPH/FIELD.txt")
    guides = [n for n in z.namelist() if n.startswith("books/")]
    assert len(guides) == 24 and all(" EN " in n for n in guides)
    for name in guides:
        body = z.read(name).decode()
        assert "https://" in body and "112" in body
    total = 0
    for category in range(11):
        data = z.read(f"GLYPH/P{category:02}.GPO")
        magic, kind, n = struct.unpack_from("<4sII", data)
        assert magic == b"GPO1" and kind == category and 0 < n <= 500000
        assert len(data) == 12+8*n
        total += n
        ranges = []
        for y, x in struct.iter_unpack("<ii", data[12:]):
            lat, lon = y/1e6, x/1e6
            assert 42 < lat < 50 and 19 < lon < 31
            ranges.append(math.hypot((lat-44.43)*111, (lon-26.1)*79))
        if category in (0, 2):
            assert sorted(ranges)[4] < 15
    print(total, "points and", len(guides), "guides verified")
