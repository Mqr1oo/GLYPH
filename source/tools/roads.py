"""python -m pip install osmium && python tools/roads.py romania.osm.pbf GLYPH-Romania.zip"""
import sys
import struct
import zipfile
from collections import defaultdict, Counter
from math import floor
import osmium

KINDS = {tag: i for i, tags in enumerate((
    "motorway trunk primary secondary motorway_link trunk_link primary_link secondary_link",
    "tertiary tertiary_link residential unclassified living_street service road pedestrian",
    "track path footway steps cycleway bridleway"), 1) for tag in tags.split()}
RECORD = struct.Struct("<B4H")


class Roads(osmium.SimpleHandler):
    def __init__(self):
        super().__init__()
        self.cells = defaultdict(lambda: defaultdict(bytearray))
        self.stats = Counter()

    def line(self, side, kind, a, b):
        x, y = a
        u, v = b
        i, j = floor(x), floor(y)
        # Split at tile edges, including degree boundaries.
        if i != floor(u) or j != floor(v):
            cuts = {0, 1}
            for p, q in ((x, u), (y, v)):
                for edge in range(floor(min(p, q))+1, floor(max(p, q))+1):
                    cuts.add((edge-p)/(q-p))
            prev = a
            for t in sorted(cuts)[1:]:
                end = x+(u-x)*t, y+(v-y)*t
                self.add(side, kind, floor((prev[0]+end[0])/2),
                         floor((prev[1]+end[1])/2), *prev, *end)
                prev = end
        else:
            self.add(side, kind, i, j, x, y, u, v)

    def add(self, side, kind, i, j, x, y, u, v):
        pts = (round((x-i)*65535), round((y-j)*65535),
               round((u-i)*65535), round((v-j)*65535))
        if pts[:2] == pts[2:]:
            return
        block = self.cells[side, i//side, j//side]
        block[(j%side)*side+i%side].extend(RECORD.pack(kind, *pts))
        self.stats[side, kind] += 1

    def way(self, way):
        kind = KINDS.get(way.tags.get("highway"))
        if not kind or way.tags.get("area") == "yes" or way.tags.get("access") in ("private", "no"):
            return
        prev = None
        for node in way.nodes:
            if not node.location.valid():
                prev = None
                continue
            point = node.lon, node.lat
            if prev:
                for side in ((50, 10) if kind == 1 else (50,)):
                    self.line(side, kind, (prev[0]*side, prev[1]*side),
                              (point[0]*side, point[1]*side))
            prev = point

    def save(self, path):
        with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED, compresslevel=2) as z:
            for (side, x, y), cells in sorted(self.cells.items()):
                data = bytearray(struct.pack("<4shh", b"GLR1", y, x))
                data.extend(bytes(4*(side*side+1)))
                for k in range(side*side+1):
                    struct.pack_into("<I", data, 8+k*4, len(data))
                    cell = cells.get(k, b"")
                    if len(cell) > 900000:
                        raise ValueError((x, y, k))
                    data.extend(cell)
                prefix = "R" if side == 50 else "M"
                z.writestr(f"GLYPH/{prefix}{y:02}E{x:03}.GLR", data)
            z.writestr("GLYPH/ROADS.txt", """Romania roads | (c) OpenStreetMap contributors
Derived database under ODbL 1.0 https://opendatacommons.org/licenses/odbl/1-0/
https://www.openstreetmap.org/copyright
https://download.geofabrik.de/europe/romania.html
Conversion: https://github.com/Mqr1oo/GLYPH/blob/main/source/tools/roads.py
Merge GLYPH/ at SD root. Map B: 200m and 1km streets, dashed paths.
5km and 20km main roads. No street names. Access and conditions unverified.
""")


if __name__ == "__main__":
    roads = Roads()
    roads.apply_file(sys.argv[1], locations=True, idx="flex_mem")
    print(roads.stats)
    roads.save(sys.argv[2])
