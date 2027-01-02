// North-up dial. GPS measures the course of travel, not the case orientation.
// Optional LIS3MDL: learn the board orientation with a flat clockwise sweep,
// then align the top edge with a reliable GPS course. Session-only calibration.
static bool compassSampling = false, collecting = false, aligned = false;
static float samplesX[100], samplesY[100], magX, magY, midX, midY, radiusX, radiusY;
static unsigned sampleCount, sampleIndex;
static uint32_t lastMag, lastSample;
static int turnSign;
static float reference;
static String compassHint;
static bool awaitNorth=false;
// The mounting varies by board. Keep the fitted axes and the user reference.
void compassLoad() {
    float data[6];
    if(prefs.getBytesLength("magCal")!=sizeof(data) ||
       prefs.getBytes("magCal",data,sizeof(data))!=sizeof(data)) return;
    for(float v:data) if(!isfinite(v)) return;
    if(data[2]<6 || data[2]>70 || data[3]<6 || data[3]>70 ||
       fabsf(data[4])!=1 || fabsf(data[5])>600) return;
    midX=data[0];midY=data[1];radiusX=data[2];radiusY=data[3];
    turnSign=(int)data[4];reference=data[5];aligned=true;
}

static bool compassLevel() {
    return imu_ok && fabsf(currentAz) > 9.1f && fabsf(currentAz) < 10.5f
        && hypotf(currentAx,currentAy) < 1.8f && !batteryCharging();
}

static float magneticAngle(float x,float y) {
    return atan2f((y-midY)/radiusY,(x-midX)/radiusX)*RAD_TO_DEG;
}

static bool goodField() {
    if (!turnSign || !lastMag || millis()-lastMag>1400 || !compassLevel()) return false;
    const float r = hypotf((magX-midX)/radiusX,(magY-midY)/radiusY);
    return r > 0.75f && r < 1.25f;
}

static bool fitSweep() {
    if (sampleCount<24) return false;
    float left=samplesX[0],right=left,low=samplesY[0],high=low;
    for (unsigned i=1;i<sampleCount;++i) {
        left=fminf(left,samplesX[i]); right=fmaxf(right,samplesX[i]);
        low=fminf(low,samplesY[i]); high=fmaxf(high,samplesY[i]);
    }
    midX=(right+left)/2; midY=(high+low)/2;
    radiusX=(right-left)/2; radiusY=(high-low)/2;
    if (radiusX<6 || radiusY<6 || radiusX>70 || radiusY>70) return false;
    float previous=0,turn=0;
    unsigned sectors=0;
    for (unsigned i=0;i<sampleCount;++i) {
        unsigned k=(sampleCount==100 ? sampleIndex+i : i)%100;
        float a=magneticAngle(samplesX[k],samplesY[k]);
        sectors |= 1U << ((int)((a+360)/30)%12);
        if (i) turn += remainderf(a-previous,360);
        previous=a;
    }
    if (__builtin_popcount(sectors)<10 || fabsf(turn)<315) return false;
    turnSign=turn>0 ? 1 : -1;
    return true;
}

void compassService() {
    const bool dr=currentState==PAGE_TRIP && tripPage==12 && !sosArmed() && !simActive;
    static bool gyro=false;
    if(imu_ok && dr!=gyro && xSemaphoreTake(i2cMutex,pdMS_TO_TICKS(5))==pdTRUE) {
        imu.setGyroDataRate(dr?LSM6DS_RATE_52_HZ:LSM6DS_RATE_SHUTDOWN);
        xSemaphoreGive(i2cMutex);
        gyro=dr;
    }
    const bool page = (currentState==PAGE_COMPASS || dr) && !sosArmed();
    const uint32_t now=millis();
    if (mag_ok && page!=compassSampling && xSemaphoreTake(i2cMutex,pdMS_TO_TICKS(5))==pdTRUE) {
        mag.setOperationMode(page ? LIS3MDL_CONTINUOUSMODE : LIS3MDL_POWERDOWNMODE);
        xSemaphoreGive(i2cMutex);
        compassSampling=page;
        lastMag=0;
    }
    static bool sentMag=false;
    static uint32_t reported=0;
    if (!page) {
        if(sentMag) { if(deviceConnected) notifyPhone("SYS_MAG:-1"); sentMag=false; }
        if(collecting || awaitNorth) { collecting=awaitNorth=false; turnSign=0; compassLoad(); }
        return;
    }
    if (compassSampling && now-lastSample>=180 && xSemaphoreTake(i2cMutex,pdMS_TO_TICKS(5))==pdTRUE) {
        lastSample=now;
        sensors_event_t ev{};
        const bool ok=mag.getEvent(&ev);
        xSemaphoreGive(i2cMutex);
        if (ok && compassLevel() && isfinite(ev.magnetic.x) && isfinite(ev.magnetic.y)) {
            magX=ev.magnetic.x; magY=ev.magnetic.y; lastMag=now;
            if (collecting) {
                samplesX[sampleIndex]=magX; samplesY[sampleIndex]=magY;
                sampleIndex=(sampleIndex+1)%100;
                if (sampleCount<100) sampleCount++;
            }
        }
    }
    // Publish only fresh, calibrated readings while this page is open.
    const bool ready=aligned && goodField();
    if(deviceConnected && (now-reported>=800 || ready!=sentMag)) {
        if(ready) {
            const int heading=((int)lroundf(reference+turnSign*magneticAngle(magX,magY))%360+360)%360;
            notifyPhone("SYS_MAG:"+String(heading));
        } else if(sentMag) notifyPhone("SYS_MAG:-1");
        sentMag=ready; reported=now;
    }
    static uint32_t drawn=0;
    // Avoid re-inking an unchanged dial, especially when running low.
    static int previous=-999;
    const int value=collecting ? (int)sampleCount/15 :
        aligned && goodField() ? 500+(int)lroundf(magneticAngle(magX,magY)/3)
        : gpsCourseValid() ? (int)lroundf(currentHeading/3) : -200;
    if (now-drawn >= (batteryLow()?4500UL:1800UL) && (value!=previous || now-drawn>15000UL)) {
        previous=value; drawn=now; requestUIUpdate=true;
    }
}

