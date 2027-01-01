//file name:glyph_editor.ino
//
// Typing with three buttons. Two short steps instead of walking the whole
// alphabet: A and C move over nine keys, B opens one, A and C move over its
// letters, B types it and the nine keys are back. "space" types at once, and
// QUICK holds whole phrases. Hold B deletes, hold C sends or saves, hold A
// leaves.

static const char *const EDITOR_KEYS[] = { "", "ABCDEF", "GHIJKL", "MNOPQR", "STUVWX", "YZ.,?!", "012345", "6789-:", "" };
static const int EDITOR_KEY_COUNT = 9, EDITOR_SPACE = 0, EDITOR_QUICK = 8;
static const char *const EDITOR_PHRASES_RO[6] = { "DA", "NU", "VIN ACUM", "UNDE ESTI?", "SUNT BINE", "AM NEVOIE DE AJUTOR" };
static const char *const EDITOR_PHRASES_EN[6] = { "YES", "NO", "ON MY WAY", "WHERE ARE YOU?", "I AM OK", "I NEED HELP" };

static int  edKey = 0, edLetter = 0;
static bool edOpen = false;             // inside a key

static bool edWasOpen = false;          // before the last press of B
static unsigned edWasLength = 0;

void editorReset() { edKey = 1; edLetter = 0; edOpen = false; }

void editorUndoPress(String &draft) {
    if (draft.length() > edWasLength) draft.remove(edWasLength);
    edOpen = edWasOpen;
}

static const char *editorPhrase(int i) { return currentLang == 0 ? EDITOR_PHRASES_RO[i] : EDITOR_PHRASES_EN[i]; }

void handleTextEditorButtons(bool pA, bool pB, bool pC, bool bLongPressed,
                             String &draft, unsigned int maxLen) {
    if (pB && bLongPressed) return;
    int &cur = edOpen ? edLetter : edKey;
    const int count = edOpen ? 6 : EDITOR_KEY_COUNT;
    if (pA) cur = (cur + count - 1) % count;
    if (pC) cur = (cur + 1) % count;
    if (pB) {
        edWasOpen = edOpen;
        edWasLength = draft.length();
        if (edOpen) {
            if (edKey == EDITOR_QUICK) {
                String add = editorPhrase(edLetter);
                if (draft.length() && draft[draft.length() - 1] != ' ') add = " " + add;
                if (draft.length() + add.length() <= maxLen) draft += add;
            } else if (draft.length() < maxLen) {
                draft += EDITOR_KEYS[edKey][edLetter];
            }
            edOpen = false;
        } else if (edKey == EDITOR_SPACE) {
            if (draft.length() < maxLen) draft += ' ';
        } else {
            edOpen = true;
            edLetter = 0;
        }
    }
    requestUIUpdate = true;
    fullRefreshNeeded = false;
}

static void editorCell(int x, int y, int w, int h, const char *text, bool sel) {
    if (sel) display.fillRoundRect(x, y, w, h, 4, GxEPD_BLACK);
    else display.drawRoundRect(x, y, w, h, 4, GxEPD_BLACK);
    u8g2Fonts.setForegroundColor(sel ? GxEPD_WHITE : GxEPD_BLACK);
    u8g2Fonts.setBackgroundColor(sel ? GxEPD_BLACK : GxEPD_WHITE);
    u8g2Fonts.setCursor(x + (w - u8g2Fonts.getUTF8Width(text)) / 2, y + h / 2 + (h > 24 ? 6 : 4));
    u8g2Fonts.print(text);
}

void renderTextEditor(const char *title, const String &draft, const char *saveLabel) {
    drawHeader(title, false);
    const int contentW = display.width() - 30, cx = contentW + 15;
    display.drawLine(contentW, 20, contentW, GLASS_H, GxEPD_BLACK);

    // The end of the text, on two lines: what was just typed is always there.
    const String shown = draft + "_";
    const unsigned perLine = (contentW - 12) / 6;
    u8g2Fonts.setForegroundColor(GxEPD_BLACK);
    u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
    u8g2Fonts.setFont(u8g2_font_6x12_tf);
    const unsigned lastLine = (shown.length() - 1) / perLine, top = lastLine > 0 ? lastLine - 1 : 0;
    for (unsigned l = 0; l < 2; l++) {
        const unsigned from = (top + l) * perLine;
        if (from >= shown.length()) break;
        const unsigned to = from + perLine < shown.length() ? from + perLine : shown.length();
        u8g2Fonts.setCursor(6, 34 + l * 13);
        u8g2Fonts.print(shown.substring(from, to));
    }
    display.drawLine(4, 51, contentW - 4, 51, GxEPD_BLACK);

    if (!edOpen) {
        u8g2Fonts.setFont(u8g2_font_6x12_tf);
        const int w = (contentW - 12) / 3;
        for (int i = 0; i < EDITOR_KEY_COUNT; i++) {
            const char *t = i == EDITOR_SPACE ? "space" : i == EDITOR_QUICK ? "QUICK" : EDITOR_KEYS[i];
            editorCell(4 + (i % 3) * (w + 2), 55 + (i / 3) * 22, w, 20, t, i == edKey);
        }
    } else if (edKey == EDITOR_QUICK) {
        u8g2Fonts.setFont(u8g2_font_5x7_tf);
        const int w = (contentW - 10) / 2;
        for (int i = 0; i < 6; i++)
            editorCell(4 + (i % 2) * (w + 2), 55 + (i / 2) * 22, w, 20, editorPhrase(i), i == edLetter);
    } else {
        u8g2Fonts.setFont(u8g2_font_helvB18_tf);
        const int w = (contentW - 18) / 6;
        for (int i = 0; i < 6; i++) {
            const char t[2] = { EDITOR_KEYS[edKey][i], 0 };
            editorCell(4 + i * (w + 2), 66, w, 40, t, i == edLetter);
        }
    }
    drawSidebarBtn(cx, 30, "A/C", "MOV");
    drawSidebarBtn(cx, 50, "B", edOpen ? "ADD" : "OPEN");
    drawSidebarBtn(cx, 70, "hB", "DEL");
    drawSidebarBtn(cx, 90, "hC", saveLabel);
    drawSidebarBtn(cx, 110, "hA", "EXT");
}
