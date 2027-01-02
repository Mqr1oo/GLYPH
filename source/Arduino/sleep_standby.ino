//file name:sleep_standby.ino

// Close the running recording cleanly. Without this, a power loss during an SD
// write can leave a truncated KML or a corrupt FAT table - losing the track that
// was just recorded.
void stopRecordingSafely() {
    if (!isRecording) return;

    isRecording = false;
    notifyPhone("SYS_REC:0");

    if (!sdDetected || strlen(currentRecordDate) == 0) return;

    acquireSD();
    String kmlPath = "/route_" + String(currentRecordDate) + ".kml";

    char stopSuffix[32] = "";
    if ((gps_ok || simActive) && gpsTimeValid) {
        int y, mo, d, h, mi, sec;
        getLocalDateTime(y, mo, d, h, mi, sec);
        snprintf(stopSuffix, sizeof(stopSuffix), "_to_%02d-%02d", h, mi);
    } else {
        snprintf(stopSuffix, sizeof(stopSuffix), "_to_STOP");
    }

    String newKmlPath = "/route_" + String(currentRecordDate) + String(stopSuffix) + ".kml";
    SD.rename(kmlPath.c_str(), newKmlPath.c_str());
}

void enterDeepSleep8Min(bool showUI) {
    // Out of battery: the medical card, if there is one, is the last thing drawn.
    const bool location = battEmptyOnScreen && showLastFix && fieldFix[0];
    medCardOnScreen = battEmptyOnScreen && (medicalFilled() || location);
    if (showUI && medCardOnScreen) {
        display.setRotation(currentScreenRotation);
        if (medicalFilled()) {
            renderMedical();
        } else {
            display.fillScreen(GxEPD_WHITE);
            u8g2Fonts.setForegroundColor(GxEPD_BLACK);
            u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
            u8g2Fonts.setFont(u8g2_font_helvB12_tf);
            u8g2Fonts.setCursor(8,24);
            u8g2Fonts.print("LAST GPS / BAT LOW");
            String fix(fieldFix);
            int split = fix.indexOf(' ',5);
            u8g2Fonts.setFont(u8g2_font_helvB12_tf);
            u8g2Fonts.setCursor(8,60);
            u8g2Fonts.print(fix.substring(5,split));
            u8g2Fonts.setFont(u8g2_font_6x12_tf);
            u8g2Fonts.setCursor(8,88);
            u8g2Fonts.print(fix.substring(split+1) + " UTC");
            u8g2Fonts.setCursor(8,108);u8g2Fonts.print(lastDetail);
        }
        display.update();
    } else if (showUI) {
    
        // E-paper keeps this with no power: it is what GLYPH shows while it
        // sleeps, so it says whose it is and how to wake it.
        const int w = display.width();
        display.setRotation(currentScreenRotation);
        display.fillScreen(GxEPD_WHITE);
        display.fillRect(0, 0, w, 44, GxEPD_BLACK);
        u8g2Fonts.setForegroundColor(GxEPD_WHITE);
        u8g2Fonts.setBackgroundColor(GxEPD_BLACK);
        u8g2Fonts.setFont(u8g2_font_helvB18_tf);
        u8g2Fonts.setCursor((w - u8g2Fonts.getUTF8Width("GLYPH")) / 2, 28);
        u8g2Fonts.print("GLYPH");
        if (myName.length()) {
            u8g2Fonts.setFont(u8g2_font_6x12_tf);
            u8g2Fonts.setCursor((w - u8g2Fonts.getUTF8Width(myName.c_str())) / 2, 40);
            u8g2Fonts.print(myName);
        }
        if (battEmptyOnScreen) {
            // Asleep because the cell ran down: an empty battery, top right.
            display.drawRect(w - 30, 16, 20, 11, GxEPD_WHITE);
            display.fillRect(w - 10, 19, 2, 5, GxEPD_WHITE);
        }
        u8g2Fonts.setForegroundColor(GxEPD_BLACK);
        u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
        u8g2Fonts.setFont(u8g2_font_helvB12_tf);
        const char *t = tr_sleeping[currentLang];
        u8g2Fonts.setCursor((w - u8g2Fonts.getUTF8Width(t)) / 2, 70);
        u8g2Fonts.print(t);
        u8g2Fonts.setFont(u8g2_font_helvB08_tf);
        t = tr_wake_boot[currentLang];
        u8g2Fonts.setCursor((w - u8g2Fonts.getUTF8Width(t)) / 2, 92);
        u8g2Fonts.print(t);
        u8g2Fonts.setFont(u8g2_font_5x7_tf);
        t = tr_wake_move[currentLang];
        u8g2Fonts.setCursor((w - u8g2Fonts.getUTF8Width(t)) / 2, 108);
        u8g2Fonts.print(t);
        display.update(); 
    }

    display.powerDown(); 
    radio.sleep(); 
    
    uint32_t sleepTimeMs = DEEP_SLEEP_INTERVAL_MS;
    
    if(gps_ok) {
        if (xSemaphoreTake(i2cMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
            myGNSS.powerOff(sleepTimeMs); 
            xSemaphoreGive(i2cMutex);
        }
    }
    
    esp_sleep_enable_ext1_wakeup(1ULL << BTN_PIN, ESP_EXT1_WAKEUP_ANY_LOW);
    esp_sleep_enable_timer_wakeup((uint64_t)sleepTimeMs * 1000ULL); 

    inDeepSleepMode = true; 
    esp_deep_sleep_start();
}

// A computer on the USB port, i.e. a host sending USB frames. A wall charger
// sends none, so this is false while just charging.
bool usbHostPresent() {
#if defined(ARDUINO_USB_MODE) && ARDUINO_USB_MODE == 1
    return HWCDC::isPlugged();
#else
    return false;
#endif
}

// Standby between two looks at the buttons: light sleep. The chip stops (about
// a quarter of a milliamp instead of some fifteen) and the radio keeps
// listening; a packet wakes it at once. Deep sleep cannot do this on this
// board: the radio's DIO1 is GPIO33 and the Qwiic pins are 43 and 44, and only
// GPIO0-21 wake the ESP32-S3 from it. The Qwiic buttons have no interrupt
// line, so they are read after each nap.
static const uint64_t STANDBY_NAP_US = 200000;

static void standbyNap() {
    // Not in the middle of another task's I2C transfer.
    if (xSemaphoreTake(i2cMutex, pdMS_TO_TICKS(60)) != pdTRUE) { vTaskDelay(1); return; }
    const gpio_num_t dio1 = (gpio_num_t)RADIO_DIO1;
    if (loraListening) {
        gpio_wakeup_enable(dio1, GPIO_INTR_HIGH_LEVEL);
        esp_sleep_enable_gpio_wakeup();
    }
    esp_sleep_enable_timer_wakeup(STANDBY_NAP_US);
    esp_light_sleep_start();                    // BOOT wakes it too (ext1, set in setup)
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_TIMER);
    if (loraListening) {
        esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_GPIO);
        gpio_wakeup_disable(dio1);
    }

    if (buttons_ok) {
        bool a = false, b = false, c = false;
        readButtons(a, b, c);
        raw_A = a; raw_B = b; raw_C = c;
        if (a) latched_pA = true;
        if (b) latched_pB = true;
        if (c) latched_pC = true;
    }
    if (digitalRead(BTN_PIN) == LOW) latched_pB = true;
    static uint8_t naps = 0;
    if (++naps % 5 == 0 && imu_ok) {
        sensors_event_t a, g, tm;
        imu.getEvent(&a, &g, &tm);
        const float m = sqrtf(a.acceleration.x * a.acceleration.x + a.acceleration.y * a.acceleration.y
                              + a.acceleration.z * a.acceleration.z);
        if (fabsf(m - 9.8f) > 1.2f) lastPhysicalMovement = millis();
    }
    xSemaphoreGive(i2cMutex);
    // The other tasks get a turn; every two seconds a longer one, enough for
    // the USB port to notice a computer.
    vTaskDelay(pdMS_TO_TICKS(naps % 10 == 0 ? 8 : 1));
}

