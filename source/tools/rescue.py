"""Build offline Romanian resource points and eight e-paper pocket references.
python -m pip install osmium
python tools/rescue.py romania.osm.pbf GLYPH-Field.zip
"""
import sys
import struct
import zipfile
import json
from pathlib import Path
import osmium

GUIDES = json.loads((Path(__file__).resolve().parents[1]/"dashboard/guides-en.json").read_text(encoding="utf-8"))


def write_guides(z):
    for i, guide in enumerate(GUIDES, 1):
        title = guide["title"]
        body = title.upper()+" / EU 112\n\n"+guide["body"]+"\n\nFollow local emergency instructions.\n"
        z.writestr(f"books/{i:02} EN {title}.txt", body+"\n".join(guide["sources"])+"\n")


CATEGORIES = ["hospital", "clinic", "pharmacy", "fire_station", "police", "shelter",
              "drinking_water", "fuel", "station", "defibrillator", "rescue"]


class Points(osmium.SimpleHandler):
    def __init__(self):
        super().__init__()
        self.points = [set() for _ in CATEGORIES]

    def collect(self, obj, way=False):
        t = obj.tags
        kind = t.get("amenity") or t.get("healthcare")
        if t.get("emergency") in ("defibrillator", "mountain_rescue", "rescue_station"):
            kind = "defibrillator" if t["emergency"] == "defibrillator" else "rescue"
        elif t.get("railway") in ("station", "halt"):
            kind = "station"
        elif t.get("tourism") in ("alpine_hut", "wilderness_hut"):
            kind = "shelter"
        elif kind == "station":
            return
        if kind not in CATEGORIES or t.get("access") in ("no", "private"):
            return
        if way:
            if not obj.is_closed():
                return
            pts = [(n.lat, n.lon) for n in obj.nodes if n.location.valid()][:-1]
            if not pts:
                return
            lat, lon = (sum(x)/len(x) for x in zip(*pts))
        else:
            lat, lon = obj.location.lat, obj.location.lon
        self.points[CATEGORIES.index(kind)].add((round(lat*1e6), round(lon*1e6)))

    def node(self, obj):
        if len(obj.tags):
            self.collect(obj)

    def way(self, obj):
        self.collect(obj, True)


if __name__ == "__main__":
    data = Points()
    data.apply_file(sys.argv[1], locations=True, idx="flex_mem")
    with zipfile.ZipFile(sys.argv[2], "w", zipfile.ZIP_DEFLATED) as z:
        for i, group in enumerate(data.points):
            print(CATEGORIES[i], len(group))
            z.writestr(f"GLYPH/P{i:02}.GPO", struct.pack("<4sII", b"GPO1", i, len(group)) +
                       b"".join(struct.pack("<ii", *p) for p in sorted(group)))
        write_guides(z)
        z.writestr("GLYPH/FIELD.txt", """Romania. (c) OpenStreetMap contributors via Geofabrik.
https://www.openstreetmap.org/copyright
Derived database ODbL 1.0 https://opendatacommons.org/licenses/odbl/1-0/
https://download.geofabrik.de/europe/romania.html
Point or approximate building center. Access, water, hours and availability unverified.
""")
