//file name:sensors.ino
//
// Buttons are polled in their own high priority task, separate from everything
// slow that touches I2C. Buttons and GPS used to share one task and one mutex:
// getPositionAccuracy() sends UBX-NAV-HPPOSECEF, which the SAM-M8Q does not
// support, so the call always waited out its 1100 ms timeout holding the mutex
// and presses were lost.
//
// Two things must stay or the stall returns: accuracy from getHorizontalAccEst()
// (hAcc is already in NAV-PVT, no extra I2C), and setAutoPVT(true), which keeps
// getPVT() non-blocking.
// The three buttons, from whichever board has them. Call with the I2C
// mutex held. False when the read failed (the reading is then unchanged).
bool readButtons(bool &a, bool &b, bool &c) {
    if (pcfButtons) {
        if (Wire.requestFrom((int)PCF_BUTTONS_ADDR, 1) != 1) return false;
        const uint8_t v = Wire.read();
        a = !(v & 0x01);
        b = !(v & 0x02);
        c = !(v & 0x04);
        return true;
    }
    mButtons.update();
    a = mButtons.isPressed(0);
    b = mButtons.isPressed(1);
    c = mButtons.isPressed(2);
    return true;
}

void buttonTask(void * pvParameters) {
    TickType_t xLastWakeTime = xTaskGetTickCount();
    bool lastA = false, lastB = false, lastC = false;

    for (;;) {
        if (buttons_ok) {
            // 60 ms is enough: no holder keeps the I2C mutex longer than ~30 ms.
            if (xSemaphoreTake(i2cMutex, pdMS_TO_TICKS(60)) == pdTRUE) {
                bool a = lastA, b = lastB, c = lastC;
                readButtons(a, b, c);
                xSemaphoreGive(i2cMutex);

                raw_A = a;
                raw_B = b;
                raw_C = c;

                if (a && !lastA) { latched_pA = true; lastPhysicalMovement = millis(); }
                if (b && !lastB) { latched_pB = true; lastPhysicalMovement = millis(); }
                if (c && !lastC) { latched_pC = true; lastPhysicalMovement = millis(); }

                lastA = a;
                lastB = b;
                lastC = c;
            }
        }
        vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(BTN_POLL_PERIOD_MS));
    }
}

// Slow task. Every I2C block takes the mutex on its own and releases it at once,
// so it can never block the button task.
void sensorTask(void * pvParameters) {
    TickType_t xLastWakeTime = xTaskGetTickCount();
    unsigned long lastSlowSensorTick = 0;

    for (;;) {

        if (imu_ok) {
            if (xSemaphoreTake(i2cMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
                sensors_event_t a, g, tm;
                bool sampled = imu.getEvent(&a, &g, &tm);
                xSemaphoreGive(i2cMutex);

                static TripImpact detector;
                if (sampled && detector.sample(millis(),a.acceleration.x,a.acceleration.y,
                    a.acceleration.z,tripDetect && !simActive && currentState!=STANDBY_MODE))
                    tripImpactPending=true;
                if (sampled) {
                    fieldYawRate=g.gyro.z;
                    fieldImuAt=millis();
                    currentAx = a.acceleration.x;
                    currentAy = a.acceleration.y;
                    currentAz = a.acceleration.z;
                    float acc_mag = sqrtf(currentAx*currentAx + currentAy*currentAy + currentAz*currentAz);
                    if(acc_mag>18 && !simActive) fieldImpactAt=millis();
                    if (fabsf(acc_mag - 9.8f) > 1.2f) {
                        lastPhysicalMovement = millis();
                    }
                }
            }
        }

        if (millis() - lastSlowSensorTick > 1000) {
            lastSlowSensorTick = millis();
            bool gpsGaveTime = false;

            if (gps_ok && currentPowerMode != STEALTH_MODE) {
                if (xSemaphoreTake(i2cMutex, pdMS_TO_TICKS(30)) == pdTRUE) {
                    // With setAutoPVT(true) this does not block: it returns true
                    // only if the module already delivered a fresh PVT packet.
                    bool fresh = myGNSS.getPVT(0);
                    if (fresh) {
                        hasGpsFix   = myGNSS.getGnssFixOk();
                        gpsTimeValid = myGNSS.getTimeValid();

                        if (gpsTimeValid) {
                            gpsGaveTime = true;
                            gpsYear   = myGNSS.getYear();
                            gpsMonth  = myGNSS.getMonth();
                            gpsDay    = myGNSS.getDay();
                            gpsHour   = myGNSS.getHour();
                            gpsMinute = myGNSS.getMinute();
                            gpsSecond = myGNSS.getSecond();
                        }

                        if (hasGpsFix) {
                            // Atomic write: loop() on the other core cannot read half of
                            // a new latitude together with half of an old one.
                            setGpsPosition((double)myGNSS.getLatitude() / 1e7,
                                           (double)myGNSS.getLongitude() / 1e7,
                                           myGNSS.getAltitudeMSL() / 1e3);
                            lastSIV = myGNSS.getSIV();
                            gnssFixType = myGNSS.getFixType(0);
                            gnssVerticalError = myGNSS.getVerticalAccEst(0) / 1000.0f;
                            gnssPdop = myGNSS.getPDOP(0);

                            lastAccuracy = myGNSS.getHorizontalAccEst() / 1000.0f;   // mm -> meters

                            currentSpeed   = (float)myGNSS.getGroundSpeed() * 0.0036f;
                            currentHeading = (float)myGNSS.getHeading() / 100000.0f;

                            courseError = myGNSS.getHeadingAccEst(0) * 0.00001f;
                            fieldTimeOk = gpsTimeValid && myGNSS.getDateValid(0);
                            lastGnssSampleMs = millis();
                            new_gps_data = true;
                        }
                    }
                    xSemaphoreGive(i2cMutex);
                }
            }

            // GPS time sets the system clock; without it the system clock
            // (kept through deep sleep, set by the phone) stands in.
            serviceClock(gpsGaveTime);

            if (sht_ok) {
                if (xSemaphoreTake(i2cMutex, pdMS_TO_TICKS(30)) == pdTRUE) {
                    sensors_event_t he, te;
                    const bool measured = sht40.getEvent(&he, &te);
                    xSemaphoreGive(i2cMutex);
                    if (measured && isfinite(dewPointC(te.temperature,he.relative_humidity))) {
                        currentTemp = te.temperature;
                        currentHum = he.relative_humidity;
                        envAt = millis();
                    }
                }
            }
        }

        vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(SENSOR_POLL_PERIOD_MS));
    }
}
