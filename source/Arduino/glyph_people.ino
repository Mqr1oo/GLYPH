//file name:glyph_people.ino
//
// PEOPLE: everyone GLYPH hears on Meshtastic, newest first, with how far and
// which way they are. B writes to the chosen one in private. The first row is
// whether the public channel is told where we are.

static int peopleRow = 0;
String     draftTo = "";            // who the keyboard writes to; empty: the channel

static int peopleOrder(int *out) {
    int n = 0;
    for (int i = 0; i < MT_NODES; i++) {
        if (!mtNodes[i].num) continue;
        int k = n++;
        while (k > 0 && (int32_t)(mtNodes[i].heardAt - mtNodes[out[k - 1]].heardAt) > 0) { out[k] = out[k - 1]; k--; }
        out[k] = i;
    }
    return n;
}

int peopleCount() { int n = 0; for (const auto &m : mtNodes) if (m.num) n++; return n; }

static String peopleWhere(const MtNode &n) {
    String s;
    double la, lo;
    getGpsPosition(la, lo);
    if (n.hasPos && (la != 0 || lo != 0)) {
        const double tla = n.lat / 1e7, tlo = n.lon / 1e7;
        const float km = calculateDistance(la, lo, tla, tlo);
        const double y = sin((tlo - lo) * DEG_TO_RAD) * cos(tla * DEG_TO_RAD);
        const double x = cos(la * DEG_TO_RAD) * sin(tla * DEG_TO_RAD) - sin(la * DEG_TO_RAD) * cos(tla * DEG_TO_RAD) * cos((tlo - lo) * DEG_TO_RAD);
        static const char *const D[] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
        const int d = ((int)lround(atan2(y, x) * RAD_TO_DEG / 45.0)) & 7;
        s = (km < 10 ? String(km, 1) : String((int)lroundf(km))) + "km " + D[d] + " ";
    }
    const unsigned long min = (millis() - n.heardAt) / 60000UL;
    return s + (min < 1 ? String("now") : min < 60 ? String(min) + "m" : String(min / 60) + "h");
}

void renderPeople() {
    drawHeader(tr_people[currentLang], false);
    const int contentW = display.width() - 30, cx = contentW + 15;
    display.drawLine(contentW, 20, contentW, GLASS_H, GxEPD_BLACK);
    drawSidebarBtn(cx, 40, "A", "EXT");
    drawSidebarBtn(cx, 75, "C", "DWN");
    drawSidebarBtn(cx, 110, "B", peopleRow ? "WRT" : "SET");
    int order[MT_NODES];
    const int n = peopleOrder(order);
    if (peopleRow > n) peopleRow = n;
    const int rows = 5, first = peopleRow < rows ? 0 : peopleRow - rows + 1;
    for (int k = 0; k < rows && first + k <= n; k++) {
        const int i = first + k, y = 23 + k * 20;
        const bool sel = i == peopleRow;
        if (sel) display.fillRoundRect(3, y, contentW - 6, 18, 4, GxEPD_BLACK);
        u8g2Fonts.setForegroundColor(sel ? GxEPD_WHITE : GxEPD_BLACK);
        u8g2Fonts.setBackgroundColor(sel ? GxEPD_BLACK : GxEPD_WHITE);
        u8g2Fonts.setFont(u8g2_font_6x10_tf);
        const String right = i == 0 ? String(mtSharePos ? "ON" : "OFF") : peopleWhere(mtNodes[order[i - 1]]);
        const int rw = u8g2Fonts.getUTF8Width(right.c_str());
        u8g2Fonts.setCursor(contentW - rw - 8, y + 12);
        u8g2Fonts.print(right);
        String name = i == 0 ? String("Show me on their map") : mtScreenText(mtName(mtNodes[order[i - 1]].num));
        u8g2Fonts.setFont(u8g2_font_helvB08_tf);
        while (name.length() > 1 && u8g2Fonts.getUTF8Width(name.c_str()) > contentW - rw - 24) name.remove(name.length() - 1);
        u8g2Fonts.setCursor(8, y + 13);
        u8g2Fonts.print(name);
    }
    if (n == 0) {
        u8g2Fonts.setForegroundColor(GxEPD_BLACK);
        u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
        u8g2Fonts.setFont(u8g2_font_6x10_tf);
        u8g2Fonts.setCursor(8, 66);
        u8g2Fonts.print("Nobody heard yet. Meshtastic");
        u8g2Fonts.setCursor(8, 79);
        u8g2Fonts.print("people show up by themselves.");
    }
}

void handlePeopleButtons(bool pA, bool pB, bool pC) {
    int order[MT_NODES];
    const int n = peopleOrder(order);
    if (pA) currentState = PAGE_MENU_MAIN;
    else if (pC) peopleRow = peopleRow < n ? peopleRow + 1 : 0;
    else if (pB && peopleRow == 0) mtSetShare(!mtSharePos);
    else if (pB && peopleRow <= n) {
        char id[12];
        snprintf(id, sizeof(id), "!%08lx", (unsigned long)mtNodes[order[peopleRow - 1]].num);
        draftTo = id;
        msgDraft = "";
        editorReset();
        currentState = PAGE_KEYBOARD;
    }
    fullRefreshNeeded = false;
    requestUIUpdate = true;
}

// "Ana" for the keyboard's title.
String draftToName() { return draftTo.length() ? mtScreenText(mtName(strtoul(draftTo.c_str() + 1, nullptr, 16))) : String(); }
