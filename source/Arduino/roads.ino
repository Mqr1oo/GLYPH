// GLR1 tiles store only classified line segments. No text layer.
bool drawRoads(double lat,double lon,double scale,double cosL,int cx,int cy,int w,int h,int zoom) {
    if(!sdDetected || uploadBusy() || fileTransferBusy() || wifiOtaBusy() ||
       !(lat>=30 && lat<90 && lon>=-30 && lon<75 && scale>0 && cosL>0)) return false;
    const double sx=scale*cosL;
    const bool local=zoom==ZOOM_NEAR || zoom==ZOOM_MID;
    if(!local && zoom!=ZOOM_HILLS && zoom!=ZOOM_REGION) return false;
    const int side=local?50:10;
    int west=floor((lon-cx/sx)*side), east=floor((lon+cx/sx)*side);
    int south=floor((lat-cy/scale)*side), north=floor((lat+cy/scale)*side);
    if(east-west>11 || north-south>5) return false;
    auto *buf=(uint8_t*)malloc(1800);
    if(!buf) return false;
    bool ok=false;
    acquireSD();
    File file;
    int oldX=-1000,oldY=-1000;
    for(int j=south;j<=north;j++) for(int i=west;i<=east;i++) {
        const int X=floor(i/(double)side),Y=floor(j/(double)side);
        if(X!=oldX || Y!=oldY) {
            if(file) file.close();
            oldX=X; oldY=Y;
            char path[36];
            snprintf(path,sizeof(path),"/GLYPH/%c%02d%c%03d.GLR",local?'R':'M',Y,X<0?'W':'E',abs(X));
            file=SD.open(path,FILE_READ);
            if(!file) continue;
            if(file.read(buf,8)!=8 || memcmp(buf,"GLR1",4) ||
               glcI16(buf+4)!=Y || glcI16(buf+6)!=X) { file.close(); continue; }
        }
        if(!file) continue;
        int k=(j-Y*side)*side+i-X*side;
        uint32_t offsets[2];
        if(!file.seek(8+k*4) || file.read((uint8_t*)offsets,8)!=8 ||
           offsets[0]<12+4*side*side || offsets[1]<=offsets[0] ||
           offsets[1]>file.size() || !file.seek(offsets[0])) continue;
        uint32_t remain=offsets[1]-offsets[0];
        if(remain%9 || remain>9*100000) continue;
        const float ox=cx+(i/(double)side-lon)*sx, oy=cy-(j/(double)side-lat)*scale;
        const float dx=sx/(side*65535.),dy=scale/(side*65535.);
        while(remain) {
            size_t n=remain>1800?1800:remain;
            if(file.read(buf,n)!=n) break;
            remain-=n;
            for(size_t a=0;a<n;a+=9) {
                auto p=buf+a;
                if(*p<1 || *p>3) continue;
                float x=ox+glcU16(p+1)*dx,y=oy-glcU16(p+3)*dy;
                float u=ox+glcU16(p+5)*dx,v=oy-glcU16(p+7)*dy;
                if(!glyphClipSegment(x,y,u,v,0,20,w-1,h-1)) continue;
                ok=true;
                bool thick=local && *p==1;
                bool horizontal=fabsf(u-x)>fabsf(v-y);
                glyphPatternLine(lroundf(x),lroundf(y),lroundf(u),lroundf(v),3,*p==3?3:0,0,
                    [&](int px,int py){
                        display.drawPixel(px,py,GxEPD_BLACK);
                        if(thick && px<w-1 && py<h-1)
                            display.drawPixel(px+!horizontal,py+horizontal,GxEPD_BLACK);
                    });
            }
        }
    }
    if(file) file.close();
    free(buf);
    return ok;
}
