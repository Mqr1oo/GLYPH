// Local-only controls. Only Find Me explicitly publishes a position.
static String rsDraft;
static char trailFix[12][52], trailInfo[12][28], findFix[52];
static int trailCount=0, trailNext=0, trailView=0;
static uint32_t trailAt=0, findAt=0, findStart=0;
static int findAttempts=0;
static PowerMode beforeRescue=NORMAL_MODE;
static const uint32_t FIND_INTERVAL=300000UL;
static const char *findStatus="OFF";

void rescueSample(const char *fix,const char *details){
    uint32_t now=millis();
    if(rescueBeacon){ strcpy(findFix,fix); findAt=now; }
    if(!rescueHistory || (trailCount && now-trailAt<60000UL)) return;
    strcpy(trailFix[trailNext],fix);
    strcpy(trailInfo[trailNext],details);
    trailAt=now;
    trailNext=(trailNext+1)%12;
    if(trailCount<12) trailCount++;
}

static void findStop(const char *why){
    rescueCancelPacket();
    rescueBeacon=false;
    memset(findFix,0,sizeof(findFix));
    findStatus=why;
    if(currentState==PAGE_RESCUE) requestUIUpdate=true;
}

void rescueTick(){
    if(currentState!=PAGE_RESCUE && rsDraft.length()) rsDraft="";
    if(rescuePower && currentPowerMode!=ECO_MODE) rescuePower=false;
    if(!rescueBeacon) return;
    uint32_t now=millis(), elapsed=now-findStart;
    if(!mtActive() || simActive || sosArmed() || wifiOtaBusy()){
        findStop("STOPPED"); return;
    }
    if(elapsed>=6*FIND_INTERVAL){ findStop("DONE"); return; }
    if(findPacket && now-findQueued>=15000UL) rescueCancelPacket();
    if(elapsed<findAttempts*FIND_INTERVAL) return;
    // Allow acquisition before first packet. Never catch up with a burst.
    bool fresh=findFix[0] && now-findAt<30000UL && liveGnssFix();
    if(!findAttempts && !fresh && elapsed<20000UL) return;
    findAttempts=elapsed/FIND_INTERVAL+1;
    String body=String("FIND ME ")+(fresh ? String(findFix) : String("NO GPS FIX"));
    body+=" BAT "+String(getBatteryPercent())+"%";
    findStatus=rescueQueue(body)?"ACTIVE":"SKIPPED";
    if(currentState==PAGE_RESCUE) requestUIUpdate=true;
}

