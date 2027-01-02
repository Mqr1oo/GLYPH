// No position on flash, in the climate log, or in this BLE status frame.
void sendField() {
    char buf[90];
    snprintf(buf,sizeof(buf),"SYS_FIELD:%d|%d|%d|%d|%d|%.2f|%d|%d|%d|%d",
        autoReserve,showLastFix,climateLog,fieldDrain.minutes,logState,
        batVoltage,returningRoute,routeBreaks && kmlCacheValid,showLastFix && fieldFix[0] != 0,
        (int)currentPowerMode);
    notifyPhone(buf);
    delay(BLE_NOTIFY_GAP_MS);
    tripReport();
    delay(BLE_NOTIFY_GAP_MS);
    expeditionReport();
}

bool fieldCommand(const String &cmd) {
    if (!cmd.startsWith("CMD_FIELD:")) return false;
    String key = cmd.substring(10,cmd.lastIndexOf('|'));
    const bool on = cmd.endsWith("|1");
    if (cmd != "CMD_FIELD:" + key + (on ? "|1" : "|0")) return true;
    if (key == "return") {
        if (returningRoute != on) flipRoute();
    } else if (key == "lastFix" || key == "reserve" || key == "climate") {
        if (prefs.putBool(key.c_str(),on)) {
            if (key == "lastFix") { showLastFix = on; if (!on && !standbyGps) fieldFix[0] = 0; }
            if (key == "reserve") { autoReserve = on; reserveLatched = false; }
            if (key == "climate") { climateLog = on; logState = 0; }
        }
    }
    sendField();
    return true;
}

void fieldTick() {
    static uint32_t previous = 0, lowAt = 0, logged = 0, seen = 0;
    const uint32_t now = millis();
    if ((showLastFix || standbyGps || rescueHistory || rescueBeacon) && liveGnssFix() && lastGnssSampleMs != seen && fieldTimeOk &&
        lastAccuracy > 0 && lastAccuracy <= GPS_MAX_ACCURACY_M &&
        xSemaphoreTake(i2cMutex,pdMS_TO_TICKS(5)) == pdTRUE) {
        double lat, lon;
        getGpsPosition(lat,lon);
        if (liveGnssFix() && fieldTimeOk && lastAccuracy > 0 && lastAccuracy <= GPS_MAX_ACCURACY_M && gpsYear >= 2024 && gpsYear < 2100 &&
            gpsMonth && gpsMonth <= 12 && gpsDay && gpsDay <= 31 && gpsHour < 24 && gpsMinute < 60 &&
            fabs(lat) <= 90 && fabs(lon) <= 180) {
            char sample[52];
            snprintf(sample,sizeof(sample),"LAST %.5f,%.5f %04u-%02u-%02u %02u:%02uZ",
                     lat,lon,gpsYear,gpsMonth,gpsDay,gpsHour,gpsMinute);
            if(gnssFixType==3 && isfinite(lastAlt))
                snprintf(lastDetail,sizeof(lastDetail),"ALT %.0fm / SOS receipt unknown",lastAlt);
            else strcpy(lastDetail,"ALT -- / SOS receipt unknown");
            if(gnssFixType==3 && isfinite(lastAlt))
                snprintf(fixInfo,sizeof(fixInfo),"ALT %.0fm  ACC ~%.0fm",lastAlt,ceilf(lastAccuracy));
            else snprintf(fixInfo,sizeof(fixInfo),"ACC ~%.0fm",ceilf(lastAccuracy));
            if(showLastFix || standbyGps) strcpy(fieldFix,sample);
            rescueSample(sample,fixInfo);
            seen = lastGnssSampleMs;
        }
        xSemaphoreGive(i2cMutex);
    }
    if (now-previous < 10000UL) return;
    previous = now;
    const bool blocked = batteryCharging() || batSettling || batAvgV < 0.5f || simActive;
    const int pct = batteryShownPercent();
    learnUse();
    fieldDrain.sample(now,pct,(int)currentPowerMode,blocked);
    if (pct >= 25 && !blocked) reserveLatched = false;
    if (blocked || !autoReserve || reserveLatched || currentPowerMode != NORMAL_MODE ||
        pct > 20 || sosArmed() || inSetupPage()) lowAt = 0;
    else if (!lowAt) lowAt = now;
    else if (now-lowAt >= 60000UL) {
        reserveLatched = true;
        currentPowerMode = ECO_MODE;
        if (currentState != STANDBY_MODE) applyPowerMode(ECO_MODE);
        fieldDrain.minutes = -1;
        notifyPhone("SYS_PWR:1");
        requestUIUpdate = true;
    }
    if (!climateLog || fileTransferBusy() || uploadBusy() || sosArmed()) return;
    if (!sdDetected) { logState = -1; return; }
    if (!envAt || now-envAt > 30000UL) { logState = -2; return; }
    if ((logState == 1 || logState == -3) && logged && now-logged < 300000UL) return;
    logged = now;
    const float t = currentTemp, h = currentHum, dew = dewPointC(t,h);
    if (!isfinite(dew)) { logState = -2; return; }
    acquireSD();
    File f = SD.open("/climate.csv", FILE_APPEND);
    logState = -3;
    if (!f) return;
    if (!f.size()) f.println("Date,Time,Uptime_s,C,RH_pct,Dew_C,Margin_C,V,Battery_pct,Mode,Charging");
    const String date = gpsTimeValid ? formatLocalDateFile() : String("");
    const String clock = gpsTimeValid ? formatLocalTimeSec() : String("");
    char line[140];
    int n = snprintf(line,sizeof(line),"%s,%s,%lu,%.1f,%.1f,%.1f,%.1f,%.2f,%d,%d,%d\n",
        date.c_str(),clock.c_str(),(unsigned long)(now/1000),t,h,dew,t-dew,batVoltage,pct,
        (int)currentPowerMode,batteryCharging());
    if (n>0 && n<(int)sizeof(line) && f.print(line)==(size_t)n) logState = 1;
    f.close();
}
