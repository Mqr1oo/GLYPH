static void solarDirection(int year,int month,int day,int hour,int minute,int ahead,double lat,double lon,double &elev,double &az) {
    elev=az=0;
    if(month<1 || month>12)return;
    int days[]={31,28,31,30,31,30,31,31,30,31,30,31};
    bool leap=year%4==0;
    days[1]+=leap;
    if (day<1 || day>days[month-1]) return;
    for(int i=1;i<month;i++) day+=days[i-1];
    const double r=0.017453292519943295;
    const double g=360*r/(365+leap)*(day-1+(hour-12)/24.0);
    const double eq=229.18*(.000075+.001868*cos(g)-.032077*sin(g)-.014615*cos(2*g)-.040849*sin(2*g));
    const double d=.006918-.399912*cos(g)+.070257*sin(g)-.006758*cos(2*g)
                  +.000907*sin(2*g)-.002697*cos(3*g)+.00148*sin(3*g);
    double ha=(hour*60+minute+ahead+eq+4*lon-720)*r/4;
    elev=asin(sin(lat*r)*sin(d)+cos(lat*r)*cos(d)*cos(ha));
    az=atan2(sin(ha),cos(ha)*sin(lat*r)-tan(d)*cos(lat*r))+PI;
}
// Field instruments. Never substitute estimated coordinates for a GNSS fix.
static int pathWarning=0;
static const char* const useNames[]={"Normal","Eco","Tracking","Rescue","Standby"};
static float rates[10]={};
static int usePage=0;
static bool blackEnabled=false, boxOk=false, loadedTools=false;
static int coldLimit=-5,hotLimit=35;
static float lowT=100,highT=-100,prevT=NAN,prevH=NAN;
static uint32_t previousEnv=0;
static int envAlert=0;
static void loadTools() {
    if(loadedTools) return;
    loadedTools=true;
    blackEnabled=prefs.getBool("logBox",false);
    coldLimit=prefs.getInt("coldLim",-5);
    hotLimit=prefs.getInt("hotLim",35);
    if(prefs.getBytesLength("useRates")==sizeof(rates)) prefs.getBytes("useRates",rates,sizeof(rates));
}
static int useIndex(int mode) {
    return mode+(envAt && millis()-envAt<30000 && currentTemp<5?5:0);
}
static int runMinutes(int mode) {
    float rate=rates[useIndex(mode)];
    if(!(rate>0 && rate<=100) || batteryCharging() || batSettling || batAvgV<.5f) return -1;
    return (int)(fmax(0,batteryShownPercent()-20)*60/rate);
}
void learnUse() {
    loadTools();
    static uint32_t start=0,previous=0;
    static int base=0,kind=-1,last=0;
    uint32_t now=millis();
    int pct=batteryShownPercent();
    int k=useIndex(sosArmed()?3:currentState==STANDBY_MODE?4:isRecording?2:currentPowerMode==ECO_MODE?1:0);
    if(simActive || batteryCharging() || batSettling || batAvgV<.5f || currentPowerMode==STEALTH_MODE) {kind=-1;return;}
    if(k!=kind || now-previous>120000 || pct>last+1 || last-pct>4) {kind=k;start=now;base=pct;}
    previous=now;last=pct;
    if(base-pct>=4 && now-start>=1800000UL) {
        float r=(base-pct)*3600000.f/(now-start);
        rates[k]=rates[k]>0?.7f*rates[k]+.3f*r:r;
        if(!sosArmed()) prefs.putBytes("useRates",rates,sizeof(rates));
        base=pct;start=now;
    }
}
void rescueStats(char *buf,size_t len) {
    char eta[16]="learning",ack[14]="none";
    int m=runMinutes(3);
    if(m>=0) snprintf(eta,sizeof(eta),"~%dm to 20%%",m);
    if(lastAckAt) snprintf(ack,sizeof(ack),"%lum",(unsigned long)((millis()-lastAckAt)/60000));
    snprintf(buf,len,"%lum  %d%%  %s  Radio ACK %s",(unsigned long)((millis()-rescueSince)/60000),batteryShownPercent(),eta,ack);
}
void expeditionReport() {
    if(!deviceConnected) return;
    loadTools();
    char b[152];
    snprintf(b,sizeof(b),"SYS_KIT:%d|%d|%d|%d|%d|%.1f|%.1f|%d|%d|%d|%d|%d|%d",
        blackEnabled,boxOk,coldLimit,hotLimit,envAlert,lowT,highT,runMinutes(0),runMinutes(1),runMinutes(2),runMinutes(3),runMinutes(4),pathWarning);
    notifyPhone(b);
}
bool expeditionCommand(const String &cmd) {
    if(!cmd.startsWith("CMD_LIMIT:")) return false;
    int a,b;
    if(sscanf(cmd.c_str()+10,"%d|%d",&a,&b)==2 && a>=-40 && b<=80 && a<b) {
        loadTools();
        coldLimit=a;hotLimit=b;
        prefs.putInt("coldLim",a);prefs.putInt("hotLim",b);
    }
    expeditionReport();return true;
}
// Fixed records cap storage. The next slot is recovered from the header.
static void logMinute() {
    static uint32_t written=0,lastImpact=0,previousAck=0;
    static bool wasSOS=false;
    uint32_t now=millis();
    if(!blackEnabled || !sdDetected || simActive) {boxOk=false;return;}
    if(fileTransferBusy() || uploadBusy() || wifiOtaBusy() || sosActive()) return;
    bool impact=fieldImpactAt && now-fieldImpactAt<60000 && fieldImpactAt!=lastImpact;
    bool ack=lastAckAt && lastAckAt!=previousAck;
    if(written && now-written<60000 && (now-written<5000 || (!impact && !ack && wasSOS==sosArmed()))) return;
    written=now;boxOk=false;
    char record[144],pos[42]="-,-,-",date[30]="UTC unknown";
    if(fieldTimeOk) snprintf(date,sizeof(date),"%04u-%02u-%02uT%02u:%02uZ",gpsYear,gpsMonth,gpsDay,gpsHour,gpsMinute);
    if(tripFix()) {
        double lat,lon;float alt;getGpsPosition(lat,lon,alt);
        snprintf(pos,sizeof(pos),"%.5f,%.5f,%.0f",lat,lon,alt);
    }
    char env[24]="-,-";
    if(envAt && now-envAt<30000) snprintf(env,sizeof(env),"%.1f,%.1f",currentTemp,currentHum);
    int n=snprintf(record,sizeof(record),"%s,%lu,%s,%.1f,%.0f,%s,%d,%d,%d,%d",date,(unsigned long)(now/1000),
      pos,tripFix()?currentSpeed:-1,gpsCourseValid()?currentHeading:-1,env,batteryShownPercent(),impact,ack,sosArmed());
    if(n<=0 || n>=143) return;
    memset(record+n,' ',143-n);record[143]='\n';
    acquireSD();
    File f=SD.open("/GLBOX.LOG","r+");
    if(!f) {
        if(SD.exists("/GLBOX.LOG")) return;
        f=SD.open("/GLBOX.LOG",FILE_WRITE);
        if(!f || f.print("BOX1 0000\n")!=10) return;
    }
    char header[11]={};
    if(!f.seek(0) || f.read((uint8_t*)header,10)!=10 || memcmp(header,"BOX1 ",5)) {
        // A newly created write-only stream must be reopened for reading.
        f.close(); f=SD.open("/GLBOX.LOG","r+");
        if(!f || f.read((uint8_t*)header,10)!=10 || memcmp(header,"BOX1 ",5)) return;
    }
    int slot=atoi(header+5);
    if(slot<0 || slot>=1440 || !f.seek(10+slot*144) || f.write((uint8_t*)record,144)!=144) return;
    snprintf(header,sizeof(header),"BOX1 %04d\n",(slot+1)%1440);
    boxOk=f.seek(0) && f.write((uint8_t*)header,10)==10;
    f.close();
    if(boxOk) {lastImpact=fieldImpactAt;previousAck=lastAckAt;wasSOS=sosArmed();}
}

