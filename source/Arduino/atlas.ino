// Each file has 40 x 40 indexed cells. Read only cells in view, sharing
// one 61 x 61 buffer between all relief blocks and their vector records.
#include "glyph_atlas_core.h"
bool drawAtlas(double lat,double lon,double scale,double cosL,int cx,int cy,int w,int h,int zoom) {
    if(!sdDetected || uploadBusy() || fileTransferBusy() || wifiOtaBusy() ||
       !(lat>=30 && lat<90 && lon>=-30 && lon<75 && scale>0 && cosL>0)) return false;
    const double sx=scale*cosL;
    int west=floor((lon-cx/sx)*4), east=floor((lon+cx/sx)*4);
    int south=floor((lat-cy/scale)*4), north=floor((lat+cy/scale)*4);
    if(east-west>11 || north-south>3) return false;
    auto *buf=(uint8_t*)malloc(7442);
    if(!buf) return false;
    bool ok=false;
    const int step=scale>4000?25:scale>1300?50:200;
    auto segment=[&](float x,float y,float X,float Y,int on,int off) {
        if(!glyphClipSegment(x,y,X,Y,0,20,w-1,h-1)) return;
        glyphPatternLine(lroundf(x),lroundf(y),lroundf(X),lroundf(Y),on,off,0,
            [&](int px,int py){display.drawPixel(px,py,GxEPD_BLACK);});
    };
    struct Mark { int x,y,value; };
    Mark marks[24];
    int count=0;
    auto mark=[&](int x,int y,int v) {
        if(x<12 || y<40 || x>=w-12 || y>=h-17 || count>=24) return;
        for(int k=0;k<count;k++) {
            if(abs(x-marks[k].x)<(v<0 && marks[k].value<0?12:30) && abs(y-marks[k].y)<13) {
                if(v<0 && marks[k].value>=0) marks[k]={x,y,v};
                return;
            }
        }
        marks[count++]={x,y,v};
    };
    acquireSD();
    File file;
    int oldX=-1000,oldY=-1000;
    for(int j=south;j<=north;j++) for(int i=west;i<=east;i++) {
        if(i< -120 || i>=300 || j<120 || j>=360) continue;
        const int X=(int)floor(i/40.0)*10,Y=(j/40)*10;
        if(X!=oldX || Y!=oldY) {
            if(file) file.close();
            oldX=X; oldY=Y;
            char path[36];
            snprintf(path,sizeof(path),"/GLYPH/N%02d%c%03d.GLA",Y,X<0?'W':'E',abs(X));
            file=SD.open(path,FILE_READ);
            if(!file) continue;
            if(file.read(buf,8)!=8 || memcmp(buf,"GLA1",4) ||
               glcI16(buf+4)!=Y || glcI16(buf+6)!=X) { file.close(); continue; }
        }
        if(!file) continue;
        const int k=(j-Y*4)*40+i-X*4;
        uint32_t offsets[2];
        if(!file.seek(8+k*4) || file.read((uint8_t*)offsets,8)!=8 ||
           !atlasRange(offsets[0],offsets[1],file.size()) ||
           !file.seek(offsets[0]) || file.read(buf,7442)!=7442) continue;
        ok=true;
        const float ox=cx+(.25*i-lon)*sx, oy=cy-(.25*j-lat)*scale;
        const float dx=sx/240,dy=scale/240;
        // The surface model is too coarse for 200 m. Prefer the route relief at that zoom.
        if(zoom!=ZOOM_NEAR && scale<18000) {
            for(int r=0;r<60;r++) {
                float y=oy-(r+.5f)*dy;
                if(y<20 || y-dy>=h) continue;
                for(int col=0;col<60;col++) {
                    float x=ox+(col+.5f)*dx;
                    if(x>=w || x+dx<0) continue;
                    auto *p=buf+2*(r*61+col);
                    atlasCell(glcI16(p),glcI16(p+2),glcI16(p+124),glcI16(p+122),step,
                        [&](int level,float ax,float ay,float bx,float by){
                            const bool index=level%(4*step)==0;
                            // Suppress alternating minor lines on steep slopes.
                            if(!index && level%(2*step)!=0 &&
                               (abs(glcI16(p)-glcI16(p+124))>1.5*step ||
                                abs(glcI16(p+2)-glcI16(p+122))>1.5*step)) return;
                            segment(x+ax*dx,y-ay*dy,x+bx*dx,y-by*dy,1,index?0:2);
                            if(index && level>0 && count<5) mark(x+ax*dx,y-ay*dy,level);
                        });
                }
            }
        }
        uint32_t remain=offsets[1]-offsets[0]-7442;
        while(remain) {
            const size_t n=remain>7380?7380:remain;
            if(file.read(buf,n)!=n) break;
            remain-=n;
            for(size_t a=0;a<n;a+=9) {
                const uint8_t *p=buf+a;
                float x=ox+glcU16(p+1)*(sx/262140.0),y=oy-glcU16(p+3)*(scale/262140.0);
                if(*p==1 || *p==2) {mark(lroundf(x),lroundf(y),-*p); continue;}
                if(*p<3 || *p>6) continue;
                float x2=ox+glcU16(p+5)*(sx/262140.0),y2=oy-glcU16(p+7)*(scale/262140.0);
                segment(x,y,x2,y2,*p==3?8:*p==4?3:1,*p<=4?3:0);
            }
        }
    }
    if(file) file.close();
    free(buf);
    u8g2Fonts.setFont(u8g2_font_5x7_tr);
    for(int k=0;k<count;k++) {
        int x=marks[k].x,y=marks[k].y,v=marks[k].value;
        const bool poi=v<0;
        display.fillRoundRect(x-(poi?5:11),y-5,poi?11:23,11,2,poi?GxEPD_BLACK:GxEPD_WHITE);
        u8g2Fonts.setForegroundColor(poi?GxEPD_WHITE:GxEPD_BLACK);
        u8g2Fonts.setBackgroundColor(poi?GxEPD_BLACK:GxEPD_WHITE);
        u8g2Fonts.setCursor(x-(poi?2:10),y+3);
        if(poi) u8g2Fonts.print(v==-1?"W":"H"); else u8g2Fonts.print(v);
    }
    u8g2Fonts.setForegroundColor(GxEPD_BLACK);
    u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
    return ok;
}
