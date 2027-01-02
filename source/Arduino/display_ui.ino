String getCardinalDirection(float heading, float speed) {
    if (!gpsCourseValid() || speed < 1.0) return "-";
    heading = fmodf(heading + 360, 360);
    if (heading >= 337.5 || heading < 22.5) return "N";
    if (heading >= 22.5 && heading < 67.5) return "NE";
    if (heading >= 67.5 && heading < 112.5) return "E";
    if (heading >= 112.5 && heading < 157.5) return "SE";
    if (heading >= 157.5 && heading < 202.5) return "S";
    if (heading >= 202.5 && heading < 247.5) return "SW";
    if (heading >= 247.5 && heading < 292.5) return "W";
    if (heading >= 292.5 && heading < 337.5) return "NW";
    return "-";
}

void drawSidebarBtn(int cx, int y, String btn, String action) {
    u8g2Fonts.setFont(u8g2_font_5x7_tf);
    u8g2Fonts.setForegroundColor(GxEPD_BLACK);
    u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
    int btnW = u8g2Fonts.getUTF8Width(btn.c_str());
    int actW = u8g2Fonts.getUTF8Width(action.c_str());
    u8g2Fonts.setCursor(cx - btnW/2, y);
    u8g2Fonts.print(btn);
    if (action.length() > 0) {
        u8g2Fonts.setCursor(cx - actW/2, y + 8);
        u8g2Fonts.print(action);
    }
}

// A small envelope, 13 x 9 px: messages are waiting.
static void drawMailIcon(int x, int y, uint16_t color) {
    display.drawRect(x, y, 13, 9, color);
    display.drawLine(x, y, x + 6, y + 5, color);
    display.drawLine(x + 12, y, x + 6, y + 5, color);
}

void drawHeader(String title, bool isMap = false) {
    if (!isMap) {
        display.fillScreen(GxEPD_WHITE); 
    }
    
    int scrW = display.width(); 
    String timeStr = formatLocalTime();

    // Fixed buffer instead of String concatenation: the header is redrawn on
    // every screen change and was a steady source of heap allocations.
    char batBuf[8];
    snprintf(batBuf, sizeof(batBuf), "%s%d%%",
             batteryCharging() ? "+" : (batteryLow() ? "!" : ""), batteryShownPercent());
    String batStr = batBuf;

    String dirStr = getCardinalDirection(currentHeading, currentSpeed);

    // Broken subsystems show in the title. Otherwise a radio that failed to
    // init looks perfectly normal while transmitting nothing.
    if (!isMap) {
        String bad = healthBadge();
        if (bad.length() > 0) {
            if (title == "GLYPH") title = "GLYPH - NO " + bad;
            else title += " (NO " + bad + ")";
        }
    }

    if (isMap) {
        u8g2Fonts.setFont(u8g2_font_helvB10_tf); 
        u8g2Fonts.setForegroundColor(GxEPD_BLACK); 
        u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
        
        int timeW = u8g2Fonts.getUTF8Width(timeStr.c_str());
        display.fillRect(4, 2, timeW + 4, 14, GxEPD_WHITE); 
        u8g2Fonts.setCursor(6, 14); 
        u8g2Fonts.print(timeStr.c_str());

        u8g2Fonts.setFont(u8g2_font_helvB08_tf);
        int dirW = u8g2Fonts.getUTF8Width(dirStr.c_str());
        display.fillRect(timeW + 14, 2, dirW + 4, 12, GxEPD_WHITE);
        u8g2Fonts.setCursor(timeW + 16, 12);
        u8g2Fonts.print(dirStr.c_str());

        int batW = u8g2Fonts.getUTF8Width(batStr.c_str());
        display.fillRect(scrW - batW - 4, 2, batW + 4, 12, GxEPD_WHITE);
        u8g2Fonts.setCursor(scrW - batW - 2, 12);
        u8g2Fonts.print(batStr);

        if (unreadMsgs > 0) {
            int mx = timeW + dirW + 26;
            display.fillRect(mx - 2, 2, 17, 13, GxEPD_WHITE);
            drawMailIcon(mx, 4, GxEPD_BLACK);
        }
    } else {
        display.fillRoundRect(0, 0, scrW, 20, 0, GxEPD_BLACK); 
        u8g2Fonts.setForegroundColor(GxEPD_WHITE); 
        u8g2Fonts.setBackgroundColor(GxEPD_BLACK);
        
        if (title.startsWith("GLYPH")) { 
            if (healthBadge().length() > 0) u8g2Fonts.setFont(u8g2_font_helvB10_tf); 
            else u8g2Fonts.setFont(u8g2_font_helvB12_tf); 
            u8g2Fonts.setCursor(6, 16); 
        } else { 
            u8g2Fonts.setFont(u8g2_font_helvB10_tf); 
            u8g2Fonts.setCursor(6, 15); 
        }
        u8g2Fonts.print(title);
        
        u8g2Fonts.setFont(u8g2_font_helvB10_tf); 
        int timeW = u8g2Fonts.getUTF8Width(timeStr.c_str()); 
        int batW = u8g2Fonts.getUTF8Width(batStr.c_str());
        
        u8g2Fonts.setCursor(scrW - batW - 6, 15); 
        u8g2Fonts.print(batStr);
        u8g2Fonts.setCursor(scrW - batW - timeW - 14, 15); 
        u8g2Fonts.print(timeStr.c_str()); 
        

        u8g2Fonts.setFont(u8g2_font_helvB08_tf);
        int dirW = u8g2Fonts.getUTF8Width(dirStr.c_str());
        u8g2Fonts.setCursor(scrW - batW - timeW - dirW - 22, 14);
        u8g2Fonts.print(dirStr.c_str());

        if (unreadMsgs > 0) drawMailIcon(scrW - batW - timeW - dirW - 40, 6, GxEPD_WHITE);
    }
}

// Scale bar in round lengths. scale is pixels per degree of latitude.
static void drawScaleBar(double scale, int x, int y) {
    if (scale <= 0) return;
    const double mPerPx = 111320.0 / scale;
    static const long nice[] = { 5, 10, 20, 50, 100, 200, 500, 1000, 2000, 5000,
                                 10000, 20000, 50000, 100000, 200000 };
    long meters = 0;
    int px = 0;
    for (unsigned i = 0; i < sizeof(nice) / sizeof(nice[0]); i++) {
        int p = (int)(nice[i] / mPerPx);
        if (p > 56) break;
        if (p >= 10) { meters = nice[i]; px = p; }
    }
    if (meters == 0) return;

    char label[12];
    if (meters >= 1000) snprintf(label, sizeof(label), "%ldkm", meters / 1000);
    else snprintf(label, sizeof(label), "%ldm", meters);

    u8g2Fonts.setFont(u8g2_font_5x7_tf);
    u8g2Fonts.setForegroundColor(GxEPD_BLACK);
    u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
    const int lw = u8g2Fonts.getUTF8Width(label);
    display.fillRect(x - 2, y - 8, px + lw + 8, 11, GxEPD_WHITE);
    display.drawFastHLine(x, y, px, GxEPD_BLACK);
    display.drawFastHLine(x, y - 1, px, GxEPD_BLACK);
    display.drawFastVLine(x, y - 4, 5, GxEPD_BLACK);
    display.drawFastVLine(x + px - 1, y - 4, 5, GxEPD_BLACK);
    u8g2Fonts.setCursor(x + px + 3, y + 1);
    u8g2Fonts.print(label);
}

static String formatMapDist(double dKm) {
    if (dKm <= 0.001) return "0m";
    if (dKm < 1.0) return String((int)(dKm * 1000.0)) + "m";
    return String(dKm, dKm < 10.0 ? 2 : 1) + "km";
}

