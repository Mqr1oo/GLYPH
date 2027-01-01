//file name:glyph_mesh.ino
// The team on top of the mesh: acknowledgements, range measurement and what
// happens with a teammate's message. Sending, relaying and airtime are
// glyph_mt.ino's.

// Never goes back, not even when the battery is taken out: teammates drop a
// counter they have already seen, and after a battery change a GLYPH that
// started again from 1 was ignored, SOS included, until it caught up. Flash
// holds a number ahead of the one in use, written once in 256 messages.
uint32_t nextTxCounter() {
    static uint32_t reserved = 0;
    if (txCounter == 0) txCounter = prefs.getUInt("txc", 0);
    txCounter++;
    if (reserved == 0 || txCounter >= reserved) {
        reserved = txCounter + 256;
        prefs.putUInt("txc", reserved);
    }
    return txCounter;
}

// Answers are spread out, or simultaneous repliers drown each other.
static void answerLater(MtTx *t) {
    if (t) t->dueAt = millis() + ACK_DELAY_MIN_MS + (esp_random() % ACK_DELAY_SPREAD_MS);
}

// Pings and their answers carry the sender's position too: the team list and
// the watch's radar move with them, so a ping finds the team.
static void noteTeammate(const GlyphMessage &msg) {
    if (msg.hasCoords && msg.sender.length() > 0) upsertTeammate(msg.sender, msg.lat, msg.lon);
}

// A packet sealed with the team key. Only those reach the team radar: anyone
// else in range could otherwise place fake teammates on it.
void teamReceived(const GlyphMessage &msg, const MtHeader &h, float snr, float rssi) {
    if (!msg.valid || !takeCounter(msg.sender, msg.counter)) return;
    noteTeammate(msg);

    char buf[40];
    switch (msg.type) {
        case MSG_ACK: {
            // "name: 0000001A>whom": for the phone, and only if it is ours.
            const int gt = msg.body.indexOf('>');
            if (gt < 8 || msg.body.substring(gt + 1) != myName) return;
            mtTeamAcked(strtoul(msg.body.substring(gt - 8, gt).c_str(), NULL, 16));
            notifyPhone("SYS_ACK:" + msg.sender + "|" + msg.body);
            return;
        }
        case MSG_PING:
            snprintf(buf, sizeof(buf), ": PONG %.0fdBm %.1fdB", rssi, snr);
            answerLater(mtQueueTeam(MSG_PONG, myName + buf, true, 0));
            return;
        case MSG_PONG:
            logRangeSample(msg.sender, rssi, snr, msg.lat, msg.lon);
            notifyPhone("SYS_RANGE:" + msg.sender + "|" + String(rssi, 0) + "|" + String(snr, 1) + "|" + msg.body);
            return;
        case MSG_TEXT:
            // Sent and heard are different things. The ack carries the
            // counter of the message it confirms.
            snprintf(buf, sizeof(buf), ": %08lX>", (unsigned long)msg.counter);
            answerLater(mtQueueTeam(MSG_ACK, myName + buf + msg.sender, false, mtReplyHops(h)));
            break;
        case MSG_SOS:
            break;
        default:
            return;             // from a newer GLYPH
    }
    mtAttention = true;
    showIncoming(msg.body, msg.type == MSG_SOS, true);
}

// Range ping: every teammate that hears it directly answers with the RSSI and
// SNR it measured and its position, and the pair is logged to the card.
void sendRangePing() {
    if (currentPowerMode == STEALTH_MODE) { notifyPhone("[SYS] Stealth mode: radio silent"); return; }
    if (!mtQueueTeam(MSG_PING, myName + ": PING", true, 0)) { notifyPhone("[SYS] The radio is busy, try again"); return; }
    notifyPhone("[SYS] Range ping sent");
}

void logRangeSample(const String &peer, float rssi, float snr,
                    double peerLat, double peerLon) {
    if (!sdDetected) return;
    acquireSD();
    File f = SD.open("/range_" + formatLocalDateFile() + ".csv", FILE_APPEND);
    if (!f) return;

    if (f.size() == 0) f.println("time,peer,rssi_dbm,snr_db,my_lat,my_lon,peer_lat,peer_lon,distance_m");

    double myLat, myLon;
    getGpsPosition(myLat, myLon);
    double distM = (peerLat != 0.0 || peerLon != 0.0)
                 ? calculateDistance(myLat, myLon, peerLat, peerLon) * 1000.0 : -1.0;

    f.println(formatLocalTimeSec() + "," + peer + "," + String(rssi, 0) + "," + String(snr, 1)
              + "," + String(myLat, 6) + "," + String(myLon, 6)
              + "," + String(peerLat, 6) + "," + String(peerLon, 6)
              + "," + String(distM, 0));
    f.flush();
    f.close();
}
