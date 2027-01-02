#include "glyph_political.h"
// North-up, equirectangular overview. No routing or inferred position.
void renderPolitical(int zoom) {
    const int w=display.width()-30,h=GLASS_H-20;
    const bool live=liveGnssFix();
    double lat=0,lon=0;
    getGpsPosition(lat,lon);
    const bool fix=live && lat>=30 && lat<85 && lon>=-30 && lon<75;
    const bool route=!fix && kmlCacheValid && currentKmlOverlay!="";
    if(route) {
        lat=(kmlCacheMinLat+kmlCacheMaxLat)*.5;
        lon=(kmlCacheMinLon+kmlCacheMaxLon)*.5;
    }
    const bool centered=fix || (route && lat>=30 && lat<85 && lon>=-30 && lon<75);
    // A view, never a fix. No marker or coordinate is exported in preview.
    if(!centered) { lat=45.94;lon=24.97; }
    const int level=zoom-ZOOM_EUROPE;
    const int sx=level==0?2:level==1?9:48,sy=level==0?2:level==1?14:72;
    const int width=105*sx,height=55*sy,stride=(width+7)/8;
    const int px=lround((lon+30)*sx),py=lround((85-lat)*sy);
    const int left=level==0?(width-w)/2:constrain(px-w/2,0,width-w);
    const int top=level==0?height-h:constrain(py-h/2,0,height-h);
    const int ux=px-left,uy=py-top+20;
    mapHadFix=live || simActive;
    if(live){mapDrawnLat=lat;mapDrawnLon=lon;}
    mapDrawnAt=millis();mapDrawnScale=sy;
    // The standard header clears the entire display. Draw it before any pixels.
    String title=level==0?"EUROPE":level==1?"POLITICAL":"CITIES";
    if(!fix && level) title=centered?"KML MAP":"PREVIEW RO";
    else if(isRecording) title+=" REC";
    drawHeader(title,false);
    const bool busy=fileTransferBusy() || uploadBusy() || wifiOtaBusy();
    bool ok=false;
    const uint8_t *rom=level==0?political0:level==1?political1:nullptr;
    if(rom || (sdDetected && !busy)) {
        File f;
        uint8_t buf[640];
        if(rom) memcpy(buf,rom,12);
        else {
            acquireSD();
            f=SD.open("/GLYPH/POL2.GLP",FILE_READ);
            if(!f) f=SD.open("/GLYPH/GLYPH/POL2.GLP",FILE_READ);
            if(!f) f=SD.open("/POL2.GLP",FILE_READ);
        }
        if((rom || (f && f.read(buf,12)==12)) && memcmp(buf,"GLP1",4)==0 &&
           glcU16(buf+4)==width && glcU16(buf+6)==height && glcU16(buf+10)==0) {
            const int count=glcU16(buf+8),end=12+stride*height;
            ok=count<5000 && (rom || (f.size()==(size_t)(end+count*20) && f.seek(12+top*stride)));
            for(int y=0;y<h && ok;y++) {
                if(rom) {
                    const uint8_t *row=rom+12+2*(top+y);
                    memset(buf,0,stride);
                    for(int j=glcU16(row);j<glcU16(row+2);j+=2) buf[rom[j]]=rom[j+1];
                } else if(f.read(buf,stride)!=(size_t)stride){ok=false;break;}
                for(int x=0;x<w;x++){
                    int u=x+left;
                    if(u>=0 && u<width && (buf[u/8]&(128>>(u%8)))) display.drawPixel(x,y+20,GxEPD_BLACK);
                }
            }
            struct Rect { int x,y,width; };
            Rect labels[38];
            int used=0;
            if(fix) labels[used++]={ux-6,uy,12};
            if(ok && !rom) ok=f.seek(end);
            u8g2Fonts.setFont(u8g2_font_5x7_tr);
            for(int i=0;i<count && ok && used<38;) {
                int n=min(32,count-i);i+=n;
                if(rom) memcpy(buf,rom+glcU16(rom+12+2*height)+(i-n)*20,n*20);
                else if(f.read(buf,n*20)!=(size_t)n*20){ok=false;break;}
                for(int k=0;k<n && used<38;k++) {
                    uint8_t *p=buf+k*20;
                    int x=glcU16(p)-left,y=glcU16(p+2)-top+20;
                    if(x<1 || x>=w-1 || y<25 || y>GLASS_H-6 || p[4]>2 || !p[5]) continue;
                    char name[16];memcpy(name,p+5,15);name[15]=0;
                    const bool country=p[4]==0;
                    int size=u8g2Fonts.getUTF8Width(name)+(country?2:6);
                    int l=country?x-size/2:x-1;
                    if(l<1 || l+size>=w) continue;
                    const int anchorY=y;
                    // Keep the label for the city under the GPS ring. Shift only
                    // the text, never the dot that anchors it to the map.
                    if(fix && abs(y-uy)<11 && l<ux+9 && l+size+3>ux-6)
                        y=uy<38?uy+12:uy-12;
                    bool room=y>=25 && y<=GLASS_H-6;
                    for(int t=0;t<used;t++) {
                        Rect r=labels[t];
                        if(abs(y-r.y)<11 && l<r.x+r.width+3 && l+size+3>r.x){room=false;break;}
                    }
                    if(!room) continue;
                    labels[used++]={l,y,size};
                    display.fillRect(l,y-4,size,9,country?GxEPD_BLACK:GxEPD_WHITE);
                    if(!country && x>1 && x<w-2) display.fillCircle(x,anchorY,p[4]==1?2:1,GxEPD_BLACK);
                    u8g2Fonts.setForegroundColor(country?GxEPD_WHITE:GxEPD_BLACK);
                    u8g2Fonts.setBackgroundColor(country?GxEPD_BLACK:GxEPD_WHITE);
                    u8g2Fonts.setCursor(l+(country?1:5),y+3);u8g2Fonts.print(name);
                }
            }
        }
        if(f) f.close();
    }
    u8g2Fonts.setForegroundColor(GxEPD_BLACK);
    u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
    if(!ok) {
        display.fillRect(0,20,w,h,GxEPD_WHITE);
        u8g2Fonts.setFont(u8g2_font_6x12_tf);
        u8g2Fonts.setCursor(8,64);
        u8g2Fonts.print(!sdDetected?"Insert microSD":busy?"SD busy":"Check /GLYPH/POL2.GLP");
        u8g2Fonts.setCursor(8,85);u8g2Fonts.print("Files > Maps > Europe");
    } else if(fix && ux>=0 && ux<w && uy>=20 && uy<GLASS_H) {
        display.fillCircle(ux,uy,5,GxEPD_WHITE);
        display.drawCircle(ux,uy,4,GxEPD_BLACK);
        display.fillCircle(ux,uy,2,GxEPD_BLACK);
    }
    display.drawLine(w,20,w,GLASS_H,GxEPD_BLACK);
    drawSidebarBtn(w+15,37,"A","EXT");
    drawSidebarBtn(w+15,72,"C","KML");
    drawSidebarBtn(w+15,107,"B",level==0?"EU":level==1?"POL":"CITY");
}