void renderMap() {
    display.fillScreen(GxEPD_WHITE);

    int scrW = display.width();
    int scrH = GLASS_H;
    int rightPanelW = 30;
    int contentW = scrW - rightPanelW;
    int cx = contentW + rightPanelW / 2;

    display.drawLine(contentW, 0, contentW, scrH, GxEPD_BLACK);
    display.drawLine(contentW, 20, scrW, 20, GxEPD_BLACK);

    // A sparse dot grid when there is no relief to give the map a texture.
    auto drawGrid = [&]() {
        for (int i = 10; i < contentW; i += 40)
            for (int j = 10; j < scrH; j += 40) display.drawPixel(i, j, GxEPD_BLACK);
    };

    int mapCX = contentW / 2;
    int mapCY = scrH / 2;

    // The cache is filled when a route is chosen or arrives. This catches a
    // route restored at boot. Comparing the name the cache was built from
    // keeps the same file from being parsed twice, which the old check did
    // after every upload.
    if (currentKmlOverlay != "" && kmlCacheFor != currentKmlOverlay) loadKMLCache();
    if (currentKmlOverlay == "") kmlCacheValid = false;

    const bool hasRoute = (currentKmlOverlay != "" && kmlCacheValid);
    const bool hasFix   = (liveGnssFix() || simActive);
    int zoom = mapZoomLevel;
    if(zoom>=ZOOM_EUROPE && zoom<=ZOOM_CITIES) { renderPolitical(zoom); return; }
    if (zoom == ZOOM_ROUTE && !hasRoute) zoom = ZOOM_FIT;

    // The track walked is drawn only while recording: kept between
    // sessions it showed GPS drift at home and old places as straight lines.
    const int trail = isRecording ? breadcrumbIdx : 0;
    mapHadFix = hasFix;
    mapDrawnAt = millis();
    double south=0, west=0, north=0, east=0;
    const bool roads = sdMapBounds(south, west, north, east);
    const bool last = !hasFix && mapHasLast;
    const bool overview = roads && !hasRoute && !trail && (!hasFix && !last || zoom == ZOOM_FIT);
    const bool hasMapContent = hasFix || last || trail > 0 || hasRoute || roads;
    bool lastVisible = false, streetsVisible = false, atlasVisible=false;

    // One coherent position read for the whole render, so the map cannot mix
    // a latitude from one fix with a longitude from the next.
    double posLat, posLon;
    getGpsPosition(posLat, posLon);
    if (last) { posLat = mapLastLat; posLon = mapLastLon; }
    else if (!hasFix && trail) { posLat = breadcrumbs[trail-1].lat; posLon = breadcrumbs[trail-1].lon; }
    double scale = 0;

    if (hasMapContent) {
        double centerLat = posLat;
        double centerLon = posLon;
        if (!hasFix && !last && hasRoute) {
            centerLat = (kmlCacheMinLat + kmlCacheMaxLat) / 2.0;
            centerLon = (kmlCacheMinLon + kmlCacheMaxLon) / 2.0;
        }

        if (overview || zoom == ZOOM_FIT || zoom == ZOOM_ROUTE) {
            double minLat, maxLat, minLon, maxLon;

            if (overview) {
                minLat = south; maxLat = north; minLon = west; maxLon = east;
            } else if (zoom == ZOOM_ROUTE) {
                // The whole route and nothing else: an old track or a fix far
                // away used to shrink a route sent from the phone to a dot.
                minLat = kmlCacheMinLat; maxLat = kmlCacheMaxLat;
                minLon = kmlCacheMinLon; maxLon = kmlCacheMaxLon;
            } else {
                minLat = maxLat = centerLat;
                minLon = maxLon = centerLon;
                // Far from the route (at home, planning it): the route alone,
                // big enough to see it and its relief, not a dot beside you.
                bool farFromRoute = false;
                if (hasRoute && hasFix) {
                    const double padLat = (kmlCacheMaxLat - kmlCacheMinLat) * 0.6 + 0.01;
                    const double padLon = (kmlCacheMaxLon - kmlCacheMinLon) * 0.6 + 0.01;
                    farFromRoute = posLat < kmlCacheMinLat - padLat || posLat > kmlCacheMaxLat + padLat
                                || posLon < kmlCacheMinLon - padLon || posLon > kmlCacheMaxLon + padLon;
                }
                if (farFromRoute) {
                    minLat = kmlCacheMinLat; maxLat = kmlCacheMaxLat;
                    minLon = kmlCacheMinLon; maxLon = kmlCacheMaxLon;
                } else if (hasFix || trail > 0) {
                    minLat = maxLat = posLat;
                    minLon = maxLon = posLon;
                    for (int i = 0; i < trail; i++) {
                        if (breadcrumbs[i].lat < minLat) minLat = breadcrumbs[i].lat;
                        if (breadcrumbs[i].lat > maxLat) maxLat = breadcrumbs[i].lat;
                        if (breadcrumbs[i].lon < minLon) minLon = breadcrumbs[i].lon;
                        if (breadcrumbs[i].lon > maxLon) maxLon = breadcrumbs[i].lon;
                    }
                } else if (hasRoute) {
                    minLat = kmlCacheMinLat; maxLat = kmlCacheMaxLat;
                    minLon = kmlCacheMinLon; maxLon = kmlCacheMaxLon;
                }
                if (hasRoute) {
                    if (kmlCacheMinLat < minLat) minLat = kmlCacheMinLat;
                    if (kmlCacheMaxLat > maxLat) maxLat = kmlCacheMaxLat;
                    if (kmlCacheMinLon < minLon) minLon = kmlCacheMinLon;
                    if (kmlCacheMaxLon > maxLon) maxLon = kmlCacheMaxLon;
                }
            }

            double dLat = (maxLat - minLat) * 1.15;
            double dLon = (maxLon - minLon) * 1.15;
            if (dLat < 0.0005) dLat = 0.0005;
            if (dLon < 0.0005) dLon = 0.0005;
            centerLat = (minLat + maxLat) / 2.0;
            centerLon = (minLon + maxLon) / 2.0;
            double cosL = cos(centerLat * PI / 180.0);
            double scaleLat = (scrH / 2.0 - 12) / (dLat / 2.0);
            double scaleLon = (contentW / 2.0 - 12) / ((dLon / 2.0) * cosL);
            scale = min(scaleLat, scaleLon);
        } else {
            const double span = zoom==ZOOM_REGION ? .18 : zoom==ZOOM_HILLS ? .045 :
                (zoom == ZOOM_MID) ? MAP_SPAN_MID_DEG : MAP_SPAN_NEAR_DEG;
            double cosL = cos(centerLat * PI / 180.0);
            double scaleLat = (scrH / 2.0 - 15) / (span / 2.0);
            double scaleLon = (contentW / 2.0 - 15) / ((span / 2.0) * cosL);
            scale = min(scaleLat, scaleLon);
        }

        double cosLat = cos(centerLat * PI / 180.0);
        mapDrawnLat = posLat;
        mapDrawnLon = posLon;
        mapDrawnScale = scale;

        // Relief from the app, dotted, under everything else.
        streetsVisible=drawRoads(centerLat,centerLon,scale,cosLat,mapCX,mapCY,contentW,scrH,zoom);
        atlasVisible=drawAtlas(centerLat,centerLon,scale,cosLat,mapCX,mapCY,contentW,scrH,zoom);
        bool relief = (!atlasVisible || zoom==ZOOM_NEAR) && drawTerrain(centerLat, centerLon, scale, cosLat, mapCX, mapCY, contentW, scrH, false);
        streetsVisible = streetsVisible || (roads && drawTerrain(centerLat, centerLon, scale, cosLat, mapCX, mapCY, contentW, scrH, true));
        if (!atlasVisible && !relief && !streetsVisible) drawGrid();

        // Drawn from RAM: the route stays on the map even if the card comes out.
        // On the route, the part behind you is solid and the part ahead dashed.
        if (hasRoute) {
            int walkedTo = -1;
            if (hasFix) {
                double offKm;
                const int near = routeNearestIndex(posLat, posLon, offKm);
                if (near >= 0 && offKm <= ROUTE_OFF_KM) walkedTo = near;
            }
            drawKMLOverlay(centerLat, centerLon, scale, cosLat, mapCX, mapCY, walkedTo, contentW, scrH);
        }

        // Match the segment breaks in the recording, even without a card.
        for (int i = 0; i + 1 < trail; i++) {
            if (trailBreak[(i+1)/8] & (1u << ((i+1)%8))) continue;
            if (calculateDistance(breadcrumbs[i].lat, breadcrumbs[i].lon,
                                  breadcrumbs[i + 1].lat, breadcrumbs[i + 1].lon) > .25) continue;
            float x0 = mapCX + (breadcrumbs[i].lon - centerLon) * scale * cosLat;
            float y0 = mapCY - (breadcrumbs[i].lat - centerLat) * scale;
            float x1 = mapCX + (breadcrumbs[i + 1].lon - centerLon) * scale * cosLat;
            float y1 = mapCY - (breadcrumbs[i + 1].lat - centerLat) * scale;
            if (!glyphClipSegment(x0, y0, x1, y1, -2, -2, contentW + 1, scrH + 1)) continue;
            glyphPatternLine(lroundf(x0), lroundf(y0), lroundf(x1), lroundf(y1), 1, 0, 0,
                             [&](int x, int y) { display.fillRect(x, y, 2, 2, GxEPD_BLACK); });
        }

        if (!simActive) routeFlag();
        if (!simActive) tripMap(centerLat,centerLon,scale,cosLat,mapCX,mapCY,contentW,scrH);
        if (hasFix || last) {
            int userX = mapCX + (posLon - centerLon) * scale * cosLat;
            int userY = mapCY - (posLat - centerLat) * scale;
            if (userX < 4 || userX >= contentW-4 || userY < 24 || userY >= scrH-4) {
                // Never wrap a far-away fix into the map via 16-bit pixel coordinates.
            } else if (last) {
                lastVisible = true;
                display.fillCircle(userX,userY,6,GxEPD_WHITE);
                display.drawLine(userX-4,userY-4,userX+4,userY+4,GxEPD_BLACK);
                display.drawLine(userX-4,userY+4,userX+4,userY-4,GxEPD_BLACK);
            } else if (gpsCourseValid() && currentSpeed >= MAP_ARROW_MIN_KMH) {
                // Moving: an arrow the way you are heading, white-edged so it
                // stays readable on top of the route.
                const float a = currentHeading * PI / 180.0f;
                const float fx = sinf(a), fy = -cosf(a);       // forward on screen
                const float rx = -fy, ry = fx;                   // to the right
                auto arrow = [&](float s, uint16_t color) {
                    const int tx = userX + lroundf(fx * 8 * s),  ty = userY + lroundf(fy * 8 * s);
                    const int lx = userX + lroundf((-fx * 5 - rx * 6) * s), ly = userY + lroundf((-fy * 5 - ry * 6) * s);
                    const int qx = userX + lroundf((-fx * 5 + rx * 6) * s), qy = userY + lroundf((-fy * 5 + ry * 6) * s);
                    const int nx = userX + lroundf(-fx * 2 * s), ny = userY + lroundf(-fy * 2 * s);
                    display.fillTriangle(tx, ty, lx, ly, nx, ny, color);
                    display.fillTriangle(tx, ty, nx, ny, qx, qy, color);
                };
                arrow(1.45f, GxEPD_WHITE);
                arrow(1.0f, GxEPD_BLACK);
            } else {
                display.fillCircle(userX, userY, 6, GxEPD_WHITE);
                display.fillCircle(userX, userY, 4, GxEPD_BLACK);
                display.fillCircle(userX, userY, 2, GxEPD_WHITE);
            }
        }
    } else {
        drawGrid();
    }

    if(isRecording) {
        display.fillRoundRect(4, scrH - 24, 48, 20, 4, GxEPD_BLACK);
        display.fillCircle(14, scrH - 14, 4, GxEPD_WHITE);
        u8g2Fonts.setForegroundColor(GxEPD_WHITE);
        u8g2Fonts.setBackgroundColor(GxEPD_BLACK);
        u8g2Fonts.setFont(u8g2_font_helvB08_tf);
        u8g2Fonts.setCursor(22, scrH - 10);
        u8g2Fonts.print("REC");
    }

    if (!hasFix) {
        u8g2Fonts.setForegroundColor(GxEPD_BLACK);
        u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
        u8g2Fonts.setFont(u8g2_font_helvB10_tf);
        String warning = tr_gps[currentLang];
        if (lastVisible) warning = "NO GPS  X " + String((millis()-mapLastAt)/60000UL) + "m ago";
        else if (!hasMapContent) warning = "NO GPS   C: KML";
        int tw = u8g2Fonts.getUTF8Width(warning.c_str());
        display.fillRect((contentW - tw)/2 - 2, 23, tw + 4, 16, GxEPD_WHITE);
        u8g2Fonts.setCursor((contentW - tw)/2, 35);
        u8g2Fonts.print(warning);
    }
    display.fillRect(contentW-34,22,33,13,GxEPD_WHITE);
    u8g2Fonts.setFont(u8g2_font_5x7_tr);
    u8g2Fonts.setForegroundColor(GxEPD_BLACK);
    u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
    u8g2Fonts.setCursor(contentW-32,32);
    u8g2Fonts.print(simActive ? "SIM" : atlasVisible?"EU":streetsVisible ? "SD" : "");
    u8g2Fonts.setCursor(contentW-15,32);
    u8g2Fonts.print("N");
    display.fillTriangle(contentW-6,23,contentW-9,31,contentW-3,31,GxEPD_BLACK);

    display.fillRect(contentW, 0, rightPanelW, scrH, GxEPD_WHITE);
    display.drawLine(contentW, 0, contentW, scrH, GxEPD_BLACK);
    display.drawLine(contentW, 20, scrW, 20, GxEPD_BLACK);

    drawHeader("", true);

    if (hasMapContent && scale > 0) drawScaleBar(scale, isRecording ? 58 : 6, scrH - 5);

    // Bottom right: what is useful now. Recording: distance walked. Following
    // a route with a fix: what is left of it, or how far off it you are.
    // Otherwise the route length, or the distance of the last session.
    String distStr;
    double offKm = 0, leftKm = 0;
    if (isRecording) {
        distStr = formatMapDist(sessionTotalDistance);
    } else if (hasRoute) {
        if (hasFix && routeProgress(posLat, posLon, offKm, leftKm)) {
            distStr = (offKm > ROUTE_OFF_KM) ? "OFF " + formatMapDist(offKm)
                                             : formatMapDist(leftKm) + " LEFT";
        } else {
            distStr = formatMapDist(kmlCacheDistance);
        }
    } else {
        distStr = formatMapDist(sessionTotalDistance);
    }

    if (!isRecording && !hasRoute && (zoom==ZOOM_HILLS || zoom==ZOOM_REGION) && hasFix) {
        distStr=atlasVisible ? (zoom==ZOOM_HILLS?"EU 50m":"EU 200m") : !sdDetected?"NO SD":"NO EU";
    }
    if (returningRoute && hasRoute) {
        distStr = routeBreaks ? "BACK GAP " : "BACK ";
        if (!hasFix) distStr += "NO GPS";
        else if (routeProgress(posLat,posLon,offKm,leftKm))
            distStr += offKm > ROUTE_OFF_KM ? "OFF " + formatMapDist(offKm) : formatMapDist(leftKm);
    }

    // Small: the map is what matters, the number is a glance.
    u8g2Fonts.setForegroundColor(GxEPD_BLACK);
    u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
    u8g2Fonts.setFont(u8g2_font_helvB08_tf);
    int dw = u8g2Fonts.getUTF8Width(distStr.c_str());
    display.fillRect(contentW - dw - 7, scrH - 12, dw + 4, 12, GxEPD_WHITE);
    u8g2Fonts.setCursor(contentW - dw - 5, scrH - 3);
    u8g2Fonts.print(distStr.c_str());

    // The height you are at, top left, to read against the contour labels.
    if (hasFix) {
        double aLat, aLon;
        float alt;
        getGpsPosition(aLat, aLon, alt);
        char altStr[16];
        snprintf(altStr, sizeof(altStr), "%dm", (int)lroundf(alt));
        const int aw = u8g2Fonts.getUTF8Width(altStr);
        display.fillRect(2, 23, aw + 13, 12, GxEPD_WHITE);
        display.fillTriangle(4, 32, 8, 25, 12, 32, GxEPD_BLACK);
        u8g2Fonts.setCursor(14, 32);
        u8g2Fonts.print(altStr);
    }

    const char* zoomTxt = zoom==ZOOM_HILLS?"5KM":zoom==ZOOM_REGION?"20KM":(zoom == ZOOM_ROUTE) ? "ROUTE" :
                          (zoom == ZOOM_MID)   ? "1KM"   :
                          (zoom == ZOOM_NEAR)  ? "200M"  : "FIT";
    drawSidebarBtn(cx, 30, "A", "EXT");
    drawSidebarBtn(cx, 58, "C", "KML");
    drawSidebarBtn(cx, 86, "B", zoomTxt);
    drawSidebarBtn(cx, 110, "AB", "REC");
}