// A single snapshot. No periodic refresh, identity or location on this screen.
static void renderStandbySnapshot() {
    const int w = display.width();
    const bool ro = currentLang == 0;
    const bool sample = sht_ok && envAt && millis()-envAt < 30000 &&
        isfinite(currentTemp) && isfinite(currentHum) && currentHum >= 0 && currentHum <= 100;
    display.fillScreen(GxEPD_WHITE);
    display.fillRect(0,0,w,21,GxEPD_BLACK);
    u8g2Fonts.setForegroundColor(GxEPD_WHITE);
    u8g2Fonts.setBackgroundColor(GxEPD_BLACK);
    u8g2Fonts.setFont(u8g2_font_helvB08_tf);
    u8g2Fonts.setCursor(7,15);
    u8g2Fonts.print("GLYPH  /  STANDBY");
    u8g2Fonts.setCursor(w-85,15);
    u8g2Fonts.print(ro ? "LA INTRARE" : "SNAPSHOT");
    u8g2Fonts.setForegroundColor(GxEPD_BLACK);
    u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
    display.drawLine(107,29,107,79,GxEPD_BLACK);
    u8g2Fonts.setCursor(8,39);
    u8g2Fonts.print(ro ? "BATERIE" : "BATTERY");
    u8g2Fonts.setCursor(119,39);
    u8g2Fonts.print(ro ? "SENZOR CARCASA" : "CASE SENSOR");
    u8g2Fonts.setFont(u8g2_font_helvB24_tf);
    u8g2Fonts.setCursor(6,74);
    u8g2Fonts.print(batteryTrustedVoltage()>0.5f ? String(getBatteryPercent())+"%" : String("--"));
    u8g2Fonts.setFont(u8g2_font_helvB12_tf);
    u8g2Fonts.setCursor(119,60);
    u8g2Fonts.print(sample ? String(currentTemp,1)+" C" : String("-- C"));
    u8g2Fonts.setFont(u8g2_font_6x12_tf);
    u8g2Fonts.setCursor(119,77);
    u8g2Fonts.print(sample ? String(currentHum,0)+"% RH" : String("--% RH"));
    display.drawFastHLine(6,85,w-12,GxEPD_BLACK);
    u8g2Fonts.setCursor(8,100);
    u8g2Fonts.print(sdDetected ? "SD OK" : (ro ? "FARA SD" : "NO SD"));
    u8g2Fonts.setCursor(83,100);
    u8g2Fonts.print(liveGnssFix() ? "GPS FIX" : "NO FIX");
    u8g2Fonts.setCursor(165,100);
    u8g2Fonts.print(String(unreadMsgs)+(ro ? " NOI" : " NEW"));
    u8g2Fonts.setCursor(8,116);
    u8g2Fonts.print(ro ? "Orice buton pentru trezire" : "Press any button to wake");
}

