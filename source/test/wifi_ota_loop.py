"""Exercise the actual bounded download loop without a radio or flash writes."""
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
src = (root / "Arduino/glyph_wifi_ota.ino").read_text(encoding="utf-8")
config = (root / "Arduino/glyph_config.h").read_text(encoding="utf-8")
limits = "\n".join(line for line in config.splitlines()
                   if line.startswith("static const") and " WOTA_" in line)
loop = src[src.index("void serviceWifiOta() {"):src.index("bool wifiOtaBusy()")]
harness = r"""
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <stdlib.h>
#include <math.h>
struct String {
    char value[100];
    String(const char* x){snprintf(value,sizeof(value),"%s",x);}
    String(int n){snprintf(value,sizeof(value),"%d",n);}
    const char* c_str(){return value;}
    int length(){return strlen(value);}
    bool operator!=(String x){return strcmp(value,x.value)!=0;}
};
String operator+(String a,String b){strncat(a.value,b.value,99-a.length());return a;}
enum {WOTA_IDLE,WOTA_CONNECTING,WOTA_DOWNLOADING,WL_CONNECTED,WL_NO_SSID_AVAIL,WL_CONNECT_FAILED,BLE_NOTIFY_GAP_MS};
int wotaState=WOTA_DOWNLOADING,wotaLastPct=-1,wotaSha=0;
size_t wotaGot=0,wotaTotal=100000;
unsigned wotaStarted=0;
bool tripAlert=false,tripImpactPending=false,isRecording=false;
bool urgent=false,low=false,connected=true;
bool sosArmed(){return urgent;}
bool safetyOn(){return false;}
bool uploadBusy(){return false;}
bool fileTransferBusy(){return false;}
bool batteryLow(){return low;}
bool batteryCharging(){return false;}
unsigned wotaLastReport=0,wotaLastData=0,now=10;
unsigned millis(){return now;}
void pingActivity(){}
void delay(int){}
void wotaBeginDownload(){}
bool requestUIUpdate=false;
int wotaDrawPct=0,stages=0;
unsigned wotaDrawAt=0;
void wotaExpire(){}
void wotaShow(const char*,const char*){stages++;}
void wotaCleanup(){wotaState=WOTA_IDLE;}
const char *whyFailed=nullptr;
void abortWifiOta(const char* reason){whyFailed=reason;wotaCleanup();}
int progress=-1;
void notifyPhone(String s){
    if (!strncmp(s.value,"SYS_WOTA:",9)) progress=atoi(s.value+9);
}
String wotaExpectSha="expected";
String wotaShaHex(){return "expected";}
void mbedtls_sha256_update(int*,uint8_t*,size_t){}
struct Wifi {int status(){return WL_CONNECTED;}} WiFi;
struct WiFiClient {
    int limit=4096, calls=0;
    int available(){return connected && now<45000?50000:0;}
    int read(uint8_t*,size_t n){assert(n<=4096);calls++;return n>(size_t)limit?limit:n;}
} streamMock;
struct HTTP {
    WiFiClient* getStreamPtr(){return &streamMock;}
    bool connected(){return ::connected;}
} http,*wotaHttp=&http;
struct Writer {
    size_t write(uint8_t*,size_t n){return n;}
    bool end(bool){return true;}
    const char* errorString(){return "failed";}
} Update;
struct Board {int resets=0;void restart(){resets++;}} ESP;
"""
checks = r"""
int main(){
    serviceWifiOta();
    assert(progress==8 && wotaGot==8192);
    streamMock.limit=257;
    now=1300;
    serviceWifiOta();
    assert(progress==10 && wotaGot==10248 && streamMock.calls==10 && requestUIUpdate);
    streamMock.limit=4096;
    urgent=true;
    serviceWifiOta();
    assert(wotaGot==10248 && !strcmp(whyFailed,"DEVICE BUSY"));
    urgent=false; low=true; wotaState=WOTA_DOWNLOADING;
    serviceWifiOta();
    assert(!strcmp(whyFailed,"LOW POWER"));
    low=false; connected=false; wotaState=WOTA_DOWNLOADING;
    serviceWifiOta();
    assert(!strcmp(whyFailed,"CONNECTION LOST"));
    connected=true; wotaState=WOTA_DOWNLOADING; now=46300;
    serviceWifiOta();
    assert(!strcmp(whyFailed,"WIFI STALLED") && !ESP.resets);
    now=10; wotaExpectSha="wrong"; wotaState=WOTA_DOWNLOADING; wotaGot=0;
    for(int i=0;i<20;i++)serviceWifiOta();
    assert(!ESP.resets && strstr(whyFailed,"DOES NOT MATCH"));
    wotaState=WOTA_DOWNLOADING; wotaGot=0; wotaExpectSha="expected"; wotaLastPct=-1;
    for(int i=0;i<20;i++)serviceWifiOta();
    assert(stages==3);
    assert(ESP.resets==1 && progress==100 && wotaGot==wotaTotal);
    puts("OTA loop passed with simulated network, flash, checksum and restart");
}
"""
with tempfile.TemporaryDirectory() as work:
    file = Path(work) / "loop.cpp"
    file.write_text("\n".join((harness, limits, loop, checks)), encoding="utf-8")
    exe = Path(work) / "loop.exe"
    compiler = [os.environ.get("CXX", "c++")]
    if os.environ.get("ZIG"):
        compiler = [os.environ["ZIG"], "c++", "-nostdlib++"]
    subprocess.run(compiler + ["-std=c++17", str(file), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
