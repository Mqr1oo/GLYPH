"""Build offline Romanian resource points and eight e-paper pocket references.
python -m pip install osmium
python tools/rescue.py romania.osm.pbf GLYPH-Field.zip
"""
import sys
import struct
import zipfile
import osmium

SOURCES = [
    "https://www.redcross.org/take-a-class/first-aid/performing-first-aid/first-aid-steps",
    "https://www.redcross.org/get-help/how-to-prepare-for-emergencies/types-of-emergencies/earthquake.html",
    "https://www.redcross.org/get-help/how-to-prepare-for-emergencies/types-of-emergencies/flood.html",
    "https://www.redcross.org/get-help/how-to-prepare-for-emergencies/types-of-emergencies/fire/if-a-fire-starts.html",
    "https://www.who.int/news-room/questions-and-answers/item/heatwaves-how-to-stay-cool",
    "https://www.redcross.org/get-help/how-to-prepare-for-emergencies/types-of-emergencies/winter-storm.html",
    "https://home.nps.gov/articles/gtgemergencyplan.htm",
    "https://www.gov.uk/guidance/the-highway-code/annex-7-first-aid-on-the-road",
    "https://europa.eu/youreurope/citizens/travel/security-and-emergencies/emergency/index_en.htm"
]
BOOKS = [
    ("Prim ajutor", 0, "Verifica siguranta locului. Verifica daca persoana raspunde, respira normal sau are o hemoragie grava. Cere ajutor la 112. Urmeaza indicatiile dispecerului si actioneaza in limitele pregatirii tale."),
    ("Cutremur", 1, "In interior, coboara aproape de podea, protejeaza capul si gatul sub o masa solida si tine-te de ea. Stai departe de ferestre. Dupa seism asteapta-te la replici."),
    ("Inundatii", 2, "Urmareste avertizarile si instructiunile de evacuare. Cauta teren mai inalt fara sa traversezi zone inundate. Nu intra in apa de viitura pe jos sau cu masina."),
    ("Incendiu", 3, "La incendiu in locuinta, iesi pe o cale sigura, ramai afara si suna la 112. Nu te intoarce dupa obiecte. Spune pompierilor daca lipseste cineva."),
    ("Caldura si frig", 4, "La canicula cauta un loc racoros si evita efortul in orele fierbinti. Inaintea vremii severe de iarna pregateste apa, alimente si medicamente. Cauta adapost si evita deplasarile periculoase."),
    ("Ratat pe munte", 6, "Opreste-te si verifica locul pe harta. Daca ai cerut ajutor, transmite coordonatele, ora si reperele. Ramai acolo daca nu exista pericol imediat. Semnalizeaza prezenta."),
    ("Accident rutier", 7, "Verifica traficul si pericolele inainte sa te apropii. Suna la 112. Transmite drumul, directia, reperul, riscurile si numarul persoanelor. Urmeaza indicatiile operatorului."),
    ("Comunicatii", 8, "In UE apeleaza 112 pentru urgente. Pregateste pozitia, ora si situatia. GLYPH nu apeleaza 112. SOS radio depinde de receptie. Pe canalul public pozitia este vizibila. Un ACK radio nu confirma ca vine ajutor.")
]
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
        for i, (title, ref, body) in enumerate(BOOKS):
            z.writestr(f"books/0{i+1} {title}.txt", title.upper()+" / UE 112\n\n"+body+
                       "\n\nOrientativ. Prioritate au autoritatile locale.\n"+SOURCES[ref]+
                       ("\n"+SOURCES[5] if ref == 4 else "")+"\n")
        z.writestr("GLYPH/FIELD.txt", """Romania. (c) OpenStreetMap contributors via Geofabrik.
https://www.openstreetmap.org/copyright
Derived database ODbL 1.0 https://opendatacommons.org/licenses/odbl/1-0/
https://download.geofabrik.de/europe/romania.html
Point or approximate building center. Access, water, hours and availability unverified.
""")
