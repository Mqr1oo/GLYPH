//file name:glyph_books.ino
//
// Books on the e-paper.
//
// A book is a plain UTF-8 text file in /books on the card. The phone app sends
// it there (it turns EPUB and TXT into clean text, one paragraph per line,
// using only characters the fonts can draw). Nothing is converted here.
//
// A page is laid out from a byte offset and the offset of the page on screen
// is the bookmark. It is kept in flash per book, so a book reopens on the same
// page after sleep, a firmware update or a flat battery. Going forward is
// exact; going back uses the page starts seen on the way, and when those run
// out (a book reopened mid-way) it lays out a stretch before the page again
// to find where the previous page began.

String bookFiles[MAX_BOOK_FILES];
int    bookFileCount = 0;
int    bookSelectionIndex = 0;      // 0 is "back to the menu"

static String   bookName = "";      // file name inside /books
static String   bookPath = "";
static uint32_t bookSize = 0;
static uint32_t bookOffset = 0;     // first byte of the page on screen
static uint32_t bookNextOffset = 0; // first byte of the next page, set by render
static uint32_t bookHist[BOOK_HISTORY];
static int      bookHistCount = 0;
static int      bookTurnsSinceFull = 0;

// Flash keys are limited to 15 characters, file names are not: the key is a
// hash of the name.
static String bookKey(const String &name) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < name.length(); i++) {
        h ^= (uint8_t)name[i];
        h *= 16777619u;
    }
    char k[12];
    snprintf(k, sizeof(k), "b%08lx", (unsigned long)h);
    return String(k);
}

static void saveBookmark() {
    if (bookName.length() == 0) return;
    prefs.putUInt(bookKey(bookName).c_str(), bookOffset);
}

void forgetBookmark(const String &name) {
    prefs.remove(bookKey(name).c_str());
    if (prefs.getString("lastbook", "") == name) prefs.remove("lastbook");
}

// "Treasure_Island.txt" -> "Treasure Island"
String bookDisplayName(const String &file) {
    String s = file;
    String lower = s; lower.toLowerCase();
    if (lower.endsWith(".txt")) s = s.substring(0, s.length() - 4);
    s.replace('_', ' ');
    return s;
}

void scanBooks() {
    bookFileCount = 0;
    bookFiles[bookFileCount++] = "";          // slot 0: back to the menu
    if (!sdDetected) return;

    acquireSD();
    File dir = SD.open(BOOKS_DIR);
    if (!dir) return;
    if (!dir.isDirectory()) { dir.close(); return; }

    String found[MAX_BOOK_FILES];
    int n = 0;
    while (n < MAX_BOOK_FILES - 1) {
        File f = dir.openNextFile();
        if (!f) break;
        String name = String(f.name());
        int slash = name.lastIndexOf('/');     // older cores give the full path
        if (slash >= 0) name = name.substring(slash + 1);
        String lower = name; lower.toLowerCase();
        if (!f.isDirectory() && !name.startsWith(".") && lower.endsWith(".txt")) {
            found[n++] = name;
        }
        f.close();
    }
    dir.close();

    // Alphabetical, ignoring case. A few dozen names at most.
    for (int i = 1; i < n; i++) {
        String t = found[i];
        String tl = t; tl.toLowerCase();
        int j = i - 1;
        while (j >= 0) {
            String jl = found[j]; jl.toLowerCase();
            if (jl <= tl) break;
            found[j + 1] = found[j];
            j--;
        }
        found[j + 1] = t;
    }
    for (int i = 0; i < n; i++) bookFiles[bookFileCount++] = found[i];
}

// Opens the list with the book read last already selected.
void openBookList() {
    scanBooks();
    bookSelectionIndex = 0;
    String last = prefs.getString("lastbook", "");
    for (int i = 1; i < bookFileCount; i++) {
        if (bookFiles[i] == last) { bookSelectionIndex = i; break; }
    }
    currentState = PAGE_BOOK_LIST;
    fullRefreshNeeded = false;
    requestUIUpdate = true;
}