void evaluateSleep() {
   
    bool manualShutdown = (raw_A && raw_B && raw_C);

    if (manualShutdown) {
        enterDeepSleep8Min(true); 
    }

    // Plugged into a computer: stay awake. The USB port exists only while the
    // chip is awake, so standby or deep sleep made the COM port vanish and
    // the device looked dead to the flasher and to Arduino IDE. Charging from
    // a wall plug still sleeps as before.
    if (usbHostPresent()) {
        sessionActivityTime = millis();
        return;
    }


    // No sleep while SOS is armed.
    if (sosArmed()) {
        sessionActivityTime = millis();
        return;
    }

    // No standby during a transfer either: standby blanks the screen and cuts
    // the transfer in half, and the download fails with no explanation.
    if (fileTransferBusy() || uploadBusy() || wifiOtaBusy()) {
        sessionActivityTime = millis();
        return;
    }

    // The phone app keeps GLYPH awake while it is linked (CMD_HOLD), or its
    // notifications would stop with standby.
    if (phoneHold && deviceConnected) {
        sessionActivityTime = millis();
        return;
    }

    if (inSetupPage() || isRecording || tripAlert || tripImpactPending) {
        sessionActivityTime = millis(); 
        return; 
    }

    if (imu_ok && (millis() - lastPhysicalMovement < MOVEMENT_KEEPALIVE_MS)) {
        sessionActivityTime = millis();
        return;
    }

    unsigned long inactive = millis() - sessionActivityTime;
    

    if(inactive > (rescuePower ? 45000UL : STANDBY_AFTER_MS) && currentState != STANDBY_MODE && !isRecording) {
        // A book page stays on the glass through standby: e-paper holds it
        // with no power, and a reader who looks away should not come back to
        // a STANDBY box. Any button brings the same page back.
        const bool keepPage = (currentState == PAGE_READER);
        currentState = STANDBY_MODE;
        if (standbyMedical && (medicalFilled() || standbyGps)) {
            display.setRotation(currentScreenRotation);
            renderMedical();
            display.update();
        } else if (!keepPage) {
            display.setRotation(currentScreenRotation);
            renderStandbySnapshot();
            display.update();
        }

        delay(1000);
        display.powerDown();
        
        if(gps_ok) {
            if (xSemaphoreTake(i2cMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
                myGNSS.powerSaveMode(true);
                myGNSS.setMeasurementRate(GPS_RATE_STANDBY_MS);
                xSemaphoreGive(i2cMutex);
            }
        }
        
        dropBleLinks();
        // false: keep the controller's memory. deinit(true) released it for
        // good, so initBLE() on wake failed, createServer() returned NULL and
        // the first use of it rebooted GLYPH.
        BLEDevice::deinit(false);
        // The server and the characteristics are gone with the stack: nothing
        // may notify on them while in standby (the battery check below can
        // send a notice).
        bleStackReleased();
        // The radio stays on (about 5 mA): GLYPH still hears and relays, and
        // wakes up for a teammate's message or a direct one. It used to sleep
        // here, and nothing sent to it after four quiet minutes arrived.
        mtAttention = false;
        radioListen();
        setCpuFrequencyMhz(CPU_MHZ_STANDBY);

 
        while (currentState == STANDBY_MODE) {
            bool wakeUpTriggered = false;

            if (raw_A && raw_B && raw_C) {
                enterDeepSleep8Min(true);
            }

            if (latched_pA || latched_pB || latched_pC) {
                latched_pA = false; latched_pB = false; latched_pC = false;
                wakeUpTriggered = true;
            }

            if (usbHostPresent()) wakeUpTriggered = true;
            const bool asking = serviceSafety();       // "are you OK?"
            if (asking) wakeUpTriggered = true;

            // Public chatter is kept for later; it does not light up the
            // screen. Full speed only while there is a packet to handle.
            rescueTick();
            if (mtWork()) {
                setCpuFrequencyMhz(CPU_MHZ_NORMAL);
                mtPoll();
                serviceMt();
                setCpuFrequencyMhz(CPU_MHZ_STANDBY);
                if (mtAttention) wakeUpTriggered = true;
            }

            // loop() does not run during standby, so the battery is watched
            // from here. Left in standby, the pack used to run flat with no
            // clean shutdown and no "battery empty" notice.
            static unsigned long lastStandbyBatt = 0;
            if (millis() - lastStandbyBatt >= 10000) {
                lastStandbyBatt = millis();
                sampleBattery();
                checkBatteryCutoff();
                fieldTick();
            }


            if (imu_ok && (millis() - lastPhysicalMovement < STANDBY_WAKE_MOVEMENT_MS)) {
                wakeUpTriggered = true;
            }

            if (wakeUpTriggered) {
                currentState = asking ? PAGE_SAFETY : mtAttention ? PAGE_LORA : keepPage ? PAGE_READER : PAGE_MENU_MAIN;
                sessionActivityTime = millis();
                break; 
            }
            
            standbyNap();
        }

      
        setCpuFrequencyMhz(CPU_MHZ_NORMAL);
        // After BLEDevice::deinit() the BLE stack is new, so every flag and
        // pointer must be reset. Left on "connected", checkBLEInput() called
        // startAdvertising() on a stale pServer and the phone could not
        // reconnect after standby.
        bleStackReleased();
        oldDeviceConnected = false;
        introMode = false;
        promptNeedsResend = false;
        initBLE();
        
        if(gps_ok) { 
            if (xSemaphoreTake(i2cMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
                if (currentPowerMode == NORMAL_MODE) {
                    myGNSS.powerSaveMode(false);
                    myGNSS.setMeasurementRate(GPS_RATE_NORMAL_MS);
                } else { 
                    myGNSS.powerSaveMode(true);
                    myGNSS.setMeasurementRate(GPS_RATE_SAVING_MS);
                }
                xSemaphoreGive(i2cMutex);
            }
        }
        radioListen();

        fullRefreshNeeded = true;
        requestUIUpdate = true;
    }
}

bool quickCheckActivity() {
    bool activityDetected = false;
    unsigned long checkStart = millis();

    while (millis() - checkStart < WAKE_CHECK_WINDOW_MS) {
        // Woken by the timer while plugged into a computer: stay up, so the
        // COM port is there for flashing instead of vanishing again.
        if (usbHostPresent()) { activityDetected = true; break; }

        if (xSemaphoreTake(i2cMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            

            if (buttons_ok) {
                bool a = false, b = false, c = false;
                if (readButtons(a, b, c) && (a || b || c)) {
                    activityDetected = true;
                }
            }
            
            if (imu_ok && !activityDetected) {
                sensors_event_t a, g, tm;
                imu.getEvent(&a, &g, &tm);
                float acc_mag = sqrt(a.acceleration.x*a.acceleration.x + 
                                     a.acceleration.y*a.acceleration.y + 
                                     a.acceleration.z*a.acceleration.z);
                                     
                if (fabs(acc_mag - 9.8) > 2.0) { 
                    activityDetected = true;
                }
            }
            
            xSemaphoreGive(i2cMutex);
        }
        
        if (activityDetected) break; 
        
        delay(50); 
    }
    
   
    if (!activityDetected) {
        enterDeepSleep8Min(false); 
    }
    

    return true; 
}