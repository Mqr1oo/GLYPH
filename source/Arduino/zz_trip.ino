// Trip tools work locally. Only an explicit test sends a team message.
struct TripPin { double lat,lon; };
static TripPin pins[4];
static bool pinned[4]={};
static const char *pinKey[]={"pinCar","pinHut","pinExit"};
static const char *pinTitle[]={"CAR","SHELTER","EXIT","ACK"};
static bool keepAck=false, confirmPin=false, turnShown=false, testSent=false;
static uint32_t lastAckAt=0, testAt=0, testCounter=0, alertAt=0, turnSession=0;
static int lightLeft=-2, testResult=0, cardResult=0;
static String tripNote;
static bool tripFix() {
    return liveGnssFix() && lastAccuracy>0 && lastAccuracy<=GPS_MAX_ACCURACY_M;
}
static bool tripRadio() { return health.radioOk && currentPowerMode!=STEALTH_MODE; }
void tripBegin() {
    tripDetect=prefs.getBool("tripFall",false);
    keepAck=prefs.getBool("tripAck",false);
    for(int i=0;i<3;i++) {
        if(prefs.getBytesLength(pinKey[i])==sizeof(TripPin) &&
           prefs.getBytes(pinKey[i],&pins[i],sizeof(TripPin))==sizeof(TripPin))
            pinned[i]=fabs(pins[i].lat)<=90 && fabs(pins[i].lon)<=180;
    }
}
// Inspect the cached KML one small step per main loop, yielding to radio and SOS.
// Crossing a tile corner checks both adjacent cells conservatively.
static int auditIndex=0, auditStep=0, auditState=0;
static int auditX=-999,auditY=-999;
static char missingTile[20]="";
void resetMapAudit() {
    auditIndex=auditStep=auditState=0;
    auditX=auditY=-999;
    missingTile[0]=0;
}
static bool inspectArea(int i,int j) {
    if(i< -120 || i>=300 || j<120 || j>=340) {
        strcpy(missingTile,"Outside Europe"); return false;
    }
    const int X=(int)floor(i/40.)*10,Y=(j/40)*10;
    char path[40];
    snprintf(path,sizeof(path),"/GLYPH/N%02d%c%03d.GLA",Y,X<0?'W':'E',abs(X));
    const int k=(j-Y*4)*40+i-X*4;
    acquireSD();
    File file=SD.open(path,FILE_READ);
    uint8_t buf[256];
    uint32_t off[2];
    bool ok=file && file.read(buf,8)==8 && !memcmp(buf,"GLA1",4) &&
        glcI16(buf+4)==Y && glcI16(buf+6)==X && file.seek(8+k*4) &&
        file.read((uint8_t*)off,8)==8 && atlasRange(off[0],off[1],file.size()) && file.seek(off[0]);
    if(ok) {
        for(uint32_t n=off[1]-off[0]; n;) {
            size_t chunk=n>sizeof(buf)?sizeof(buf):n;
            if(file.read(buf,chunk)!=chunk) { ok=false; break; }
            n-=chunk;
        }
    }
    if(file) file.close();
    if(!ok) snprintf(missingTile,sizeof(missingTile),"%s",path+7);
    return ok;
}
static void auditRoute() {
    if(!kmlCacheValid || !currentKmlOverlay.length() || !sdDetected || kmlCachePointCount<2) {
        if(auditState) {resetMapAudit(); tripReport();}
        return;
    }
    if(auditState<0 || auditState==2 || fileTransferBusy() || uploadBusy() ||
       wifiOtaBusy() || sosArmed() || currentState==STANDBY_MODE || simActive) return;
    if(!auditState) { auditState=1; tripReport(); }
    const auto &b=kmlCachePoints[auditIndex];
    const bool start=!auditIndex || b.newSegment;
    const auto &a=kmlCachePoints[start?auditIndex:auditIndex-1];
    double dx=b.lon-a.lon,dy=b.lat-a.lat;
    if(!(fabs(dx)<=180 && fabs(dy)<=180 && fabs(b.lat)<=90 && fabs(b.lon)<=180)) {
        auditState=-1; strcpy(missingTile,"Check KML");
    } else {
        const int steps=1+(int)(fmax(fabs(dx),fabs(dy))*10);
        double t=(double)(++auditStep)/steps;
        int x=floor((a.lon+t*dx)*4), y=floor((a.lat+t*dy)*4);
        if(x!=auditX || y!=auditY) {
            if(!inspectArea(x,y) || (!start && auditX!=x && auditY!=y &&
               (!inspectArea(x,auditY) || !inspectArea(auditX,y)))) auditState=-1;
            auditX=x; auditY=y;
        }
        if(auditStep>=steps) { auditStep=0; auditIndex++; }
        if(auditState==1 && auditIndex>=kmlCachePointCount) auditState=2;
    }
    if(auditState!=1) {
        if(currentState==PAGE_TRIP) requestUIUpdate=true;
        tripReport();
    }
}
static void tripCheck() {
    resetMapAudit();
    cardResult=0;
    if(!sdDetected || fileTransferBusy() || uploadBusy() || sosArmed()) return;
    acquireSD();
    char name[32];
    snprintf(name,sizeof(name),"/check%08lx.tmp",(unsigned long)esp_random());
    if(SD.exists(name)) return;
    cardResult=-1;
    File f=SD.open(name,FILE_WRITE);
    if(!f) return;
    bool ok=f.write((uint8_t)0x53)==1;
    f.close();
    File in=SD.open(name,FILE_READ);
    ok=ok && in && in.read()==0x53;
    if(in) in.close();
    if(SD.remove(name) && ok) cardResult=1;
}
void tripOpen() {
    tripPage=0; confirmPin=false; tripNote="";
    tripCheck(); currentState=PAGE_TRIP; tripReport();
}
void tripReport() {
    if(!deviceConnected) return;
    char b[135];
    snprintf(b,sizeof(b),"SYS_GUARD:%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d",
        tripFix(),tripRadio(),sdDetected?cardResult:0,imu_ok,tripDetect,keepAck,
        lastAckAt?(int)((millis()-lastAckAt)/60000UL):-1,lightLeft,
        tripAlert?tripPage:0,testResult,isRecording?(int)((millis()-recStartedMs)/60000UL):-1,
        (int)pinned[0]+pinned[1]+pinned[2]);
    notifyPhone(b);
    delay(BLE_NOTIFY_GAP_MS);
    const bool pin=keepAck && pinned[3] && lastAckAt && !simActive;
    snprintf(b,sizeof(b),"SYS_TRAIL:%d|%s|%ld|%.5f|%.5f",auditState,missingTile,
        pin?(long)((millis()-lastAckAt)/1000UL):-1L,
        pin?pins[3].lat:0.,pin?pins[3].lon:0.);
    notifyPhone(b);
}
void tripAck(uint32_t counter,bool team) {
    if(team && testSent && counter==testCounter && millis()-testAt<=60000UL) {
        testSent=false; testResult=2;
    }
    lastAckAt=millis();
    pinned[3]=keepAck && tripFix() && !simActive;
    if(pinned[3]) getGpsPosition(pins[3].lat,pins[3].lon);
    if(currentState==PAGE_TRIP || currentState==PAGE_MAP) requestUIUpdate=true;
    tripReport();
}
void tripTick() {
    auditRoute();
    const uint32_t now=millis();
    if(!sdDetected) cardResult=0;
    if(lastAckAt && now-lastAckAt>86400000UL) {
        lastAckAt=0; pinned[3]=false; testResult=0;
        if(currentState==PAGE_MAP || currentState==PAGE_TRIP) requestUIUpdate=true;
    }
    if(testSent && now-testAt>60000UL) {
        testSent=false; testResult=-1; tripReport();
        if(currentState==PAGE_TRIP) requestUIUpdate=true;
    }
    if(!isRecording || turnSession!=recStartedMs) {turnShown=false; turnSession=recStartedMs;}
    lightLeft=-2;
    if(tripFix() && fieldTimeOk && xSemaphoreTake(i2cMutex,pdMS_TO_TICKS(5))==pdTRUE) {
        double lat,lon; getGpsPosition(lat,lon);
        lightLeft=tripLight(gpsYear,gpsMonth,gpsDay,gpsHour,gpsMinute,lat,lon);
        xSemaphoreGive(i2cMutex);
    }
    if(currentState!=PAGE_TRIP || sosArmed()) tripAlert=false;
    if(tripAlert && now-alertAt>120000UL) tripAlert=false;
    if(inSetupPage() || sosArmed() || safety.phase==SAFE_ASKING || simActive ||
       wifiOtaBusy() || currentState==STANDBY_MODE || currentState==PAGE_KEYBOARD || currentState==PAGE_TEAM_NAME_EDIT) {
        tripImpactPending=false; return;
    }
    const bool atReserve=!batteryCharging() && !batSettling && batAvgV>0.5f && batteryShownPercent()<=20;
    int alert=0;
    if(tripImpactPending && tripDetect) alert=9;
    else if(!tripAlert && isRecording && !turnShown && (atReserve || tripTurn(lightLeft,
            (now-recStartedMs)/60000UL,fieldDrain.minutes))) { alert=8; turnShown=true; }
    tripImpactPending=false;
    if(alert) {
        tripPage=alert; tripAlert=true; alertAt=now; confirmPin=false; tripNote="";
        currentState=PAGE_TRIP; requestUIUpdate=true;
        tripReport();
    }
    static uint32_t refresh=0;
    if(currentState==PAGE_TRIP && now-refresh>15000UL) { refresh=now; requestUIUpdate=true; }
}
void tripButtons(bool a,bool b,bool c) {
    if(!a && !b && !c) return;
    requestUIUpdate=true;
    if(tripPage==8 || tripPage==9) {
        if(!b) return;
        tripAlert=false; currentState=PAGE_MENU_MAIN; tripReport(); return;
    }
    tripNote="";
    if(a || c) {
        confirmPin=false;
        if(a) currentState=PAGE_MENU_MAIN;
        else {
            tripPage=tripPage==7?10:tripPage>=16?0:tripPage+1;
        }
    } else if(tripPage>=10) expeditionButton();
    else if(tripPage==0) tripCheck();
    else if(tripPage==1) {
        if(simActive || !tripRadio() || sosArmed() || testSent || (testAt && millis()-testAt<60000UL)) {
            tripNote="Radio off / wait 60s";
        } else {
            MtTx *t=mtQueueTeam(MSG_TEXT,myName+": RADIO TEST",false,MT_HOPS);
            if(t) {
                t->echo="RADIO TEST"; t->text=true; testSent=true; testResult=1; testCounter=t->counter; testAt=millis();
            } else testResult=-2;
        }
    } else if(tripPage==2) {
        if(prefs.putBool("tripAck",!keepAck)) { keepAck=!keepAck; pinned[3]=false; }
        else tripNote="Save failed";
    } else if(tripPage==3) {
        if(imu_ok && prefs.putBool("tripFall",!tripDetect)) { tripDetect=!tripDetect; tripImpactPending=false; }
        else tripNote="IMU / save error";
    } else if(tripPage==4) currentState=PAGE_MAP;
    else {
        const int i=tripPage-5;
        if(pinned[i]) {
            if(!confirmPin) {confirmPin=true; tripNote="B again: erase pin"; }
            else { if(prefs.remove(pinKey[i])) pinned[i]=false; else tripNote="Erase failed"; confirmPin=false; }
        } else if(tripFix()) {
            getGpsPosition(pins[i].lat,pins[i].lon);
            pinned[i]=prefs.putBytes(pinKey[i],&pins[i],sizeof(TripPin))==sizeof(TripPin);
            if(!pinned[i]) tripNote="Save failed";
        } else tripNote="Need fresh GPS";
    }
    tripReport();
}
static String tripDistance(int i) {
    if(!pinned[i]) return "No pin";
    if(!tripFix()) return "No current GPS";
    double lat,lon; getGpsPosition(lat,lon);
    return formatMapDist(calculateDistance(lat,lon,pins[i].lat,pins[i].lon))+"  /  "+
        String((int)round(calculateBearing(lat,lon,pins[i].lat,pins[i].lon))%360)+" deg true";
}
void tripMap(double lat,double lon,double scale,double cosLat,int cx,int cy,int w,int h) {
    for(int i=0;i<4;i++) if(pinned[i]) {
        double x=cx+(pins[i].lon-lon)*scale*cosLat, y=cy-(pins[i].lat-lat)*scale;
        if(!(x>=5 && x<w-44 && y>=42 && y<h-16)) continue;
        display.fillRoundRect(x+4,y-12,39,11,3,GxEPD_BLACK);
        display.fillCircle(x,y,3,GxEPD_BLACK);
        u8g2Fonts.setFont(u8g2_font_5x7_tr);
        u8g2Fonts.setForegroundColor(GxEPD_WHITE);
        u8g2Fonts.setBackgroundColor(GxEPD_BLACK);
        u8g2Fonts.setCursor(x+6,y-4); u8g2Fonts.print(pinTitle[i]);
    }
    u8g2Fonts.setForegroundColor(GxEPD_BLACK);
    u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
}
void tripRender() {
    if(tripPage>=10) {expeditionRender();return;}
    const int w=display.width()-30;
    display.fillScreen(GxEPD_WHITE);
    const char *head[]={"CHECK","TEAM TEST","RADIO PIN","FALL CHECK","RETURN","CAR","SHELTER","EXIT","RETURN MARGIN","POSSIBLE FALL"};
    const char *action[]={"RUN","TX","SET","SET","MAP","PIN","PIN","PIN","OK","OK"};
    drawHeader(head[tripPage],false);
    display.drawLine(w,20,w,GLASS_H,GxEPD_BLACK);
    if(tripPage<8) {
        drawSidebarBtn(w+15,37,"A","EXT");
        drawSidebarBtn(w+15,72,"C","NEXT");
    }
    drawSidebarBtn(w+15,108,"B",tripPage>=5 && tripPage<=7 && pinned[tripPage-5]?"DEL":action[tripPage]);
    u8g2Fonts.setForegroundColor(GxEPD_BLACK);
    u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
    auto row=[&](int n,String s) {
        if(n==0) u8g2Fonts.setFont(u8g2_font_helvB10_tf);
        else u8g2Fonts.setFont(u8g2_font_6x10_tf);
        u8g2Fonts.setCursor(7,40+n*18); u8g2Fonts.print(s);
    };
    if(tripPage==0) {
        row(0,batteryCharging()?String("Charging"):batSettling || batAvgV<0.5f?String("Battery pending"):
            String("Battery  ")+batteryShownPercent()+"%"+(batteryShownPercent()<=20?"  LOW":""));
        row(1,tripFix()?"GPS  OK":"GPS  Check fix");
        row(2,!sdDetected?"SD   Missing":cardResult==1?"SD   Read/write OK":cardResult<0?"SD   Error":"SD   Not tested");
        row(3,tripRadio()?"LoRa On / C for test":"LoRa OFF");
        row(4,auditState<0?String("Map missing: ")+missingTile:auditState==2?String("EU route cells readable"):
            auditState==1?String("Checking EU route..."):String("EU map: load KML + SD"));
    } else if(tripPage==1) {
        row(0,testResult==2?"Team ACK":testSent?"Waiting up to 60s":testResult==-1?"No ACK in 60s":testResult==-2?"Queue failed":"Test the link");
        row(1,"B sends RADIO TEST to team");
        row(2,"No GPS attached");
        row(3,lastAckAt?"Last ACK "+String((millis()-lastAckAt)/60000UL)+" min ago":"No ACK yet");
    } else if(tripPage==2) {
        row(0,keepAck?"ACK pin ON":"ACK pin OFF");
        row(1,lastAckAt?"ACK "+String((millis()-lastAckAt)/60000UL)+" min ago":"My location at radio ACK");
        row(2,tripDistance(3)); row(3,"RAM only / no coverage guarantee");
    } else if(tripPage==3) {
        row(0,tripDetect?"Impact check ON":"Impact check OFF");
        row(1,"While awake / experimental");
        row(2,"Impact + 15s stillness");
        row(3,"Local prompt only");
    } else if(tripPage==4 || tripPage==8) {
        row(0,tripPage==8?"Check return now":isRecording?"Monitoring":"A+B to record");
        row(1,lightLeft==-2?"Sunset unavailable":lightLeft==-1?"Sun below horizon":"Sunset ~"+String(lightLeft)+" min");
        row(2,isRecording?"Elapsed "+String((millis()-recStartedMs)/60000UL)+" min + 30 min":"Flat horizon estimate");
        row(3,(!batteryCharging() && !batSettling && batAvgV>0.5f && batteryShownPercent()<=20)?"Battery at reserve":fieldDrain.minutes<0?"Reserve time unknown":"To 20% ~"+String(fieldDrain.minutes)+" min");
        if(isRecording && fieldDrain.minutes>=0 && !batteryCharging() && !batSettling && batteryShownPercent()>20) {
            int m=fieldDrain.minutes-(int)((millis()-recStartedMs)/60000UL)-30;
            row(4,String("Return margin ")+(m>0?"+":"")+String(m)+" min");
        }
    } else if(tripPage==9) {
        row(0,"Are you OK?"); row(1,"B confirms locally");
        row(2,"Hold B+C for radio SOS"); row(3,"No SOS from fall check");
    } else {
        int i=tripPage-5;
        row(0,tripDistance(i));
        row(1,pinned[i]?String(pins[i].lat,5)+", "+String(pins[i].lon,5):"B saves GPS on device");
        row(2,"Straight line only");
        row(3,"Visible on Map");
    }
    if(tripNote.length()) row(4,tripNote);
}