enum RescueScreen { RS_LIST,RS_CONFIRM,RS_TRAIL,RS_PASSPORT,RS_FIELDS,RS_EDIT,RS_SAVE };
static int rsScreen=RS_LIST, rsRow=0, rsLang=0, rsField=0, rsKey=0, rsGroup=-1;
static const char *const rsKeys[]={"ABCDEF","GHIJKL","MNOPQR","STUVWX","YZ0123","456789"," +-/.,","():?!'","DELETE","SAVE","CANCEL"};
static const char *const rsLabels[][6]={
    {"EN","NAME","BLOOD","ALLERGY","MEDS/DX","CALL"},
    {"RO","NUME","GRUPA","ALERGII","TRAT/DX","SUNATI"},
    {"FR","NOM","GROUPE","ALLERGIE","MEDS/DX","APPELER"},
    {"DE","NAME","BLUT","ALLERGIE","MED/DX","ANRUF"},
    {"ES","NOMBRE","SANGRE","ALERGIA","MED/DX","LLAMAR"},
    {"IT","NOME","GRUPPO","ALLERGIE","MED/DX","CHIAMARE"}
};
static const char *const rsItems[]={"Find Me","Rescue Mode","Last Seen","Medical Passport"};
static bool rsSaveError=false;
void rescueOpen(){
    currentState=PAGE_RESCUE;
    rsScreen=RS_LIST; rsRow=0; rsDraft="";
    static const int languageMap[]={1,0,4,2,3,5};
    rsLang=currentLang>=0 && currentLang<6?languageMap[currentLang]:0;
}
static void rescueToggle(){
    if(rsRow==0){
        if(rescueBeacon) findStop("OFF");
        else if(!mtActive() || simActive || sosArmed() || wifiOtaBusy()) findStatus="BLOCKED";
        else {
            findStart=millis(); findAttempts=findSent=0;
            findFix[0]=0; rescueBeacon=true; findStatus="WAIT GPS";
        }
    } else if(rsRow==1){
        if(!rescuePower && currentPowerMode==STEALTH_MODE) return;
        if(!rescuePower) beforeRescue=currentPowerMode;
        rescuePower=!rescuePower;
        currentPowerMode=rescuePower ? ECO_MODE : beforeRescue;
        applyPowerMode(currentPowerMode);
        notifyPhone("SYS_PWR:"+String((int)currentPowerMode));
    } else if(rsRow==2) {
        rescueHistory=!rescueHistory;
        trailCount=trailNext=trailView=0;
        memset(trailFix,0,sizeof(trailFix));
        memset(trailInfo,0,sizeof(trailInfo));
    }
}
void rescueButtons(bool a,bool b,bool c){
    if((int)a+b+c!=1) return;
    fullRefreshNeeded=false; requestUIUpdate=true;
    switch(rsScreen){
    case RS_LIST:
        if(a) currentState=PAGE_MENU_MAIN;
        else if(c) rsRow=(rsRow+1)%4;
        else if(rsRow==3) rsScreen=RS_PASSPORT;
        else if(rsRow==2 && rescueHistory){trailView=0;rsScreen=RS_TRAIL;}
        else if(rsRow==0 && rescueBeacon) findStop("OFF");
        else rsScreen=RS_CONFIRM;
        break;
    case RS_CONFIRM:
        if(b) rescueToggle();
        rsScreen=RS_LIST;
        break;
    case RS_TRAIL:
        if(a) rsScreen=RS_LIST;
        else if(b) rsScreen=RS_CONFIRM;
        else if(trailCount) trailView=(trailView+1)%trailCount;
        break;
    case RS_PASSPORT:
        if(a) rsScreen=RS_LIST;
        else if(c) rsLang=(rsLang+1)%6;
        else {rsField=0;rsScreen=RS_FIELDS;}
        break;
    case RS_FIELDS:
        if(a) rsScreen=RS_PASSPORT;
        else if(c) rsField=(rsField+1)%MED_FIELDS;
        else {
            rsDraft=medField(rsField);
            rsKey=0; rsGroup=-1; rsScreen=RS_EDIT;
        }
        break;
    case RS_EDIT: {
        int n=rsGroup<0?11:6;
        if(!b){rsKey=(rsKey+(a?n-1:1))%n;break;}
        if(rsGroup>=0){
            if(rsDraft.length()<MED_MAX[rsField]) rsDraft+=rsKeys[rsGroup][rsKey];
            rsKey=rsGroup; rsGroup=-1;
        }else if(rsKey<8){rsGroup=rsKey;rsKey=0;}
        else if(rsKey==8){if(rsDraft.length())rsDraft.remove(rsDraft.length()-1);}
        else if(rsKey==9){rsScreen=RS_SAVE;rsSaveError=false;}
        else {rsDraft="";rsScreen=RS_FIELDS;}
        break;
    }
    case RS_SAVE:
        if(!b){rsScreen=RS_EDIT;break;}
        rsDraft.trim();
        if(rsDraft.length()) prefs.putString(MED_KEYS[rsField],rsDraft);
        else prefs.remove(MED_KEYS[rsField]);
        rsSaveError=medField(rsField)!=rsDraft;
        if(!rsSaveError){rsDraft="";rsScreen=RS_FIELDS;}
        break;
    }
}

