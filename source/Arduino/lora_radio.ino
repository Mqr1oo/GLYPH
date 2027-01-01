//file name:lora_radio.ino

// The draft, out on the radio (glyph_mt.ino). Kept when it could not be
// queued, so nothing typed with three buttons is lost.
void executeSendMsg() {
    if (msgDraft.length() == 0 || currentPowerMode == STEALTH_MODE) return;
    if (!health.radioOk) { notifyPhone("[SYS] Radio unavailable, message not sent"); return; }
    const bool toOne = currentState == PAGE_KEYBOARD && draftTo.length();
    if (mtSendText(toOne ? "/dm " + draftTo + " " + msgDraft : msgDraft)) {
        msgDraft = "";
        if (toOne) draftTo = "";
        currentState = PAGE_LORA;
    }
    fullRefreshNeeded = false;
    requestUIUpdate = true;
    pingActivity();
}