void renderKmlList() {
    drawHeader("EXPLORED", false);
    int scrW = display.width(); 
    int scrH = GLASS_H;
    int rightPanelW = 30;
    int contentW = scrW - rightPanelW;
    int cx = contentW + rightPanelW / 2;

    display.drawLine(contentW, 20, contentW, scrH, GxEPD_BLACK);
    u8g2Fonts.setFont(u8g2_font_6x10_tf);

    int startY = 35; 
    int maxVisible = 6; 
    int startIdx = 0;
    
    if (kmlFileCount == 0) {
        display.fillRoundRect(4, startY - 10, contentW - 8, 14, 2, GxEPD_BLACK);
        u8g2Fonts.setForegroundColor(GxEPD_WHITE); 
        u8g2Fonts.setBackgroundColor(GxEPD_BLACK);
        u8g2Fonts.setCursor(8, startY); 
        u8g2Fonts.print("< NO OVERLAY >");
        
        u8g2Fonts.setForegroundColor(GxEPD_BLACK); 
        u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
        u8g2Fonts.setCursor(8, startY + 25);
        if (!sdDetected) {
            u8g2Fonts.print("SD CARD ERROR!");
        } else {
            u8g2Fonts.print("NO KML FOUND!");
        }
        kmlSelectionIndex = 0; 
    } else {
        if (kmlSelectionIndex > maxVisible - 1) {
            startIdx = kmlSelectionIndex - (maxVisible - 1);
        }

        for(int i = 0; i < maxVisible; i++) {
            int idx = startIdx + i; 
            if (idx >= kmlFileCount) break;
            int y = startY + (i * 16);
            if (idx == kmlSelectionIndex) {
                display.fillRoundRect(4, y - 10, contentW - 8, 14, 2, GxEPD_BLACK);
                u8g2Fonts.setForegroundColor(GxEPD_WHITE); 
                u8g2Fonts.setBackgroundColor(GxEPD_BLACK);
            } else {
                u8g2Fonts.setForegroundColor(GxEPD_BLACK); 
                u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
            }
            const String &entry = kmlFiles[idx];
            // The route on the map now is marked; the one in GLYPH's own
            // memory (not on the card) says so.
            bool active = (idx > 0 && currentKmlOverlay
                           == (isMemRoute(entry) ? entry : "/" + entry));
            String fName = routeDisplayName(entry);
            if (isMemRoute(entry)) fName = "MEM " + fName;
            if (active) fName = "* " + fName; 
            u8g2Fonts.setCursor(8, y); 
            u8g2Fonts.print(fName.c_str()); 
        }
    }

    drawSidebarBtn(cx, 30, "A", "UP");
    drawSidebarBtn(cx, 58, "C", "DWN");
    drawSidebarBtn(cx, 86, "B", "SEL");
    drawSidebarBtn(cx, 110, "hA", "EXT");
}

