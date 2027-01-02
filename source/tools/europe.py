"""Build GLYPH/ for a FAT32 card. Python 3, numpy, Pillow.
Usage: python tools/europe.py DIRECTORY [--download]
All positions WGS84. Sources and attribution are included in the exported ZIP.
"""
from pathlib import Path
from collections import defaultdict
import argparse, csv, datetime, json, math, struct, subprocess, zipfile
import numpy as np
from PIL import Image

GEBCO='https://oceania.generic-mapping-tools.org/server/earth/earth_gebco/earth_gebco_15s_p/'
NE='https://raw.githubusercontent.com/nvkelso/natural-earth-vector/master/geojson/'
LAYERS=['admin_0_boundary_lines_land','admin_1_states_provinces_lines','coastline','rivers_lake_centerlines']
TILES=[(y,x) for y in range(30,90,10) for x in range(-30,80,10)]
def key(y,x):
    return 'N%02d%s%03d'%(y,'E' if x>=0 else 'W',abs(x))
def source(y,x):
    return key(y,x)+'.earth_gebco_15s_p.jp2'

def fetch(root):
    def get(name,url,*opts):
        p=root/name
        if p.exists() and p.stat().st_size: return
        tmp=p.with_suffix('.part')
        subprocess.run(['curl','-fsSL','--retry','3','--compressed','-A',
            'GLYPH-Field/1.3.2 (https://github.com/Mqr1oo/GLYPH)',url,*opts,'-o',str(tmp)],check=True)
        tmp.replace(p)
    for y,x in TILES: get(source(y,x),GEBCO+source(y,x))
    for k in LAYERS+['admin_0_countries','populated_places_simple']:
        name='ne_10m_'+k+'.geojson'
        get(name,NE+name)
    for name,tags in [('water','["amenity"="drinking_water"]["access"!~"^(private|no)$"]["drinking_water"!="no"]'),
                      ('huts','["tourism"~"^(alpine_hut|wilderness_hut)$"]["access"!~"^(private|no)$"]')]:
        query='[out:csv(::lat,::lon;false;",")][timeout:180];node'+tags+'(30,-30,85,75);out;'
        get(name+'.csv','https://overpass-api.de/api/interpreter','-G','--data-urlencode','data='+query)

# Cell is 1/4 degree. Unsigned 16-bit offsets from SW corner.
def vectors(root):
    cells=defaultdict(bytearray)
    def record(kind,x,y,X,Y):
        i,j=math.floor((x+X)*2),math.floor((y+Y)*2)
        if not (-120<=i<300 and 120<=j<360): return
        def enc(a,b): return min(65535,max(0,round((4*a-b)*65535)))
        cells[i,j]+=struct.pack('<B4H',kind,enc(x,i),enc(y,j),enc(X,i),enc(Y,j))
    for kind,name in enumerate(['water','huts'],1):
        with (root/(name+'.csv')).open() as f:
            n=0
            for y,x in csv.reader(f):
                record(kind,float(x),float(y),float(x),float(y)); n+=1
            if not n: raise ValueError('Empty '+name)
            print(name,n,flush=True)
    for kind,name in enumerate(LAYERS,3):
        data=json.loads((root/('ne_10m_'+name+'.geojson')).read_text(encoding='utf8'))
        for feat in data['features']:
            g=feat['geometry']
            if not g: continue
            lines=[g['coordinates']] if g['type']=='LineString' else g['coordinates']
            for pts in lines:
                for (x,y),(X,Y) in zip(pts,pts[1:]):
                    if max(y,Y)<30 or max(x,X)<-30 or min(x,X)>=75 or abs(X-x)>180: continue
                    cuts=[0,1]
                    for a,b in [(4*x,4*X),(4*y,4*Y)]:
                        for k in range(math.floor(min(a,b))+1,math.ceil(max(a,b))):
                            cuts.append((k-a)/(b-a))
                    cuts.sort()
                    for a,b in zip(cuts,cuts[1:]):
                        if b>a: record(kind,x+a*(X-x),y+a*(Y-y),x+b*(X-x),y+b*(Y-y))
    print('max bytes',max(map(len,cells.values())),flush=True)
    return cells

