"""Match every embedded row and label against the original map."""
from pathlib import Path
import struct
import re

header = Path("Arduino/glyph_political.h").read_text()
for i in range(2):
    raw = Path(f"test/atlas/political{i}.glp").read_bytes()
    text = header.split(f"political{i}[] = {{")[1].split("};")[0]
    buf = bytes(map(int, re.findall(r"[0-9]+", text)))
    assert buf[:12] == raw[:12]
    width, height, count = struct.unpack_from("<HHI", raw, 4)
    stride = (width+7)//8
    offsets = struct.unpack_from(f"<{height+1}H", buf, 12)
    restored = bytearray(buf[:12])
    for begin, end in zip(offsets, offsets[1:]):
        assert end >= begin and (end-begin)%2 == 0
        row = bytearray(stride)
        for k in range(begin, end, 2):
            row[buf[k]] = buf[k+1]
        restored.extend(row)
    restored.extend(buf[offsets[-1]:])
    assert restored == raw
    print(i, height, "rows and", count, "labels match")
