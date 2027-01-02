"""Validate a generated Europe ZIP: python test/atlas.py GLYPH-Europe.zip."""
import sys, zipfile, struct, collections
counts=collections.Counter()
with zipfile.ZipFile(sys.argv[1]) as z:
    for i,(w,h) in enumerate([(210,110),(945,770),(5040,3960)]):
        b=z.read("GLYPH/POL%d.GLP"%i)
        tag,width,height,n=struct.unpack_from("<4sHHI",b)
        assert tag==b'GLP1' and w==width and h==height and 0<n<5000
        start=12+((w+7)//8)*h
        assert len(b)==start+n*20
        labels=set()
        for x,y,t,label in struct.iter_unpack("<HHB15s",b[start:]):
            assert x<w and y<h and t<=2 and label[-1]==0
            labels.add(label.rstrip(b'\0'))
        assert [b'RO',b'ROMANIA',b'Brasov'][i] in labels
        if i==2: assert b'Alba Iulia' in labels
    names=[n for n in z.namelist() if n.endswith('.GLA')]
    assert len(set(names))==len(names)==66
    for name in names:
        b=z.read(name)
        magic,y,x=struct.unpack_from('<4shh',b)
        assert magic==b'GLA1' and name=='GLYPH/N%02d%s%03d.GLA'%(y,'W' if x<0 else 'E',abs(x))
        idx=struct.unpack_from('<1601I',b,8)
        assert idx[0]==6412 and idx[-1]==len(b)
        for k,(i,j) in enumerate(zip(idx,idx[1:])):
            assert 7442<=j-i<=7442+36000 and (j-i-7442)%9==0
            if k%40!=39:
                right=idx[k+1]
                for r in range(61):
                    assert b[i+122*r+120:i+122*r+122]==b[right+122*r:right+122*r+2]
            if k<1560: assert b[i+7320:i+7442]==b[idx[k+40]:idx[k+40]+122]
            counts.update(b[i+7442:j:9])
        if (y,x)==(40,20):
            def height(lat,lon):
                r=int((lat-y)*240); c=int((lon-x)*240)
                return struct.unpack_from('<h',b,idx[(r//60)*40+c//60]+2*(r%60*61+c%60))[0]
            print('Bucegi / Bucharest',height(45.445,25.457),height(44.43,26.10))
            assert height(45.445,25.457)>1900 and 30<height(44.43,26.10)<200
    assert set(counts)==set(range(1,7))
    for k,file in [(1,'water'),(2,'huts')]:
        assert counts[k]==len(z.read('sources/'+file+'.csv').splitlines())
    print('All blocks OK',counts)