static void openBook(int idx) {
    if (idx <= 0 || idx >= bookFileCount) return;
    bookName = bookFiles[idx];
    bookPath = String(BOOKS_DIR) + "/" + bookName;

    acquireSD();
    File f = SD.open(bookPath, FILE_READ);
    if (!f) { bookName = ""; bookPath = ""; return; }
    bookSize = (uint32_t)f.size();
    f.close();

    bookOffset = prefs.getUInt(bookKey(bookName).c_str(), 0);
    if (bookOffset >= bookSize) bookOffset = 0;
    bookNextOffset = bookOffset;
    bookHistCount = 0;
    bookTurnsSinceFull = 0;
    prefs.putString("lastbook", bookName);

    currentState = PAGE_READER;
    fullRefreshNeeded = true;          // a clean page to start on
    requestUIUpdate = true;
}

// Lays out one page that starts at `from` and returns where the next page
// starts (bookSize at the end of the book). Draws it only when draw is true;
// going back uses the same routine without drawing, so both agree on where
// the lines break.
static uint32_t layoutBookPage(uint32_t from, bool draw) {
    static char buf[BOOK_READ_BYTES + 1];
    if (from >= bookSize) return bookSize;

    acquireSD();
    File f = SD.open(bookPath, FILE_READ);
    if (!f) return bookSize;
    f.seek(from);
    int n = f.read((uint8_t*)buf, BOOK_READ_BYTES);
    f.close();
    if (n <= 0) return bookSize;
    buf[n] = '\0';
    const bool atEof = (from + (uint32_t)n >= bookSize);

    u8g2Fonts.setFont(u8g2_font_ncenR10_tf);
    u8g2Fonts.setForegroundColor(GxEPD_BLACK);
    u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
    const int ascent  = u8g2Fonts.getFontAscent();
    const int descent = u8g2Fonts.getFontDescent();      // negative
    const int lineH   = ascent - descent + 2;
    const int paraGap = lineH / 3;
    const int left    = 4;
    const int maxW    = display.width() - 2 * left;
    const int bottom  = GLASS_H - 1;
    const int spaceW  = u8g2Fonts.getUTF8Width("a a") - u8g2Fonts.getUTF8Width("aa");

    int y = BOOK_TEXT_TOP + ascent;
    int pos = 0;

    // A page never starts with blank space.
    while (pos < n && (buf[pos] == ' ' || buf[pos] == '\n' || buf[pos] == '\r')) pos++;

    char line[200];
    char word[72];

    while (true) {
        if (pos >= n) return atEof ? bookSize : from + (uint32_t)pos;
        if (y - descent > bottom) return from + (uint32_t)pos;   // page full

        int lineLen = 0, lineW = 0;
        bool paraEnd = false;

        while (true) {
            while (pos < n && (buf[pos] == ' ' || buf[pos] == '\r' || buf[pos] == '\t')) pos++;
            if (pos >= n) break;
            if (buf[pos] == '\n') { pos++; paraEnd = true; break; }

            const int ws = pos;
            while (pos < n && buf[pos] != ' ' && buf[pos] != '\n'
                   && buf[pos] != '\r' && buf[pos] != '\t') pos++;
            int wl = pos - ws;
            if (wl > (int)sizeof(word) - 1) {
                // A "word" longer than the buffer: take a piece now, the rest
                // is read as the next word. Never cut inside a UTF-8 character.
                wl = sizeof(word) - 1;
                while (wl > 1 && ((uint8_t)buf[ws + wl] & 0xC0) == 0x80) wl--;
                pos = ws + wl;
            }
            memcpy(word, buf + ws, wl);
            word[wl] = '\0';

            int ww = u8g2Fonts.getUTF8Width(word);
            int need = (lineLen ? spaceW : 0) + ww;

            if (lineW + need > maxW) {
                if (lineLen == 0) {
                    // One word wider than the page (a long link): cut it.
                    while (wl > 1 && u8g2Fonts.getUTF8Width(word) > maxW) {
                        wl--;
                        while (wl > 1 && ((uint8_t)word[wl] & 0xC0) == 0x80) wl--;
                        word[wl] = '\0';
                    }
                    memcpy(line, word, wl);
                    lineLen = wl;
                    pos = ws + wl;
                } else {
                    pos = ws;        // starts the next line
                }
                break;
            }

            if (lineLen + 1 + wl >= (int)sizeof(line)) { pos = ws; break; }
            if (lineLen) line[lineLen++] = ' ';
            memcpy(line + lineLen, word, wl);
            lineLen += wl;
            lineW += need;
        }

        if (lineLen > 0) {
            line[lineLen] = '\0';
            if (draw) {
                u8g2Fonts.setCursor(left, y);
                u8g2Fonts.print(line);
            }
            y += lineH;
        }
        if (paraEnd) y += paraGap;
    }
}