static const char* const poiNames[]={"Hospital","Clinic","Pharmacy","Fire station","Police","Shelter","Water","Fuel","Rail","AED","Rescue"};
static int poiKind=0,poiIndex=0,poiN=0;
static double poiLat,poiLon;
static float nearKm[5],nearDeg[5];
static bool poiDone=false;
static void searchBatch() {
    if(poiDone || !tripFix() || !sdDetected) return;
    if(!poiIndex) {getGpsPosition(poiLat,poiLon);poiN=0;}
    char path[30];snprintf(path,sizeof(path),"/GLYPH/P%02d.GPO",poiKind);
    acquireSD();
    File f=SD.open(path,FILE_READ);
    uint32_t head[3];
    if(!f || f.read((uint8_t*)head,12)!=12 || memcmp(head,"GPO1",4) ||
       head[1]!=(unsigned)poiKind || head[2]>500000 || f.size()!=12+head[2]*8 ||
       !f.seek(12+8*poiIndex)) {poiIndex=-1;poiDone=true;return;}
    int32_t pts[128][2];
    int n=min(128,(int)head[2]-poiIndex);
    if(n<0 || (n && f.read((uint8_t*)pts,8*n)!=(size_t)n*8)) {poiIndex=-1;poiDone=true;return;}
    for(int i=0;i<n;i++) {
        double y=pts[i][0]*1e-6,x=pts[i][1]*1e-6;
        if(fabs(y-poiLat)>1 || fabs(x-poiLon)>1.6) continue;
        float km=calculateDistance(poiLat,poiLon,y,x);
        if(km>100) continue;
        int j=0;
        while(j<poiN && nearKm[j]<=km) j++;
        if(j>=5) continue;
        for(int q=min(4,poiN);q>j;q--) {nearKm[q]=nearKm[q-1];nearDeg[q]=nearDeg[q-1];}
        nearKm[j]=km;nearDeg[j]=calculateBearing(poiLat,poiLon,y,x);
        if(poiN<5)poiN++;
    }
    poiIndex+=n;poiDone=poiIndex>=(int)head[2];
    if(poiDone) requestUIUpdate=true;
}
// GLA samples: same cell and half-pixel origin as the map.
static int landHeight(double y,double x) {
    if(!(x>=-30 && x<75 && y>=30 && y<85))return -9999;
    int i=floor(x*4),j=floor(y*4),X=floor(i/40.)*10,Y=(j/40)*10;
    int cell=(j-Y*4)*40+i-X*4;
    char path[36];snprintf(path,sizeof(path),"/GLYPH/N%02d%c%03d.GLA",Y,X<0?'W':'E',abs(X));
    acquireSD();
    File f=SD.open(path,FILE_READ);
    uint32_t o[2];uint8_t b[8];
    int k=(int)floor((y*4-j)*60)*61+(int)floor((x*4-i)*60);
    if(!f || f.read(b,8)!=8 || memcmp(b,"GLA1",4) || glcI16(b+4)!=Y || glcI16(b+6)!=X ||
       !f.seek(8+4*cell) || f.read((uint8_t*)o,8)!=8 || !atlasRange(o[0],o[1],f.size()) ||
       !f.seek(o[0]+k*2) || f.read(b,2)!=2)return -9999;
    int z=glcI16(b);return z< -500 || z>9000?-9999:z;
}
static int ray=0,scanAt=0,profileZ[13],flatMin=-2,shadeMin=-2;
static double rayLat,rayLon;
static int climb=0,descent=0,routeAt=-1,previousZ=-9999;
static bool routeOK=false;
static uint32_t rayTime=0;
static void scanTerrain() {
    if(!sdDetected || !tripFix()) {scanAt=0;return;}
    if(scanAt==0) {
        getGpsPosition(rayLat,rayLon);rayTime=millis();
        flatMin=fieldTimeOk?lightLeft:-2;shadeMin=-2;
        climb=descent=0;previousZ=-9999;
        double off=0;
        routeAt=kmlCacheValid && kmlCachePointCount>1?routeNearestIndex(rayLat,rayLon,off):-1;
        routeOK=routeAt>=0 && off<.25 && !routeBreaks;
    }
    if(scanAt<13) {
        double a=ray*45*DEG_TO_RAD,d=scanAt*.5/111.2;
        profileZ[scanAt]=landHeight(rayLat+cos(a)*d,rayLon+sin(a)*d/cos(rayLat*DEG_TO_RAD));
        scanAt++;
        if(scanAt==13)requestUIUpdate=true;
        return;
    }
    // Estimate first occlusion in the last two hours, at 10-min intervals.
    if(scanAt<143 && flatMin>=0 && shadeMin==-2 && profileZ[0]!=-9999) {
        int ahead=max(0,flatMin-120)+((scanAt-13)/10)*10;
        int km=(scanAt-13)%10+1;
        if(ahead>flatMin) {shadeMin=flatMin;requestUIUpdate=true;return;}
        double elev,az;
        solarDirection(gpsYear,gpsMonth,gpsDay,gpsHour,gpsMinute,ahead,rayLat,rayLon,elev,az);
        int z=landHeight(rayLat+cos(az)*km/111.2,rayLon+sin(az)*km/(111.2*cos(rayLat*DEG_TO_RAD)));
        if(z==-9999) shadeMin=-3;
        else if(atan2(z-profileZ[0],km*1000.)>elev)shadeMin=ahead;
        if(++scanAt==143 && shadeMin==-2)shadeMin=flatMin;
        if(shadeMin!=-2)requestUIUpdate=true;
        return;
    }
    if(routeOK && routeAt>=0 && routeAt<kmlCachePointCount) {
        const auto &p=kmlCachePoints[routeAt++];
        int z=landHeight(p.lat,p.lon);
        if(z==-9999)routeOK=false;
        else if(previousZ!=-9999) { climb+=max(0,z-previousZ);descent+=max(0,previousZ-z); }
        previousZ=z;
        if(!routeOK || routeAt>=kmlCachePointCount) requestUIUpdate=true;
    }
}