def encode(root,cells):
    out=root/'GLYPH'
    out.mkdir(exist_ok=True)
    from functools import lru_cache
    @lru_cache(maxsize=13)
    def load(y,x):
        with Image.open(root/source(y,x)) as im:
            if im.size!=(2400,2400) or im.mode!='I;16': raise ValueError(im.size)
            # Pillow shifts signed 16-bit JPEG2000 samples into unsigned space.
            z=np.asarray(im).astype(np.int32)-32768
            if not np.isfinite(z).all(): raise ValueError(source(y,x))
            return np.rint(z[::-1]).clip(-11000,9000).astype('<i2')
    for y,x in TILES:
        # Keep a sample from the adjacent tile so contours cross seams.
        z=np.pad(load(y,x),((0,1),(0,1)),mode='edge')
        if x+10<80: z[:-1,-1]=load(y,x+10)[:,0]
        if y+10<90: z[-1,:-1]=load(y+10,x)[0,:]
        if x+10<80 and y+10<90: z[-1,-1]=load(y+10,x+10)[0,0]
        target=out/(key(y,x)+'.GLA')
        with target.open('wb') as f:
            f.write(struct.pack('<4shh',b'GLA1',y,x))
            f.write(bytes(1601*4))
            idx=[]
            for j in range(40):
                for i in range(40):
                    idx.append(f.tell())
                    h=z[j*60:j*60+61,i*60:i*60+61]
                    # Sea depths are not portrayed on this land map.
                    f.write(h.clip(min=-100).astype('<i2').tobytes())
                    f.write(cells.get((x*4+i,y*4+j),b''))
            idx.append(f.tell())
            f.seek(8); f.write(struct.pack('<1601I',*idx))
        print(target.name,idx[-1],flush=True)

def political(root):
    # Three monochrome bitplanes and a separate, priority-ordered label
    # table. The device reads only the visible rows, then places labels.
    from PIL import ImageDraw
    import unicodedata
    def features(name):
        return json.loads((root/('ne_10m_'+name+'.geojson')).read_text(encoding='utf8'))['features']
    def ascii_name(s):
        return unicodedata.normalize('NFKD',s).encode('ascii','ignore')[:14]
    countries=[]
    for f in features('admin_0_countries'):
        p=f['properties']
        if p['LABEL_X'] is not None and p['LABEL_Y'] is not None:
            countries.append((p['POP_EST'],p['LABEL_X'],p['LABEL_Y'],p['ISO_A2_EH'],p['NAME']))
    towns=[]
    for f in features('populated_places_simple'):
        p=f['properties']
        name=p['nameascii']
        if p['iso_a2']=='RO':
            name={'Alba Lulia':'Alba Iulia','Rimnicu Vilcea':'Ramnicu Valcea','Tirgu Mures':'Targu Mures',
                  'Sfintu-Gheorghe':'Sf. Gheorghe','Miercurea Cuic':'Miercurea Ciuc',
                  'Bucharest':'Bucuresti'}.get(name,name)
        towns.append((p['adm0cap'],p['pop_max'],p['longitude'],p['latitude'],name))
    for level,(sx,sy) in enumerate([(2,2),(9,14),(48,72)]):
        w,h=105*sx,55*sy
        def pos(x,y): return (round((x+30)*sx),round((85-y)*sy))
        img=Image.new('1',(w,h))
        draw=ImageDraw.Draw(img)
        for k in ([1,0,2] if level==2 else [0,2]):
            if k==1:
                regions=Image.new('1',(w,h))
                pen=ImageDraw.Draw(regions)
            else: pen=draw
            for feat in features(LAYERS[k]):
                geom=feat['geometry']
                if not geom: continue
                lines=[geom['coordinates']] if geom['type']=='LineString' else geom['coordinates']
                for line in lines:
                    pts=[]
                    for x,y in line:
                        if pts and abs(pos(x,y)[0]-pts[-1][0])>180*sx:
                            if len(pts)>1: pen.line(pts,1)
                            pts=[]
                        pts.append(pos(x,y))
                    if len(pts)>1: pen.line(pts,1)
            if k==1:
                a=np.array(regions)
                yy,xx=np.nonzero(a)
                a[yy,xx]=(xx+2*yy)%5<2
                img=Image.fromarray(a)
                draw=ImageDraw.Draw(img)
        labels=[]
        def add(x,y,t,name):
            px,py=pos(x,y)
            if 0<=px<w and 0<=py<h and name and name!='-99':
                labels.append(struct.pack('<HHB15s',px,py,t,ascii_name(name)))
        if level!=2:
            for pop,x,y,code,name in sorted(countries,reverse=True):
                if pop>200000: add(x,y,0,code if not level else name.upper())
        if level:
            for cap,pop,x,y,name in sorted(towns,reverse=True):
                if level==2 or cap or pop>700000: add(x,y,1 if cap else 2,name)
        with (root/'GLYPH'/('POL%d.GLP'%level)).open('wb') as f:
            f.write(struct.pack('<4sHHI',b'GLP1',w,h,len(labels)))
            f.write(img.tobytes())
            f.write(b''.join(labels))
        print('political',level,w,h,len(labels),flush=True)