// Where the page before `cur` started, when it is not in the history.
static uint32_t previousPageStart(uint32_t cur) {
    if (cur == 0) return 0;
    uint32_t start = (cur > BOOK_BACK_SCAN) ? cur - BOOK_BACK_SCAN : 0;

    // Begin at a paragraph start, where line breaks fall the same way they
    // did when the book was read forward.
    if (start > 0) {
        acquireSD();
        File f = SD.open(bookPath, FILE_READ);
        if (f) {
            f.seek(start);
            uint32_t p = start;
            uint32_t firstSpace = 0;
            while (p < cur) {
                int c = f.read();
                if (c < 0) break;
                p++;
                if (c == '\n') { start = p; firstSpace = 0; break; }
                if (c == ' ' && firstSpace == 0) firstSpace = p;
            }
            if (firstSpace && start < firstSpace && p >= cur) start = firstSpace;
            f.close();
        }
    }

    uint32_t page = start;
    for (int guard = 0; guard < 40; guard++) {
        uint32_t next = layoutBookPage(page, false);
        if (next >= cur || next <= page) return page;
        page = next;
    }
    return page;
}

static void turnPage() {
    saveBookmark();
    if (++bookTurnsSinceFull >= BOOK_FULL_REFRESH_EVERY) {
        bookTurnsSinceFull = 0;
        fullRefreshNeeded = true;      // clears the ghosting partial updates leave
    } else {
        fullRefreshNeeded = false;
    }
    requestUIUpdate = true;
}

void renderBookList() {
    drawHeader(tr_books[currentLang], false);
    int scrW = display.width();
    int scrH = GLASS_H;
    int rightPanelW = 30;
    int contentW = scrW - rightPanelW;
    int cx = contentW + rightPanelW / 2;

    display.drawLine(contentW, 20, contentW, scrH, GxEPD_BLACK);
    u8g2Fonts.setFont(u8g2_font_6x10_tf);

    const int startY = 35;
    const int maxVisible = 6;
    int startIdx = 0;
    if (bookSelectionIndex > maxVisible - 1) startIdx = bookSelectionIndex - (maxVisible - 1);

    for (int i = 0; i < maxVisible; i++) {
        int idx = startIdx + i;
        if (idx >= bookFileCount) break;
        int y = startY + i * 16;
        if (idx == bookSelectionIndex) {
            display.fillRoundRect(4, y - 10, contentW - 8, 14, 2, GxEPD_BLACK);
            u8g2Fonts.setForegroundColor(GxEPD_WHITE);
            u8g2Fonts.setBackgroundColor(GxEPD_BLACK);
        } else {
            u8g2Fonts.setForegroundColor(GxEPD_BLACK);
            u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
        }
        String label = (idx == 0) ? String("< MENU") : bookDisplayName(bookFiles[idx]);
        u8g2Fonts.setCursor(8, y);
        u8g2Fonts.print(label.c_str());
    }

    if (bookFileCount <= 1) {
        u8g2Fonts.setForegroundColor(GxEPD_BLACK);
        u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
        u8g2Fonts.setFont(u8g2_font_helvB08_tf);
        const char* l1 = sdDetected ? tr_no_books[currentLang] : "SD CARD ERROR!";
        u8g2Fonts.setCursor((contentW - u8g2Fonts.getUTF8Width(l1)) / 2, 72);
        u8g2Fonts.print(l1);
        if (sdDetected) {
            u8g2Fonts.setFont(u8g2_font_5x7_tf);
            const char* l2 = tr_add_books[currentLang];
            u8g2Fonts.setCursor((contentW - u8g2Fonts.getUTF8Width(l2)) / 2, 88);
            u8g2Fonts.print(l2);
        }
    }

    drawSidebarBtn(cx, 30, "A", "UP");
    drawSidebarBtn(cx, 58, "C", "DWN");
    drawSidebarBtn(cx, 86, "B", "OPEN");
}