void renderClock() {
    drawHeader(tr_sensors_title[currentLang], false); 
    int scrW = display.width(); 
    int scrH = GLASS_H;
    int rightPanelW = 30;
    int contentW = scrW - rightPanelW;
    int cx = contentW + rightPanelW / 2;
    
    display.drawLine(contentW, 20, contentW, scrH, GxEPD_BLACK);

    u8g2Fonts.setForegroundColor(GxEPD_BLACK); 
    u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
    
    String timeStr = formatLocalTime();
    char fullDate[32] = "--/--/--";

    if((gps_ok || simActive) && gpsTimeValid){
        int y, mo, d, h, mi, s;
        getLocalDateTime(y, mo, d, h, mi, s);
        snprintf(fullDate, sizeof(fullDate), "%02d/%02d/%02d", d, mo, y % 100);
    }
    
    int startY = 48; 
    u8g2Fonts.setFont(u8g2_font_logisoso24_tn); 
    u8g2Fonts.setCursor((contentW - u8g2Fonts.getUTF8Width(timeStr.c_str())) / 2, startY); 
    u8g2Fonts.print(timeStr.c_str());
    
    startY += 20; 
    u8g2Fonts.setFont(u8g2_font_6x10_tf); 
    char dateInfo[64];
    snprintf(dateInfo, sizeof(dateInfo), "DATE: %s", fullDate);
    u8g2Fonts.setCursor((contentW - u8g2Fonts.getUTF8Width(dateInfo)) / 2, startY); 
    u8g2Fonts.print(dateInfo);
    
    startY += 14; 
    char gpsInfo[64];
    double clkLat, clkLon;
    getGpsPosition(clkLat, clkLon);
    snprintf(gpsInfo, sizeof(gpsInfo), "LAT: %.4f | LON: %.4f", clkLat, clkLon);
    u8g2Fonts.setCursor((contentW - u8g2Fonts.getUTF8Width(gpsInfo)) / 2, startY); 
    u8g2Fonts.print(gpsInfo);

    startY += 14; 
    char altInfo[64];
    snprintf(altInfo, sizeof(altInfo), "ALT: %.1fm | SATS: %d", lastAlt, lastSIV);
    u8g2Fonts.setCursor((contentW - u8g2Fonts.getUTF8Width(altInfo)) / 2, startY);
    u8g2Fonts.print(altInfo);
    
    startY += 14; 
    char envInfo[64]; 
    if (envAt && millis()-envAt < 30000UL)
        snprintf(envInfo,sizeof(envInfo),"%.1fC  %.0f%%  DEW %.1fC",currentTemp,currentHum,dewPointC(currentTemp,currentHum));
    else strlcpy(envInfo,"ENV --",sizeof(envInfo));
    u8g2Fonts.setCursor((contentW - u8g2Fonts.getUTF8Width(envInfo)) / 2, startY); 
    u8g2Fonts.print(envInfo);

    if (!batteryLow() && fieldDrain.minutes >= 10) {
        char eta[36];
        snprintf(eta,sizeof(eta),"~%dh%02dm to 20%%",fieldDrain.minutes/60,fieldDrain.minutes%60);
        u8g2Fonts.setFont(u8g2_font_5x7_tf);
        u8g2Fonts.setCursor(8,120);
        u8g2Fonts.print(eta);
    }
    if (batteryLow()) {
        startY = 120;
        u8g2Fonts.setFont(u8g2_font_helvB08_tf);
        int bw = u8g2Fonts.getUTF8Width(tr_batt_low[currentLang]);
        u8g2Fonts.setCursor((contentW - bw) / 2, startY);
        u8g2Fonts.print(tr_batt_low[currentLang]);
    }

    drawSidebarBtn(cx, 60, "A", "EXT");
}

void renderLoRa() {
    unreadMsgs = 0;   // read now
    drawHeader(groupMode() ? mtScreenText(groupName()) : String(secureMode ? tr_secure_rx[currentLang] : tr_public_rx[currentLang]), false);
    int scrW = display.width();
    int scrH = GLASS_H;
    int rightPanelW = 30;
    int contentW = scrW - rightPanelW;
    int cx = contentW + rightPanelW / 2;

    display.drawLine(contentW, 20, contentW, scrH, GxEPD_BLACK);
    u8g2Fonts.setForegroundColor(GxEPD_BLACK); 
    u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
    
    if(loraMsgCount == 0) { 
        u8g2Fonts.setFont(u8g2_font_helvB08_tf);
        int tw = u8g2Fonts.getUTF8Width(tr_no_msg[currentLang]);
        u8g2Fonts.setCursor((contentW - tw)/2, 70); 
        u8g2Fonts.print(tr_no_msg[currentLang]); 
    } else {
        u8g2Fonts.setFont(u8g2_font_6x10_tf);
        int yPos = 25;
        for(int i = 0; i < loraMsgCount; i++) {
            if (yPos > scrH - 5) break;
            String text = loraHistory[i];
            int startY = yPos;
            while(text.length() > 0 && yPos < scrH) {
                int splitIdx = text.length();
                while(splitIdx > 0 && u8g2Fonts.getUTF8Width(text.substring(0, splitIdx).c_str()) > contentW - 16) {
                    splitIdx--;
                }
                if (splitIdx < text.length()) {
                    int lastSpace = text.substring(0, splitIdx).lastIndexOf(' ');
                    if (lastSpace > 0) splitIdx = lastSpace;
                }
                if (splitIdx == 0) splitIdx = 1;
                String line = text.substring(0, splitIdx);
                u8g2Fonts.setCursor(8, yPos + 10);
                u8g2Fonts.print(line.c_str());
                yPos += 14; 
                text = text.substring(splitIdx);
                text.trim();
            }
            display.drawRoundRect(4, startY, contentW - 8, yPos - startY + 2, 2, GxEPD_BLACK);
            yPos += 8; 
        }
    }
    
    drawSidebarBtn(cx, 30, "A", "EXT");
    drawSidebarBtn(cx, 58, "B", "WRT");
    drawSidebarBtn(cx, 86, "C", "MOD");
    drawSidebarBtn(cx, 110, "MOD:", groupMode() ? "GRP" : secureMode ? "SEC" : "PUB");
}

void renderMenuTeam() {
    drawHeader(tr_team_dash[currentLang], false);
    int scrW = display.width();
    int scrH = GLASS_H;
    int rightPanelW = 30;
    int contentW = scrW - rightPanelW;
    int cx = contentW + rightPanelW / 2;

    display.drawLine(contentW, 20, contentW, scrH, GxEPD_BLACK);
    u8g2Fonts.setForegroundColor(GxEPD_BLACK); 
    u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
    u8g2Fonts.setFont(u8g2_font_helvB10_tf);
    
    String teamLabel = String(tr_team[currentLang]) + ": " + myTeam;
    u8g2Fonts.setCursor(4, 35); 
    u8g2Fonts.print(teamLabel.c_str());
    display.drawLine(4, 42, contentW - 4, 42, GxEPD_BLACK);
    
    u8g2Fonts.setFont(u8g2_font_6x10_tf); 
    int yPos = 56;
    if (teammateCount == 0) {
        int tw = u8g2Fonts.getUTF8Width(tr_no_team[currentLang]);
        u8g2Fonts.setCursor((contentW - tw)/2, 75); 
        u8g2Fonts.print(tr_no_team[currentLang]);
    } else {
        double myLat, myLon;
        getGpsPosition(myLat, myLon);
        for (int i = 0; i < teammateCount; i++) {
            float dist = calculateDistance(myLat, myLon, teammates[i].lat, teammates[i].lon);
            String distStr = (dist < 1.0) ? String(dist * 1000, 0) + "m" : String(dist, 1) + "km";
            unsigned long passed = millis() - teammates[i].lastSeen;
            int mins = passed / 60000; 
            String timeStr = (mins < 1) ? "NOW" : String(mins) + "m";
            u8g2Fonts.setCursor(4, yPos); 
            u8g2Fonts.print(teammates[i].name.c_str());
            String rightText = distStr + "|" + timeStr;
            int rw = u8g2Fonts.getUTF8Width(rightText.c_str());
            u8g2Fonts.setCursor(contentW - rw - 4, yPos); 
            u8g2Fonts.print(rightText.c_str());
            yPos += 16; 
            if (yPos > 100) break; 
        }
    }
    
    drawSidebarBtn(cx, 40, "A", "EXT");
    drawSidebarBtn(cx, 75, "B", "EDIT");
}

void renderKeyboard() {
    const String to = draftToName();
    renderTextEditor(to.length() ? to.c_str() : tr_compose[currentLang], msgDraft, "SND");
}

void renderTeamNameEdit() {
    renderTextEditor(tr_team_name[currentLang], teamDraft, "SAV");
}