void compassButtons(bool a,bool b,bool c) {
    if (!a && !b && !c) return;
    if (a) {
        currentState=PAGE_MENU_MAIN;
        compassHint="";
    } else if (awaitNorth && (b || c)) {
        if(!goodField()) compassHint="Flat, unplug USB";
        else if(c && (!gpsCourseValid() || courseError>12)) compassHint="Need GPS course";
        else {
            reference=(c?currentHeading:0.0f)-turnSign*magneticAngle(magX,magY);
            float data[]={midX,midY,radiusX,radiusY,(float)turnSign,reference};
            compassHint=prefs.putBytes("magCal",data,sizeof(data))==sizeof(data)?"Saved":"Session only";
            aligned=true;awaitNorth=false;
        }
    } else if (c && mag_ok && imu_ok) {
        collecting=true; aligned=false; turnSign=0; sampleIndex=sampleCount=0; compassHint="";
    } else if (b && collecting) {
        if (fitSweep()) { collecting=false; awaitNorth=true; compassHint=""; }
        else compassHint="Turn slowly again";
    }
    requestUIUpdate=true; fullRefreshNeeded=false;
}

void renderCompass() {
    drawHeader(currentLang==0 ? "BUSOLA" : "COMPASS",false);
    const int w=display.width()-30;
    display.drawLine(w,20,w,GLASS_H,GxEPD_BLACK);
    drawSidebarBtn(w+15,39,"A","BACK");
    if (mag_ok && imu_ok) drawSidebarBtn(w+15,74,"C",awaitNorth?"GPS":"CAL");
    if (collecting || awaitNorth) drawSidebarBtn(w+15,108,"B",collecting?"DONE":"N");
    const bool magnetic=aligned && goodField();
    const bool gps=!magnetic && !awaitNorth && gpsCourseValid();
    const bool valid=!collecting && (gps || magnetic);
    const float deg=gps ? currentHeading : magnetic ? reference+turnSign*magneticAngle(magX,magY) : 0;
    const int bearing=((int)lroundf(deg)%360+360)%360;
    const int cx=51,cy=71;
    display.drawCircle(cx,cy,34,GxEPD_BLACK);
    u8g2Fonts.setFont(u8g2_font_6x10_tf);
    for(int i=0;i<24;i++) {
        const float dx=sinf(i*PI/12),dy=-cosf(i*PI/12);
        const int r=i%3?31:27;
        display.drawLine(cx+lroundf(dx*r),cy+lroundf(dy*r),cx+lroundf(dx*34),cy+lroundf(dy*34),GxEPD_BLACK);
        if(i%6==0) {
            u8g2Fonts.setCursor(cx+lroundf(dx*42)-3,cy+lroundf(dy*42)+4);
            u8g2Fonts.print("NESW"[i/6]);
        }
    }
    if(valid) {
        float x=sinf(bearing*DEG_TO_RAD),y=-cosf(bearing*DEG_TO_RAD);
        display.fillTriangle(cx+26*x,cy+26*y,cx-7*y-5*x,cy+7*x-5*y,cx+7*y-5*x,cy-7*x-5*y,GxEPD_BLACK);
        display.drawLine(cx,cy,cx-23*x,cy-23*y,GxEPD_BLACK);
    } else display.drawLine(cx-6,cy,cx+6,cy,GxEPD_BLACK);
    auto label=[&](int y,String s) {
        u8g2Fonts.setCursor(100+(w-100-u8g2Fonts.getUTF8Width(s.c_str()))/2,y);
        u8g2Fonts.print(s);
    };
    u8g2Fonts.setFont(u8g2_font_helvB08_tf);
    label(38,collecting?"CALIBRATE":gps?"GPS COURSE":magnetic?"MAG / IMU":awaitNorth?"ALIGN":"DIRECTION");
    u8g2Fonts.setFont(u8g2_font_helvB14_tf);
    static const char *card[]={"N","NE","E","SE","S","SW","W","NW"};
    label(64,collecting?String(sampleCount):valid?String(bearing)+"° "+card[((bearing+22)/45)%8]:String("--"));
    u8g2Fonts.setFont(u8g2_font_6x10_tf);
    if(collecting) {
        label(84,compassLevel()?"Flat, clockwise":"Flat, unplug USB");
        label(98,compassHint.length()?compassHint:String("360 deg, then B"));
    } else if(turnSign && !aligned) {
        label(84,"Top to north: B");
        label(98,compassHint.length()?compassHint:String("OR walk fwd: C"));
    } else {
        label(84,gps ? String(currentSpeed,1)+" km/h" : magnetic ? String("Top edge") : liveGnssFix()?String("Walk straight"):String("No GPS fix"));
        label(98,!mag_ok?"No LIS3MDL":!imu_ok?"No IMU":!aligned?"C: calibrate":
            !magnetic?(batteryCharging()?"Unplug USB":"Flat, no magnets"):compassHint.length()?compassHint:String("Calibrated"));
    }
    label(114,liveGnssFix()?String(lastSIV)+" SAT  ~"+String(lastAccuracy,0)+"m":String("GPS --"));
}