void renderReader() {
    if (bookPath.length() == 0 || bookSize == 0) {
        // Woken into the reader with no book open (after a reset): the list.
        openBookList();
        renderBookList();
        return;
    }

    display.fillScreen(GxEPD_WHITE);
    const int scrW = display.width();

    // Slim header: title, progress and what the buttons do. A full black bar
    // would take two lines of text.
    u8g2Fonts.setFont(u8g2_font_5x7_tf);
    u8g2Fonts.setForegroundColor(GxEPD_BLACK);
    u8g2Fonts.setBackgroundColor(GxEPD_WHITE);

    const int pct = bookSize ? (int)((uint64_t)bookOffset * 100 / bookSize) : 0;
    char right[24];
    snprintf(right, sizeof(right), "%d%%  A< B:LIST >C", pct);
    const int rightW = u8g2Fonts.getUTF8Width(right);
    u8g2Fonts.setCursor(scrW - rightW - 2, 7);
    u8g2Fonts.print(right);

    String title = bookDisplayName(bookName);
    const int titleMax = scrW - rightW - 10;
    while (title.length() > 1 && u8g2Fonts.getUTF8Width(title.c_str()) > titleMax) {
        title.remove(title.length() - 1);
    }
    u8g2Fonts.setCursor(2, 7);
    u8g2Fonts.print(title.c_str());

    // Progress through the book as a hairline under the header.
    display.drawFastHLine(0, 10, scrW, GxEPD_BLACK);
    display.fillRect(0, 9, (int)((uint64_t)scrW * bookOffset / (bookSize ? bookSize : 1)), 3, GxEPD_BLACK);

    bookNextOffset = layoutBookPage(bookOffset, true);

    if (bookNextOffset >= bookSize) {
        u8g2Fonts.setFont(u8g2_font_5x7_tf);
        const char* endTxt = "- END -";
        u8g2Fonts.setCursor((scrW - u8g2Fonts.getUTF8Width(endTxt)) / 2, GLASS_H - 2);
        u8g2Fonts.print(endTxt);
    }
    watchReaderPage();   // the same page on the watch, when it reads along
}

// Buttons on the two book pages. Returns true when it handled them.
bool handleBookButtons(bool pA, bool pB, bool pC) {
    if (currentState == PAGE_BOOK_LIST) {
        if (pA) {
            bookSelectionIndex = (bookSelectionIndex > 0) ? bookSelectionIndex - 1 : bookFileCount - 1;
            requestUIUpdate = true; fullRefreshNeeded = false;
        } else if (pC) {
            bookSelectionIndex = (bookSelectionIndex < bookFileCount - 1) ? bookSelectionIndex + 1 : 0;
            requestUIUpdate = true; fullRefreshNeeded = false;
        } else if (pB) {
            if (bookSelectionIndex == 0) {
                currentState = PAGE_MENU_MAIN;
                fullRefreshNeeded = false;
                requestUIUpdate = true;
            } else {
                openBook(bookSelectionIndex);
            }
        }
        return true;
    }

    if (currentState == PAGE_READER) {
        if (pC) {
            if (bookNextOffset > bookOffset && bookNextOffset < bookSize) {
                if (bookHistCount == BOOK_HISTORY) {
                    memmove(bookHist, bookHist + 1, sizeof(uint32_t) * (BOOK_HISTORY - 1));
                    bookHistCount--;
                }
                bookHist[bookHistCount++] = bookOffset;
                bookOffset = bookNextOffset;
                turnPage();
            }
        } else if (pA) {
            if (bookOffset > 0) {
                bookOffset = (bookHistCount > 0) ? bookHist[--bookHistCount]
                                                 : previousPageStart(bookOffset);
                turnPage();
            }
        } else if (pB) {
            saveBookmark();
            openBookList();
        }
        return true;
    }
    return false;
}

// ---------------------------------------------------------------- the watch
// The page on the reader as text, for the watch (glyph_watch.ino). False
// when no book is open.
bool readerPageText(String &title, int &percent, String &text) {
    if (currentState != PAGE_READER || bookPath.length() == 0 || bookSize == 0) return false;
    static char buf[1501];
    uint32_t to = bookNextOffset > bookOffset ? bookNextOffset : bookOffset;
    if (to - bookOffset > 1500) to = bookOffset + 1500;
    title = bookDisplayName(bookName);
    percent = (int)((uint64_t)bookOffset * 100 / bookSize);
    text = "";
    if (to <= bookOffset) return true;
    acquireSD();
    File f = SD.open(bookPath, FILE_READ);
    if (!f) return true;
    f.seek(bookOffset);
    int n = f.read((uint8_t *)buf, to - bookOffset);
    f.close();
    buf[n > 0 ? n : 0] = 0;
    text = String(buf);
    return true;
}

// A book picked on the watch: [i] counts from 0 in the list the watch got.
void openBookFromWatch(int i) {
    scanBooks();
    openBook(i + 1);
}