void renderMenuLang(bool initMode = false) {
    if (!initMode) drawHeader(tr_lang[currentLang], false);
    else { 
        display.fillScreen(GxEPD_WHITE); 
        u8g2Fonts.setForegroundColor(GxEPD_BLACK); 
        u8g2Fonts.setBackgroundColor(GxEPD_WHITE); 
        u8g2Fonts.setFont(u8g2_font_helvB12_tf); 
        u8g2Fonts.setCursor((display.width() - u8g2Fonts.getUTF8Width(tr_welcome[currentLang]))/2, 20); 
        u8g2Fonts.print(tr_welcome[currentLang]); 
    } 
    
    int scrW = display.width(), scrH = GLASS_H;
    int rightPanelW = initMode ? 0 : 30;
    int contentW = scrW - rightPanelW;

    if (!initMode) display.drawLine(contentW, 20, contentW, scrH, GxEPD_BLACK);
    int startY = initMode ? 25 : 35; 
    
    u8g2Fonts.setFont(u8g2_font_helvB12_tf); 
    display.fillRoundRect(4, startY + 10, contentW - 8, 40, 4, GxEPD_BLACK);
    u8g2Fonts.setForegroundColor(GxEPD_WHITE); 
    u8g2Fonts.setBackgroundColor(GxEPD_BLACK);
    
    if (initMode) {
        u8g2Fonts.setCursor(14, startY + 36); u8g2Fonts.print("<"); 
        u8g2Fonts.setCursor(contentW - 24, startY + 36); u8g2Fonts.print(">");
    }
    
    int textW = u8g2Fonts.getUTF8Width(langNames[tempLangSelection]); 
    u8g2Fonts.setCursor((contentW - textW) / 2, startY + 36); 
    u8g2Fonts.print(langNames[tempLangSelection]);
    
    if (initMode) {
        u8g2Fonts.setForegroundColor(GxEPD_BLACK); 
        u8g2Fonts.setBackgroundColor(GxEPD_WHITE); 
        u8g2Fonts.setFont(u8g2_font_helvB08_tf); 
        String hint = "A: <-  |  C: ->";
        u8g2Fonts.setCursor((contentW - u8g2Fonts.getUTF8Width(hint.c_str()))/2, scrH - 28); 
        u8g2Fonts.print(hint.c_str());
        
        int boxW = u8g2Fonts.getUTF8Width("B: OK") + 16;
        display.fillRoundRect((contentW - boxW)/2, scrH - 25, boxW, 14, 4, GxEPD_BLACK); 
        u8g2Fonts.setForegroundColor(GxEPD_WHITE); 
        u8g2Fonts.setBackgroundColor(GxEPD_BLACK);
        u8g2Fonts.setCursor((contentW - u8g2Fonts.getUTF8Width("B: OK"))/2, scrH - 14); 
        u8g2Fonts.print("B: OK");
    } else {
        int cx = contentW + rightPanelW / 2;
        drawSidebarBtn(cx, 40, "A", "UP");
        drawSidebarBtn(cx, 75, "C", "DWN");
        drawSidebarBtn(cx, 110, "B", "SEL");
    }
}

// The main menu's icons, drawn on a 16 x 16 grid scaled to size px, so the
// same drawing serves the list (14 px) and the big one on the right (36 px).
static void drawMenuIcon(MainMenuId id, int x, int y, int size, uint16_t c) {
    auto X = [&](float g) { return x + (int)lroundf(g * size / 16.0f); };
    auto Y = [&](float g) { return y + (int)lroundf(g * size / 16.0f); };
    const bool big = size >= 24;
    auto line = [&](float x0, float y0, float x1, float y1) {
        display.drawLine(X(x0), Y(y0), X(x1), Y(y1), c);
        if (big) display.drawLine(X(x0) + 1, Y(y0), X(x1) + 1, Y(y1), c);
    };
    auto circle = [&](float cx, float cy, float r) {
        const int rr = (int)lroundf(r * size / 16.0f);
        display.drawCircle(X(cx), Y(cy), rr, c);
        if (big) display.drawCircle(X(cx), Y(cy), rr - 1, c);
    };
    auto rrect = [&](float x0, float y0, float w, float h, float r) {
        const int rw = X(x0 + w) - X(x0), rh = Y(y0 + h) - Y(y0);
        const int rad = max(1, (int)lroundf(r * size / 16.0f));
        display.drawRoundRect(X(x0), Y(y0), rw, rh, rad, c);
        if (big) display.drawRoundRect(X(x0) + 1, Y(y0) + 1, rw - 2, rh - 2, max(1, rad - 1), c);
    };
    switch (id) {
        case MI_COMPASS:
            circle(8,8,7);
            line(4,12,6,6); line(6,6,12,4); line(12,4,10,10); line(10,10,4,12);
            line(6,6,10,10);
            break;
        case MI_MAP:      // a folded map
            line(1, 3, 6, 1); line(6, 1, 10, 3); line(10, 3, 15, 1); line(15, 1, 15, 13);
            line(15, 13, 10, 15); line(10, 15, 6, 13); line(6, 13, 1, 15); line(1, 15, 1, 3);
            line(6, 1, 6, 13); line(10, 3, 10, 15);
            break;
        case MI_RADIO:    // a speech bubble
            rrect(1, 2, 14, 9.5f, 2.5f);
            line(4, 11.5f, 4, 15); line(4, 15, 8, 11.5f);
            line(4.5f, 5.5f, 11.5f, 5.5f); line(4.5f, 8, 9.5f, 8);
            break;
        case MI_BOOKS:    // an open book
            line(8, 4, 8, 14);
            line(8, 4, 1, 2.5f); line(1, 2.5f, 1, 12.5f); line(1, 12.5f, 8, 14);
            line(8, 4, 15, 2.5f); line(15, 2.5f, 15, 12.5f); line(15, 12.5f, 8, 14);
            break;
        case MI_CLOCK:    // a clock
            circle(8, 8, 7);
            line(8, 8, 8, 3.5f); line(8, 8, 11.5f, 10);
            break;
        case MI_TEAM: {   // two people side by side: a head, and shoulders as an arch
            for (int p = 0; p < 2; p++) {
                const float hx = p ? 11.5f : 4.5f;
                circle(hx, 5, 2.2f);
                const int r = max(2, (int)lroundf(3.4f * size / 16.0f));
                display.drawCircleHelper(X(hx), Y(14.5f), r, 0x1 | 0x2, c);
                if (big) display.drawCircleHelper(X(hx), Y(14.5f), r - 1, 0x1 | 0x2, c);
                display.drawLine(X(hx) - r, Y(14.5f), X(hx) + r, Y(14.5f), c);
            }
            break;
        }
        case MI_POWER:    // a battery with a bolt
            rrect(1, 4, 12.5f, 8, 1.5f); display.fillRect(X(13.5f), Y(6), max(2, X(15) - X(13.5f)), Y(10) - Y(6), c);
            line(8.5f, 5.5f, 6, 8.2f); line(6, 8.2f, 8.5f, 8.2f); line(8.5f, 8.2f, 6.5f, 10.8f);
            break;
        case MI_PHONE:    // a phone
            rrect(4, 1, 8, 14, 1.5f);
            line(7, 12.5f, 9, 12.5f);
            break;
        case MI_POLITICAL:
        case MI_LANG:     // a globe
            circle(8, 8, 7);
            line(1, 8, 15, 8);
            rrect(5, 1, 6, 14, 3);
            break;
        case MI_PEOPLE:   // one person between radio waves
            circle(8, 5.5f, 2.4f);
            display.drawCircleHelper(X(8), Y(14.5f), max(2, (int)lroundf(3.8f * size / 16.0f)), 0x1 | 0x2, c);
            line(4.2f, 14.5f, 11.8f, 14.5f);
            line(2.5f, 3, 1.2f, 5.5f); line(1.2f, 5.5f, 2.5f, 8);
            line(13.5f, 3, 14.8f, 5.5f); line(14.8f, 5.5f, 13.5f, 8);
            break;
        case MI_TRIP:
        case MI_SAFE:     // a shield with a tick
            line(8, 1, 14, 3.5f); line(14, 3.5f, 14, 8); line(14, 8, 8, 15);
            line(8, 15, 2, 8); line(2, 8, 2, 3.5f); line(2, 3.5f, 8, 1);
            line(5, 7.5f, 7.3f, 10); line(7.3f, 10, 11, 5);
            break;
        case MI_RESCUE:
        case MI_MED:      // a cross
            line(6, 1.5f, 10, 1.5f); line(10, 1.5f, 10, 6); line(10, 6, 14.5f, 6); line(14.5f, 6, 14.5f, 10);
            line(14.5f, 10, 10, 10); line(10, 10, 10, 14.5f); line(10, 14.5f, 6, 14.5f); line(6, 14.5f, 6, 10);
            line(6, 10, 1.5f, 10); line(1.5f, 10, 1.5f, 6); line(1.5f, 6, 6, 6); line(6, 6, 6, 1.5f);
            break;
        case MI_UTC:      // a clock going round the world
            circle(8, 8, 7);
            line(8, 8, 8, 4); line(8, 8, 11, 8);
            line(13, 1.5f, 15, 3.5f); line(15, 3.5f, 12.5f, 4);
            break;
    }
}