def pack(root):

    notes='''GLYPH Europe / firmware 02.01.27.4 or newer
Copy GLYPH to the root of the microSD. Use B on Map to change scale.
EU = overview with country codes, POL = country names and major cities,
CITY = cities and regional lines. 5KM / 20KM = local relief with POIs.
Approximate regional overview only. Not a street map. Boundaries are generalized.
W = reported drinking water. H = alpine or wilderness hut. Neither water quality
nor availability, opening, access, capacity or safety is verified. Check locally.
Terrain view: national borders have long dashes, regional borders short dashes.
Political view: national borders are solid. City labels are selected and abbreviated.
Coastlines and rivers are generalized. Place names use ASCII, with corrections in Romania.
Data rectangle 30 N to 90 N, 30 W to 75 E. POI extract through 85 N.
Elevation: GEBCO Compilation Group (2025), GEBCO_2025 Grid, via GMT
earth_gebco_15s_p, 15 arc seconds. Adapted for land display. Not for marine navigation.
https://www.gebco.net/data-products/gridded-bathymetry/terms-of-use
https://www.generic-mapping-tools.org/remote-datasets/earth-gebco.html
Lines: Natural Earth, 1:10m. https://www.naturalearthdata.com/
POIs: © OpenStreetMap contributors. https://www.openstreetmap.org/copyright
The extracted POI database is offered under ODbL 1.0.
https://opendatacommons.org/licenses/odbl/1-0/
Builder and source queries: https://github.com/Mqr1oo/GLYPH/blob/main/source/tools/europe.py
'''
    with zipfile.ZipFile(root/'GLYPH-Europe.zip','w',zipfile.ZIP_DEFLATED,compresslevel=5) as z:
        z.writestr('GLYPH/README.txt',notes+'Built '+datetime.date.today().isoformat()+'\n')
        for y,x in TILES:
            name='GLYPH/'+key(y,x)+'.GLA'
            z.write(root/name,name)
        for level in range(3):
            name='GLYPH/POL%d.GLP'%level
            z.write(root/name,name)
        for name in ['water.csv','huts.csv']: z.write(root/name,'sources/'+name)
def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('directory',type=Path)
    parser.add_argument('--download',action='store_true')
    args=parser.parse_args()
    root=args.directory
    root.mkdir(exist_ok=True,parents=True)
    if args.download: fetch(root)
    encode(root,vectors(root))
    political(root)
    pack(root)

if __name__=='__main__': main()