static void rsLine(int y,const String &s,bool dark=false){
    if(dark) display.fillRect(0,y-13,display.width(),17,GxEPD_BLACK);
    u8g2Fonts.setForegroundColor(dark?GxEPD_WHITE:GxEPD_BLACK);
    u8g2Fonts.setBackgroundColor(dark?GxEPD_BLACK:GxEPD_WHITE);
    u8g2Fonts.setFont(u8g2_font_6x12_tf);
    u8g2Fonts.setCursor(4,y);u8g2Fonts.print(s.substring(0,40));
}
// Four fixed targets on 250 x 122 glass. Selection never moves the other tools.
static void rescueIcon(int tool,int x,int y,uint16_t ink){
    if(tool==0){
        display.fillCircle(x,y,3,ink);
        for(int d=-1;d<=1;d+=2){
            for(int r=6;r<=10;r+=4){
                display.drawLine(x+d*(r-2),y-r+3,x+d*r,y-2,ink);
                display.drawLine(x+d*r,y-2,x+d*r,y+2,ink);
                display.drawLine(x+d*r,y+2,x+d*(r-2),y+r-3,ink);
            }
        }
        display.fillRect(x-1,y+3,3,7,ink);
    }else if(tool==1){
        display.drawRoundRect(x-10,y-6,19,13,3,ink);
        display.fillRect(x+9,y-2,2,5,ink);
        for(int k=0;k<2;k++)display.fillRect(x-7+k*5,y-3,4,7,ink);
    }else if(tool==2){
        display.drawCircle(x,y-3,7,ink);
        display.fillCircle(x,y-3,3,ink);
        display.drawLine(x-6,y+1,x,y+10,ink);
        display.drawLine(x+6,y+1,x,y+10,ink);
    }else{
        display.fillRoundRect(x-3,y-9,7,19,1,ink);
        display.fillRoundRect(x-9,y-3,19,7,1,ink);
    }
}
static void rescueGrid(){
    const bool ro=currentLang==0;
    const char* names[]={"Find Me",ro?"Rezerva":"Rescue Mode",ro?"Istoric GPS":"Last Seen",ro?"Fisa medicala":"Medical ID"};
    u8g2Fonts.setForegroundColor(GxEPD_BLACK);
    u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
    u8g2Fonts.setFont(u8g2_font_helvB10_tf);
    u8g2Fonts.setCursor(4,13);u8g2Fonts.print(ro?"Salvare":"Rescue");
    u8g2Fonts.setFont(u8g2_font_6x12_tf);
    if(rescueBeacon){
        uint32_t elapsed=millis()-findStart;
        int left=elapsed>=6*FIND_INTERVAL?0:30-elapsed/60000UL;
        u8g2Fonts.setCursor(85,13);u8g2Fonts.print(String("PUBLIC  ")+left+" min");
    }
    String charge=String(batteryShownPercent())+"%";
    u8g2Fonts.setCursor(245-6*charge.length(),13);u8g2Fonts.print(charge);
    for(int i=0;i<4;i++){
        int x=2+(i%2)*125,y=19+(i/2)*44;
        bool active=rsRow==i;
        uint16_t ink=active?GxEPD_WHITE:GxEPD_BLACK;
        if(active)display.fillRoundRect(x,y,121,40,7,GxEPD_BLACK);
        else display.drawRoundRect(x,y,121,40,7,GxEPD_BLACK);
        rescueIcon(i,x+17,y+19,ink);
        u8g2Fonts.setForegroundColor(ink);
        u8g2Fonts.setBackgroundColor(active?GxEPD_BLACK:GxEPD_WHITE);
        u8g2Fonts.setFont(u8g2_font_helvB10_tf);
        if(u8g2Fonts.getUTF8Width(names[i])>86)u8g2Fonts.setFont(u8g2_font_helvB08_tf);
        u8g2Fonts.setCursor(x+33,y+17);u8g2Fonts.print(names[i]);
        String sub;
        if(i==0)sub=rescueBeacon ? String(findStatus)+" "+findSent+" TX" :
            !strcmp(findStatus,"OFF")?String("LoRa"):String(findStatus);
        if(i==1)sub=rescuePower?"Eco / 45s":currentPowerMode==STEALTH_MODE?"Stealth":ro?"Inactiv":"Off";
        if(i==2)sub=rescueHistory?String(trailCount)+" / 12":String(ro?"Inactiv":"Off");
        if(i==3)sub=medicalFilled()?(ro?"6 limbi":"6 languages"):(ro?"Completeaza":"Set up");
        u8g2Fonts.setFont(u8g2_font_6x12_tf);
        u8g2Fonts.setCursor(x+33,y+32);u8g2Fonts.print(sub);
    }
    u8g2Fonts.setForegroundColor(GxEPD_BLACK);
    u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
    u8g2Fonts.setCursor(5,118);u8g2Fonts.print(ro?"A Inapoi":"A Back");
    u8g2Fonts.setCursor(98,118);u8g2Fonts.print(rsRow==0 && rescueBeacon?"B STOP":ro?"B Alege":"B Open");
    u8g2Fonts.setCursor(201,118);u8g2Fonts.print(ro?"C Urm.":"C Next");
}
void rescueRender(){
    display.fillScreen(GxEPD_WHITE);
    if(rsScreen==RS_LIST){rescueGrid();return;}
    const char *const *labels=rsLabels[rsLang];
    if(rsScreen==RS_PASSPORT){
        medicalPanel(labels,String("A Back     B Edit     C Language / ")+labels[0],false);
        return;
    }
    String title="GLYPH   /   RESCUE";
    if(rescueBeacon) {
        uint32_t elapsed=millis()-findStart;
        int left=elapsed>=6*FIND_INTERVAL?0:30-elapsed/60000UL;
        title=String("PUBLIC BEACON   /   ")+left+" min left";
    }
    if(rsScreen==RS_FIELDS) title=String("+ MEDICAL PASSPORT   /   ")+labels[0];
    rsLine(13,title,true);
    if(rsScreen==RS_CONFIRM){
        rsLine(34,rsItems[rsRow]);
        if(rsRow==0){
            rsLine(55,"PUBLIC LoRa: GPS + UTC + battery");
            rsLine(71,"No fix? Sends without location.");
            rsLine(87,"Every 5 min / 30 min. Not SOS.");
        }else if(rsRow==1){
            rsLine(55,rescuePower?"Restore previous power mode?":"ECO GPS / LoRa stays on");
            rsLine(71,"Idle standby after 45 seconds");
            rsLine(87,currentPowerMode==STEALTH_MODE?"Blocked: leave STEALTH first":"Fall sensing pauses in standby");
        }else{
            rsLine(55,rescueHistory?"Stop and erase history?":"Save 12 recent GPS fixes in RAM?");
            rsLine(71,"Visible to anyone on this device");
            rsLine(87,"Once a minute / lost on reboot");
        }
        rsLine(117,"A Cancel             B Confirm");
    }else if(rsScreen==RS_TRAIL){
        rsLine(33,String("LAST SEEN   ")+(trailCount?trailView+1:0)+" / "+trailCount+"   NEWEST FIRST");
        if(trailCount){
            int pos=(trailNext+11-trailView)%12;
            String fix=trailFix[pos];int split=fix.indexOf(' ',5);
            rsLine(53,fix.substring(5,split));
            rsLine(71,fix.substring(split+1)+" UTC");
            rsLine(89,trailInfo[pos]);
        }else rsLine(60,"Waiting for a reliable GPS fix");
        rsLine(117,"A Back     B Stop/erase     C Older");
    }else if(rsScreen==RS_FIELDS){
        for(int i=0;i<5;i++)rsLine(32+i*17,String(labels[i+1])+"  "+medField(i),i==rsField);
        rsLine(117,"A Back      B Edit       C Next");
    }else{
        rsLine(33,String(labels[rsField+1])+"   "+rsDraft.length()+"/"+(int)MED_MAX[rsField]);
        rsLine(49,rsDraft.substring(0,38));rsLine(63,rsDraft.substring(38));
        if(rsScreen==RS_SAVE){
            rsLine(87,rsSaveError?"Save failed":rsDraft.length()?"Save on GLYPH? Visible on low power":"Erase this field?");
            rsLine(117,"A Back                 B Confirm");
        }else{
            String key=rsGroup<0?String(rsKeys[rsKey]):String(rsKeys[rsGroup][rsKey]);
            if(key==" ")key="SPACE";
            rsLine(86,String(" <   ")+key+"   >  "+(rsGroup<0?"GROUP":"LETTER"),true);
            rsLine(117,"A Prev       B Pick       C Next");
        }
    }
}