// What the selected item is at right now, in a few words: the route on the
// map, new messages, the team, the mode, the phone.
static String menuItemState(MainMenuId id) {
    switch (id) {
        case MI_MAP:
            if (currentKmlOverlay.length()) {
                String n = routeDisplayName(currentKmlOverlay);
                return n.length() > 13 ? n.substring(0, 12) + "." : n;
            }
            return (hasGpsFix || simActive) ? "GPS FIX" : "NO FIX";
        case MI_RADIO:
            if (unreadMsgs > 0) return String(unreadMsgs) + " NEW";
            return groupMode() ? mtScreenText(groupName()) : String(secureMode ? "TEAM" : "PUBLIC");
        case MI_CLOCK: return formatLocalTime();
        case MI_PEOPLE: return String(peopleCount()) + " HEARD";
        case MI_COMPASS: return gpsCourseValid() ? String((int)lroundf(currentHeading+360)%360)+" DEG" : mag_ok ? "GPS+MAG" : "GPS";
        case MI_TRIP:  return "CHECK";
        case MI_SAFE:  return safetyMenuState();
        case MI_RESCUE: return rescueBeacon?"BEACON":rescuePower?"ECO":"OFFLINE";
        case MI_MED:   return medicalFilled() ? (standbyMedical?"IDLE ON":"C: IDLE") : "EMPTY";
        case MI_TEAM:  return myTeam;
        case MI_POWER: {
            const char *m[] = { "NORMAL", "ECO", "STEALTH" };
            return (int)currentPowerMode < POWER_MODE_COUNT ? m[(int)currentPowerMode] : "";
        }
        case MI_PHONE: return deviceConnected ? "LINKED" : "NOT LINKED";
        case MI_POLITICAL: return "EUROPE";
        case MI_LANG:  return langNames[currentLang];
        case MI_UTC: {
            char b[12];
            const int mins = timeOffset * 60 + (timeOffset < 0 ? -timeOffsetMin : timeOffsetMin);
            snprintf(b, sizeof(b), "UTC%c%d", mins < 0 ? '-' : '+', abs(mins) / 60);
            String out = b;
            if (abs(mins) % 60) out += ":" + String(abs(mins) % 60);
            return out;
        }
        default: return "";
    }
}

// The main menu: a list with icons on the left, and on the right the chosen
// item big, with what it is at now and where it sits in the list.
void renderMenuMain() {
    const MainMenuId focus = MAIN_MENU[mainMenuItem];
    const bool ro = currentLang == 0;
    const char *section = (focus == MI_MAP || focus == MI_POLITICAL || focus == MI_COMPASS || focus == MI_TRIP)
        ? (ro ? "TEREN" : "FIELD") : (focus == MI_RADIO || focus == MI_PEOPLE || focus == MI_TEAM)
        ? "RADIO" : (focus == MI_RESCUE || focus == MI_SAFE || focus == MI_MED) ? (ro ? "AJUTOR" : "SAFETY")
        : (focus == MI_CLOCK || focus == MI_BOOKS) ? (ro ? "UNELTE" : "TOOLS") : (ro ? "SETARI" : "SETUP");
    drawHeader(section, false);
    const int scrW = display.width(), scrH = GLASS_H;
    const bool isPortrait = (scrW < 200);
    String teamLabel = String(tr_team[currentLang]) + ": " + myTeam;

    const char* titles[MAIN_MENU_COUNT];
    for (int i = 0; i < MAIN_MENU_COUNT; i++) {
        switch (MAIN_MENU[i]) {
            case MI_POLITICAL: titles[i] = currentLang==0 ? "Politica" : "Political"; break;
            case MI_MAP:   titles[i] = tr_map[currentLang]; break;
            case MI_RADIO: titles[i] = tr_radio[currentLang]; break;
            case MI_BOOKS: titles[i] = tr_books[currentLang]; break;
            case MI_CLOCK: titles[i] = tr_clock[currentLang]; break;
            case MI_TEAM:  titles[i] = isPortrait ? teamLabel.c_str() : tr_team[currentLang]; break;
            case MI_POWER: titles[i] = tr_power[currentLang]; break;
            case MI_PHONE: titles[i] = tr_phone[currentLang]; break;
            case MI_LANG:  titles[i] = tr_lang[currentLang]; break;
            case MI_PEOPLE: titles[i] = tr_people[currentLang]; break;
            case MI_COMPASS: titles[i] = tr_compass[currentLang]; break;
            case MI_TRIP:  titles[i] = currentLang==0 ? "Teren" : "Field"; break;
            case MI_SAFE:  titles[i] = tr_safe[currentLang]; break;
            case MI_RESCUE: titles[i] = ro ? "Salvare" : "Rescue"; break;
            case MI_MED:   titles[i] = tr_med[currentLang]; break;
            case MI_UTC:   titles[i] = tr_set_utc[currentLang]; break;
            default:       titles[i] = ""; break;
        }
    }
    const int totalItems = MAIN_MENU_COUNT;

    // Wide enough for the longest titles at full size; the panel on the
    // right keeps room for the big icon, its state and the dots.
    const int listW = isPortrait ? scrW - 8 : 170;
    const int rowH = 22, gap = 2, top = 25;
    const int maxVisible = isPortrait ? 7 : 4;
    int startIdx = mainMenuItem - 1;
    if (startIdx < 0) startIdx = 0;
    if (startIdx > totalItems - maxVisible) startIdx = totalItems - maxVisible;
    if (startIdx < 0) startIdx = 0;

    // Moving through the list is a fast partial update, scrolling too: a
    // full refresh flashes the whole screen at every step.
    for (int i = 0; i < maxVisible; i++) {
        const int itemIdx = startIdx + i;
        if (itemIdx >= totalItems) break;
        const int cy = top + i * (rowH + gap);
        const bool sel = (mainMenuItem == itemIdx);
        const uint16_t fg = sel ? GxEPD_WHITE : GxEPD_BLACK;
        if (sel) display.fillRoundRect(4, cy, listW, rowH, 5, GxEPD_BLACK);
        drawMenuIcon(MAIN_MENU[itemIdx], 10, cy + 4, 14, fg);
        u8g2Fonts.setForegroundColor(fg);
        u8g2Fonts.setBackgroundColor(sel ? GxEPD_BLACK : GxEPD_WHITE);
        // Every title at the same size; the rows are wide enough for
        // "CLOCK & SENSORS", and only a longer one (German UTC) is cut, so
        // nothing runs past its row or under the arrows.
        const bool dot = MAIN_MENU[itemIdx] == MI_RADIO && unreadMsgs > 0;
        const int room = listW - 29 - (dot ? 16 : 4);
        String title = titles[itemIdx];
        u8g2Fonts.setFont(u8g2_font_helvB10_tf);
        if (u8g2Fonts.getUTF8Width(title.c_str()) > room) {
            while (title.length() > 1 && u8g2Fonts.getUTF8Width((title + ".").c_str()) > room) title.remove(title.length() - 1);
            title += ".";
        }
        u8g2Fonts.setCursor(29, cy + 16);
        u8g2Fonts.print(title);
        // Unread messages: a dot after "Radio", in the list as well.
        if (dot) {
            const int tw = u8g2Fonts.getUTF8Width(title.c_str());
            display.fillCircle(29 + tw + 7, cy + 11, 3, fg);
        }
    }
    // More above or below: small arrows beside the list.
    if (startIdx > 0) display.fillTriangle(listW + 2, top + 7, listW + 5, top + 3, listW + 8, top + 7, GxEPD_BLACK);
    if (startIdx + maxVisible < totalItems) {
        const int by = top + maxVisible * (rowH + gap) - gap;
        display.fillTriangle(listW + 2, by - 7, listW + 5, by - 3, listW + 8, by - 7, GxEPD_BLACK);
    }
    if (isPortrait) return;

    // The chosen item, big.
    const int px = listW + 10, pw = scrW - px - 4, py = top, ph = scrH - top - 3;
    display.drawRoundRect(px, py, pw, ph, 8, GxEPD_BLACK);
    const MainMenuId sel = MAIN_MENU[mainMenuItem];
    drawMenuIcon(sel, px + (pw - 36) / 2, py + 9, 36, GxEPD_BLACK);

    u8g2Fonts.setForegroundColor(GxEPD_BLACK);
    u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
    String state = menuItemState(sel);
    u8g2Fonts.setFont(u8g2_font_helvB08_tf);
    while (state.length() > 1 && u8g2Fonts.getUTF8Width(state.c_str()) > pw - 8) state.remove(state.length() - 1);
    if (state.length()) {
        u8g2Fonts.setCursor(px + (pw - u8g2Fonts.getUTF8Width(state.c_str())) / 2, py + 62);
        u8g2Fonts.print(state);
    }
    // The selected item and position in the menu.
    String indexText = String(mainMenuItem+1)+" / "+MAIN_MENU_COUNT;
    u8g2Fonts.setFont(u8g2_font_5x7_tf);
    u8g2Fonts.setCursor(px+(pw-u8g2Fonts.getUTF8Width(indexText.c_str()))/2,py+76);
    u8g2Fonts.print(indexText);
    const int track = pw - 16;
    display.drawFastHLine(px + 8, py + ph - 10, track, GxEPD_BLACK);
    display.fillRoundRect(px + 8 + (track - 9)*mainMenuItem/(totalItems-1), py+ph-12, 9,5,2,GxEPD_BLACK);
}