// Opt-in experiment: keep only a short-lived RAM estimate on this page.
static uint32_t drFixTime=0,drSample=0,drStep=0;
static double drLat,drLon;
static float drHeading=NAN,drError=0;
static int drSteps=0;
static bool drLost=false;
static void deadReckon() {
    uint32_t now=millis(),sample=fieldImuAt;
    bool fix=tripFix();
    if(fix) {
        getGpsPosition(drLat,drLon);drFixTime=now;drSteps=0;drError=lastAccuracy;
        drLost=false;
    }
    if(!drFixTime || now-drFixTime>120000 || drSteps>=140) {drFixTime=0;return;}
    if(drSample==sample)return;
    float dt=(sample-drSample)*.001f;drSample=sample;
    const bool ready=aligned && goodField();
    if(ready)drHeading=(reference+turnSign*magneticAngle(magX,magY))*DEG_TO_RAD;
    else if(dt<.35 && isfinite(fieldYawRate) && compassLevel())drHeading-=fieldYawRate*dt;
    else drHeading=NAN;
    if(fix)return;
    float g=sqrtf(currentAx*currentAx+currentAy*currentAy+currentAz*currentAz);
    static bool peak=false;
    if(g<10.1f)peak=false;
    if(!peak && g>11.2f && now-drStep>=330) {
        peak=true;drStep=now;
        if(!isfinite(drHeading) || !lastMag || now-lastMag>2000 || fabs(drLat)>80) drLost=true;
        if(!drLost) {
            drSteps++;drError+=.7f;
            drLat+=cos(drHeading)*.70/111200;
            drLon+=sin(drHeading)*.70/(111200*cos(drLat*DEG_TO_RAD));
        }
    }
    if(dt>.5f)drLost=true;
}
static bool logConfirm=false;
static int activeTool=-1;
static void resetTool() {
    poiIndex=poiN=scanAt=0;poiDone=false;drFixTime=0;drLost=false;
    drHeading=NAN;logConfirm=false;
}
void expeditionButton() {
    if(tripPage==10)poiKind=(poiKind+1)%11;
    if(tripPage==11)ray=(ray+1)%8;
    if(tripPage==13) {lowT=100;highT=-100;prevT=NAN;previousEnv=0;}
    if(tripPage==14) {
        if(!blackEnabled && !logConfirm) {logConfirm=true;return;}
        if(prefs.putBool("logBox",!blackEnabled)) {blackEnabled=!blackEnabled;boxOk=false;}
    }
    if(tripPage==15)usePage=(usePage+1)%5;
    resetTool();expeditionReport();
}
static double historyY[24],historyX[24];
static int pathCount=0;
static void checkProgress() {
    static uint32_t sampled=0,session=0;
    if(!isRecording || session!=recStartedMs || !tripFix()) {
        pathCount=pathWarning=0;session=recStartedMs;return;
    }
    if(millis()-sampled<30000)return;
    sampled=millis();
    if(pathCount==24) {
        for(int i=1;i<24;i++) {historyY[i-1]=historyY[i];historyX[i-1]=historyX[i];}
        pathCount--;
    }
    double y,x;getGpsPosition(y,x);
    historyY[pathCount]=y;historyX[pathCount++]=x;
    double distance=0;
    int warn=0;
    for(int i=pathCount-2;i>=0;i--) {
        distance+=calculateDistance(historyY[i],historyX[i],historyY[i+1],historyX[i+1]);
        double net=calculateDistance(historyY[i],historyX[i],y,x);
        if(distance>.4 && net<.06) {warn=1;break;}
        if(distance>.6 && net<distance*.2)warn=2;
    }
    static int lastIndex=-1,back=0,offCount=0;
    if(pathCount==1) {lastIndex=-1;back=offCount=0;}
    if(kmlCacheValid && kmlCachePointCount>2 && !routeBreaks) {
        double off;int idx=routeNearestIndex(y,x,off);
        offCount=off>.15?offCount+1:0;
        back=off<.08 && lastIndex>idx?back+1:0;
        lastIndex=idx;
        if(offCount>=3)warn=3;
        if(back>=3)warn=4;
    }
    if(pathWarning!=warn && !tripAlert && currentState==PAGE_MAP)requestUIUpdate=true;
    pathWarning=warn;
}
void expeditionTick() {
    static uint32_t due=0;
    if(millis()-due<45)return;
    due=millis();
    loadTools();
    static uint32_t refreshed=0,reportAt=0;
    uint32_t now=millis();
    int tool=currentState==PAGE_TRIP && !sosArmed()?tripPage:-1;
    if(activeTool!=tool) {activeTool=tool;resetTool();}
    if(simActive || inSetupPage() || wifiOtaBusy())return;
    static uint32_t nextLog=0;
    if(now-nextLog>=5000) {nextLog=now;logMinute();}
    if(sosArmed())return;
    checkProgress();
    if(envAt && now-envAt<30000) {
        float t=currentTemp,h=currentHum;
        lowT=fmin(lowT,t);highT=fmax(highT,t);
        if(!previousEnv || now-previousEnv>=300000) {
            envAlert=isfinite(prevT) && now-previousEnv<360000 && (fabs(t-prevT)>=5 || h-prevH>=15)?3:0;
            previousEnv=now;prevT=t;prevH=h;
        }
        if(t<=coldLimit || t>=hotLimit)envAlert=t<=coldLimit?1:2;
        else if(t-dewPointC(t,h)<=2)envAlert=4;
        else if(envAlert!=3)envAlert=0;
    } else envAlert=0;
    if(deviceConnected && now-reportAt>30000) {reportAt=now;expeditionReport();}
    if(tool==12)deadReckon();
    if(tool==12 && now-refreshed>=5000) {refreshed=now;requestUIUpdate=true;}
    if(fileTransferBusy() || uploadBusy())return;
    if(tool==10 && (!tripFix() || !sdDetected)) {poiDone=false;poiIndex=0;}
    if(tool==10 && !poiDone)searchBatch();
    if(tool==11 || tool==16)scanTerrain();
}