void renderMenuPower() {
    drawHeader(tr_power[currentLang], false); 
    int scrW = display.width(), scrH = GLASS_H;
    int rightPanelW = 30, contentW = scrW - rightPanelW, cx = contentW + rightPanelW / 2;

    display.drawLine(contentW, 20, contentW, scrH, GxEPD_BLACK);
    const char* labels[] = {"NORMAL", "ECO", "STEALTH"};
    const char* desc[] = {"BLE+GPS", "GPS 10s", "NO RADIO"};
    int itemH = 24, startY = 27, spacing = 30;

    for (int i = 0; i < POWER_MODE_COUNT; i++) {
        int cy = startY + (i * spacing);
        if (menuSelection == i) { 
            display.fillRoundRect(4, cy, contentW - 8, itemH, 4, GxEPD_BLACK); 
            u8g2Fonts.setForegroundColor(GxEPD_WHITE); 
            u8g2Fonts.setBackgroundColor(GxEPD_BLACK); 
        } else { 
            display.drawRoundRect(4, cy, contentW - 8, itemH, 4, GxEPD_BLACK); 
            u8g2Fonts.setForegroundColor(GxEPD_BLACK); 
            u8g2Fonts.setBackgroundColor(GxEPD_WHITE); 
        }
        u8g2Fonts.setFont(u8g2_font_helvB10_tf);
        u8g2Fonts.setCursor(10, cy + 15);
        u8g2Fonts.print(labels[i]);
        u8g2Fonts.setFont(u8g2_font_5x7_tf);
        int dw = u8g2Fonts.getUTF8Width(desc[i]);
        u8g2Fonts.setCursor(contentW - 6 - dw, cy + 14);
        u8g2Fonts.print(desc[i]); 
    }
    drawSidebarBtn(cx, 40, "A", "UP");
    drawSidebarBtn(cx, 75, "C", "DWN");
    drawSidebarBtn(cx, 110, "B", "SEL");
}

// SOS, for as long as it is armed: black, so it reads as an alarm at a
// glance, with what it is doing (sending, or the wait until the next round),
// the position it sends, and how to stop it.
void renderSosScreen() {
    const int w = display.width(), h = GLASS_H;
    display.fillScreen(GxEPD_BLACK);
    u8g2Fonts.setForegroundColor(GxEPD_WHITE);
    u8g2Fonts.setBackgroundColor(GxEPD_BLACK);

    u8g2Fonts.setFont(u8g2_font_helvB24_tf);
    const char *sos = "SOS";
    u8g2Fonts.setCursor((w - u8g2Fonts.getUTF8Width(sos)) / 2, 29);
    u8g2Fonts.print(sos);

    char line[64];
    if (sosActive()) {
        snprintf(line, sizeof(line), "%s - %s %d", tr_sos_sending[currentLang],
                 tr_sos_round[currentLang], sosRounds());
    } else {
        long s = sosSecondsToNext();
        snprintf(line, sizeof(line), "%s %ld:%02ld", tr_sos_next[currentLang], s / 60, s % 60);
    }
    u8g2Fonts.setFont(u8g2_font_helvB10_tf);
    u8g2Fonts.setCursor((w - u8g2Fonts.getUTF8Width(line)) / 2, 46);
    u8g2Fonts.print(line);

    if (liveGnssFix() && !simActive) {
        double lat, lon;
        getGpsPosition(lat, lon);
        snprintf(line, sizeof(line), "%.5f, %.5f", lat, lon);
    } else {
        snprintf(line, sizeof(line), "%s", tr_no_fix[currentLang]);
    }
    u8g2Fonts.setFont(u8g2_font_helvB12_tf);
    u8g2Fonts.setCursor((w - u8g2Fonts.getUTF8Width(line)) / 2, 66);
    u8g2Fonts.print(line);

    rescueStats(line,sizeof(line));
    u8g2Fonts.setFont(u8g2_font_5x7_tf);
    u8g2Fonts.setCursor((w-u8g2Fonts.getUTF8Width(line))/2,82);
    u8g2Fonts.print(line);

    // How to stop it: a white pill at the bottom.
    const char *stop = tr_sos_stop[currentLang];
    u8g2Fonts.setFont(u8g2_font_helvB08_tf);
    int sw = u8g2Fonts.getUTF8Width(stop) + 20;
    display.fillRoundRect((w - sw) / 2, h - 30, sw, 20, 10, GxEPD_WHITE);
    u8g2Fonts.setForegroundColor(GxEPD_BLACK);
    u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
    u8g2Fonts.setCursor((w - sw) / 2 + 10, h - 16);
    u8g2Fonts.print(stop);
}

// PHONE: the pairing code on/off, Forget phone, and who is paired.
int phoneMenuRow = 0;
bool phoneForgetArmed = false;

void renderMenuPhone() {
    drawHeader(tr_phone[currentLang], false);
    int scrW = display.width(), scrH = GLASS_H;
    int rightPanelW = 30, contentW = scrW - rightPanelW, cx = contentW + rightPanelW / 2;
    display.drawLine(contentW, 20, contentW, scrH, GxEPD_BLACK);

    const int itemH = 26, startY = 28, spacing = 30;
    for (int i = 0; i < 2; i++) {
        int cy = startY + i * spacing;
        bool sel = (phoneMenuRow == i);
        if (sel) {
            display.fillRoundRect(4, cy, contentW - 8, itemH, 4, GxEPD_BLACK);
            u8g2Fonts.setForegroundColor(GxEPD_WHITE);
            u8g2Fonts.setBackgroundColor(GxEPD_BLACK);
        } else {
            display.drawRoundRect(4, cy, contentW - 8, itemH, 4, GxEPD_BLACK);
            u8g2Fonts.setForegroundColor(GxEPD_BLACK);
            u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
        }
        u8g2Fonts.setFont(u8g2_font_helvB10_tf);
        u8g2Fonts.setCursor(10, cy + 18);
        u8g2Fonts.print(i == 0 ? tr_pair_code[currentLang] : tr_forget_phone[currentLang]);
        const char *val = (i == 0) ? (blePairRequired ? "ON" : "OFF")
                        : (phoneForgetArmed ? tr_confirm_b[currentLang] : "");
        u8g2Fonts.setFont(i == 0 ? u8g2_font_helvB10_tf : u8g2_font_5x7_tf);
        int vw = u8g2Fonts.getUTF8Width(val);
        u8g2Fonts.setCursor(contentW - 10 - vw, cy + (i == 0 ? 18 : 17));
        u8g2Fonts.print(val);
    }

    // Who is paired, and whether this link is encrypted.
    u8g2Fonts.setForegroundColor(GxEPD_BLACK);
    u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
    u8g2Fonts.setFont(u8g2_font_6x12_tf);
    String status;
    if (!blePairRequired) status = tr_open_link[currentLang];
    else if (bleBondCount() == 0) status = tr_no_phone[currentLang];
    else status = String(tr_paired[currentLang]) + (deviceConnected && bleLinkTrusted ? " - BLE OK" : "");
    if (watchLinkReady()) status += " + WATCH";
    u8g2Fonts.setCursor(8, startY + 2 * spacing + 14);
    u8g2Fonts.print(status);

    drawSidebarBtn(cx, 40, "A", phoneMenuRow == 0 ? "BACK" : "UP");
    drawSidebarBtn(cx, 75, "C", "DWN");
    drawSidebarBtn(cx, 110, "B", "SEL");
}

// The code to type on the phone, over whatever page is showing. Drawn last
// in updateUI(), so a redraw of the page below does not wipe it.
void drawPairingOverlay() {
    int w = display.width(), h = GLASS_H;
    if (blePasskeyShown) {
        int bw = w - 24, bh = 86, bx = 12, by = (h - bh) / 2;
        display.fillRoundRect(bx, by, bw, bh, 8, GxEPD_WHITE);
        display.drawRoundRect(bx, by, bw, bh, 8, GxEPD_BLACK);
        display.drawRoundRect(bx + 1, by + 1, bw - 2, bh - 2, 7, GxEPD_BLACK);
        u8g2Fonts.setForegroundColor(GxEPD_BLACK);
        u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
        u8g2Fonts.setFont(u8g2_font_helvB08_tf);
        const char *t = tr_pair_code[currentLang];
        u8g2Fonts.setCursor((w - u8g2Fonts.getUTF8Width(t)) / 2, by + 16);
        u8g2Fonts.print(t);
        char code[8];
        unsigned long k = blePasskey % 1000000UL;
        snprintf(code, sizeof(code), "%03lu %03lu", k / 1000UL, k % 1000UL);
        u8g2Fonts.setFont(u8g2_font_logisoso32_tn);
        u8g2Fonts.setCursor((w - u8g2Fonts.getUTF8Width(code)) / 2, by + 58);
        u8g2Fonts.print(code);
        u8g2Fonts.setFont(u8g2_font_5x7_tf);
        t = tr_enter_code[currentLang];
        u8g2Fonts.setCursor((w - u8g2Fonts.getUTF8Width(t)) / 2, by + 76);
        u8g2Fonts.print(t);
    } else if (blePairNotice != 0 || uiNoticeUntil != 0) {
        String note = blePairNotice > 0 ? String(tr_paired[currentLang])
                    : blePairNotice < 0 ? String(tr_pair_failed[currentLang]) : uiNoticeText;
        const char *t = note.c_str();
        u8g2Fonts.setFont(u8g2_font_helvB12_tf);
        int bw = u8g2Fonts.getUTF8Width(t) + 32, bh = 34, bx = (w - bw) / 2, by = (h - bh) / 2;
        display.fillRoundRect(bx, by, bw, bh, 8, GxEPD_BLACK);
        u8g2Fonts.setForegroundColor(GxEPD_WHITE);
        u8g2Fonts.setBackgroundColor(GxEPD_BLACK);
        u8g2Fonts.setCursor(bx + 16, by + 23);
        u8g2Fonts.print(t);
    }
}

void renderInitFreq() {
    display.fillScreen(GxEPD_WHITE); 
    int scrW = display.width(), scrH = GLASS_H;
    u8g2Fonts.setForegroundColor(GxEPD_BLACK); 
    u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
    
    u8g2Fonts.setFont(u8g2_font_helvB12_tf);
    int tw = u8g2Fonts.getUTF8Width(tr_sel_region[currentLang]); 
    u8g2Fonts.setCursor((scrW - tw)/2, 30); u8g2Fonts.print(tr_sel_region[currentLang]);
    
    int boxW = 100, boxH = 50;
    if(currentFreq < 900) display.fillRoundRect(20, 45, boxW, boxH, 8, GxEPD_BLACK);
    else display.drawRoundRect(20, 45, boxW, boxH, 8, GxEPD_BLACK);
    if(currentFreq > 900) display.fillRoundRect(130, 45, boxW, boxH, 8, GxEPD_BLACK); 
    else display.drawRoundRect(130, 45, boxW, boxH, 8, GxEPD_BLACK);
    
    u8g2Fonts.setForegroundColor(currentFreq < 900 ? GxEPD_WHITE : GxEPD_BLACK); 
    u8g2Fonts.setBackgroundColor(currentFreq < 900 ? GxEPD_BLACK : GxEPD_WHITE);
    u8g2Fonts.setCursor(20 + (boxW - u8g2Fonts.getUTF8Width("868MHz"))/2, 77); u8g2Fonts.print("868MHz");
    
    u8g2Fonts.setForegroundColor(currentFreq > 900 ? GxEPD_WHITE : GxEPD_BLACK); 
    u8g2Fonts.setBackgroundColor(currentFreq > 900 ? GxEPD_BLACK : GxEPD_WHITE);
    u8g2Fonts.setCursor(130 + (boxW - u8g2Fonts.getUTF8Width("915MHz"))/2, 77); u8g2Fonts.print("915MHz");
    
    u8g2Fonts.setForegroundColor(GxEPD_BLACK); u8g2Fonts.setBackgroundColor(GxEPD_WHITE); 
    u8g2Fonts.setFont(u8g2_font_helvB08_tf); 
    String hint = "A: <-  |  C: ->  |  B: OK";
    u8g2Fonts.setCursor((scrW - u8g2Fonts.getUTF8Width(hint.c_str()))/2, scrH - 18); 
    u8g2Fonts.print(hint.c_str());
}

void renderInitName() {
    display.fillScreen(GxEPD_WHITE); 
    u8g2Fonts.setForegroundColor(GxEPD_BLACK); 
    u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
    u8g2Fonts.setFont(u8g2_font_helvB12_tf);
    int tw = u8g2Fonts.getUTF8Width(tr_set_username[currentLang]); 
    u8g2Fonts.setCursor((display.width() - tw)/2, 30); u8g2Fonts.print(tr_set_username[currentLang]);
    display.fillRoundRect(20, 45, display.width() - 40, 55, 6, GxEPD_BLACK); 
    u8g2Fonts.setForegroundColor(GxEPD_WHITE); u8g2Fonts.setBackgroundColor(GxEPD_BLACK);
    u8g2Fonts.setFont(u8g2_font_helvB10_tf); 
    u8g2Fonts.setCursor((display.width() - u8g2Fonts.getUTF8Width(tr_use_phone_only[currentLang]))/2, 68); u8g2Fonts.print(tr_use_phone_only[currentLang]);
    u8g2Fonts.setCursor((display.width() - u8g2Fonts.getUTF8Width(tr_or_serial[currentLang]))/2, 88); u8g2Fonts.print(tr_or_serial[currentLang]);
}

void renderMenuTime(bool initMode = false) {
    if (!initMode) drawHeader(tr_set_utc[currentLang], false);
    else display.fillScreen(GxEPD_WHITE); 

    int scrW = display.width(), scrH = GLASS_H;
    int rightPanelW = initMode ? 0 : 30;
    int contentW = scrW - rightPanelW;
    int cx = contentW + rightPanelW / 2;

    if (!initMode) display.drawLine(contentW, 20, contentW, scrH, GxEPD_BLACK);

    u8g2Fonts.setForegroundColor(GxEPD_BLACK); 
    u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
    u8g2Fonts.setFont(u8g2_font_helvB12_tf);
    
    if (initMode) {
        int tw = u8g2Fonts.getUTF8Width(tr_set_utc[currentLang]); 
        u8g2Fonts.setCursor((scrW - tw)/2, 35); u8g2Fonts.print(tr_set_utc[currentLang]);
    }

    int boxY = initMode ? 50 : 45;
    display.fillRoundRect((contentW - 80)/2, boxY, 80, 40, 8, GxEPD_BLACK); 
    
    u8g2Fonts.setForegroundColor(GxEPD_WHITE); u8g2Fonts.setBackgroundColor(GxEPD_BLACK);
    String offsetStr = "UTC " + String(tempTimeSelection > 0 ? "+" : "") + String(tempTimeSelection);
    u8g2Fonts.setCursor((contentW - u8g2Fonts.getUTF8Width(offsetStr.c_str()))/2, boxY + 26); 
    u8g2Fonts.print(offsetStr.c_str());
    
    if (initMode) {
        u8g2Fonts.setForegroundColor(GxEPD_BLACK); u8g2Fonts.setBackgroundColor(GxEPD_WHITE); 
        u8g2Fonts.setFont(u8g2_font_helvB08_tf);
        String hint = "A: <-  |  C: ->  |  B: OK";
        u8g2Fonts.setCursor((scrW - u8g2Fonts.getUTF8Width(hint.c_str()))/2, scrH - 18); 
        u8g2Fonts.print(hint.c_str());
    } else {
        drawSidebarBtn(cx, 40, "A", "-1h");
        drawSidebarBtn(cx, 75, "C", "+1h");
        drawSidebarBtn(cx, 110, "B", "OK");
    }
}

void updateUI() {
    if (currentState == STANDBY_MODE) return; 

    unsigned long currentMillis = millis();
    bool periodicRefresh = (currentMillis - lastFullRefreshTime > FULL_REFRESH_INTERVAL_MS);

    if (sosArmed()) { renderSosScreen(); drawPairingOverlay(); goto pushToGlass; }
    if (showWifiOtaScreen()) { drawPairingOverlay(); goto pushToGlass; }

    switch (currentState) {
        case PAGE_MAP: renderMap(); break;
        case PAGE_LORA: renderLoRa(); break;
        case PAGE_COMPASS: renderCompass(); break;
        case PAGE_CLOCK: renderClock(); break;
        case PAGE_MENU_MAIN: renderMenuMain(); break;
        case PAGE_INIT_LANG: renderMenuLang(true); break;
        case PAGE_INIT_FREQ: renderInitFreq(); break;
        case PAGE_INIT_NAME: renderInitName(); break;
        case PAGE_INIT_TIME: renderMenuTime(true); break; 
        case PAGE_KML_LIST: renderKmlList(); break;
        case PAGE_KEYBOARD: renderKeyboard(); break;
        case PAGE_MENU_TEAM: renderMenuTeam(); break;
        case PAGE_TEAM_NAME_EDIT: renderTeamNameEdit(); break;
        case PAGE_MENU_POWER: renderMenuPower(); break;
        case PAGE_MENU_LANG: renderMenuLang(false); break;
        case PAGE_MENU_TIME: renderMenuTime(false); break;
        case PAGE_BOOK_LIST: renderBookList(); break;
        case PAGE_READER: renderReader(); break;
        case PAGE_MENU_PHONE: renderMenuPhone(); break;
        case PAGE_RESCUE: rescueRender(); break;
        case PAGE_MEDICAL: renderMedical(); break;
        case PAGE_TRIP: tripRender(); break;
        case PAGE_SAFETY: renderSafety(); break;
        case PAGE_PEOPLE: renderPeople(); break;
        default: break;
    }
    drawPairingOverlay();
pushToGlass:
    
     if (fullRefreshNeeded || periodicRefresh) { 
        display.update(); 
        fullRefreshNeeded = false; 
        lastFullRefreshTime = currentMillis;
    } else { 
        display.updateWindow(0, 0, display.width(), display.height(), true); 
    }
}