void routeFlag() {
    if(!pathWarning || !isRecording) return;
    display.fillRoundRect(4,22,82,13,2,GxEPD_BLACK);
    u8g2Fonts.setForegroundColor(GxEPD_WHITE);
    u8g2Fonts.setBackgroundColor(GxEPD_BLACK);
    u8g2Fonts.setFont(u8g2_font_5x7_tf);u8g2Fonts.setCursor(7,32);
    u8g2Fonts.print(pathWarning==1?"LOOP?":pathWarning==2?"LOW PROGRESS":pathWarning==3?"OFF ROUTE":"REVERSE?");
    u8g2Fonts.setForegroundColor(GxEPD_BLACK);u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
}
void expeditionRender() {
    const char* const names[]={"RESOURCES","TERRAIN","DR / TEST","ENVIRONMENT","BLACK BOX","BATTERY","ROUTE"};
    const char* const buttons[]={"TYPE","DIR","RST","RST","SET","MODE","RUN"};
    int w=display.width()-30;
    display.fillScreen(GxEPD_WHITE);
    drawHeader(names[tripPage-10],false);
    display.drawLine(w,20,w,GLASS_H,GxEPD_BLACK);
    drawSidebarBtn(w+15,37,"A","EXT");drawSidebarBtn(w+15,72,"C","NEXT");drawSidebarBtn(w+15,108,"B",buttons[tripPage-10]);
    u8g2Fonts.setFont(u8g2_font_6x10_tf);
    u8g2Fonts.setForegroundColor(GxEPD_BLACK);u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
    auto line=[&](int i,String text){u8g2Fonts.setCursor(5,33+i*14);u8g2Fonts.print(text);};
    if(simActive){line(1,"Unavailable in simulation");return;}
    if(tripPage==10) {
        line(0,String(poiNames[poiKind])+" / RO 100km / direct");
        if(!tripFix() || !sdDetected || !poiDone || poiIndex<0 || !poiN)
            line(2,!sdDetected?"Insert microSD":!tripFix()?"Need GPS":!poiDone?"Searching...":poiIndex<0?"Check GLYPH/Pxx.GPO":"None mapped nearby");
        else for(int i=0;i<poiN;i++)line(i+1,String(i+1)+"   "+String(nearKm[i],2)+" km   "+String((int)round(nearDeg[i])%360)+" deg true");
        line(6,"Snapshot / access unknown");
    } else if(tripPage==11 || tripPage==16) {
        if(tripPage==16)line(0,pathWarning==1?"Loop possible":pathWarning==2?"Low progress":pathWarning==3?"Off track":pathWarning==4?"Reverse progress":"Recording checks / 30s");
        if(!sdDetected || !tripFix() || scanAt<13) {line(2,!sdDetected?"Need Europe SD":!tripFix()?"Need GPS":"Reading terrain...");return;}
        if(tripPage==16) {
            line(2,!routeOK?"Need nearby continuous KML":routeAt<kmlCachePointCount?"Reading route...":"Est. up "+String(climb)+"m / down "+String(descent)+"m");
            line(4,"Regional DEM / approximate");
            line(5,"B to recalculate");
            return;
        }
        int lo=9999,hi=-9999;
        for(int z:profileZ) {if(z==-9999){line(1,"Check Europe atlas");return;}lo=min(lo,z);hi=max(hi,z);}
        line(0,String(ray*45)+" deg / 6km   "+String(lo)+".."+String(hi)+"m");
        for(int i=0;i<13;i++) {
            int height=1+(profileZ[i]-lo)*35/max(1,hi-lo);
            display.fillRect(6+15*i,76-height,12,height,GxEPD_BLACK);
        }
        int elapsed=(millis()-rayTime)/60000;
        line(4,flatMin<0?"No daylight estimate":String("Sunset ~")+max(0,flatMin-elapsed)+" min");
        line(5,shadeMin<0?"Ridge estimate unavailable":String("Shade ~")+max(0,shadeMin-elapsed)+" min");
        line(6,"Coarse sample / last 2h only");
    } else if(tripPage==12) {
        line(0,"EXPERIMENT / NO GUIDANCE");
        line(1,!drFixTime?"Start with GPS":drLost?"Lost motion / wait GPS":tripFix()?"GPS anchor": "Estimated / GPS lost");
        if(drFixTime && !drLost) {
            line(2,String(drLat,5)+", "+String(drLon,5));
            line(3,String(drSteps)+" steps / drift ~"+String((int)(drError+(millis()-drFixTime)/1000))+"m+");
            int radius=min(17,3+drSteps/5+(int)((millis()-drFixTime)/10000));
            display.drawCircle(w-24,98,radius,GxEPD_BLACK);display.fillCircle(w-24,98,2,GxEPD_BLACK);
        }
        line(5,goodField()?"Hold flat / top forward":"Check MAG calibration");
        line(6,"2 min max / B reset");
    } else if(tripPage==13) {
        if(!envAt || millis()-envAt>30000){line(1,"Sensor unavailable");return;}
        line(0,String(currentTemp,1)+" C    "+String(currentHum,0)+"% RH");
        line(1,"Min "+String(lowT,1)+"   Max "+String(highT,1));
        line(2,"Limits "+String(coldLimit)+" to "+String(hotLimit)+" C");
        line(4,envAlert==1?"Cold limit":envAlert==2?"Heat limit":envAlert==3?"Rapid change":envAlert==4?"Condensation possible":"No current flag");
        line(6,"Case sensor / B resets range");
    } else if(tripPage==14) {
        line(0,blackEnabled?"Logging ON":"Logging OFF");
        line(1,"GPS / motion / radio / weather");
        line(2,"1440 records / GLBOX.LOG");
        line(3,"Unencrypted on SD");
        line(4,"Old records stay after OFF");
        line(6,logConfirm?"B again to allow logging":blackEnabled?(boxOk?"Writing / B stops":"Pending / check SD"):"B to enable");
    } else {
        int m=runMinutes(usePage);
        line(0,String(useNames[usePage])+(useIndex(usePage)>=5?" / cold":" / standard"));
        line(2,m<0?"No estimate yet":String("To 20% ~")+m/60+"h "+m%60+"m");
        line(3,"Observed rate "+String(rates[useIndex(usePage)],1)+"%/h");
        line(5,"Min 30 min + 4% drop");
        line(6,"B cycles modes");
    }
}
