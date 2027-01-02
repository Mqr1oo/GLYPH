#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include <sys/time.h> 
#include <math.h>
#include <new>
#include "driver/gpio.h" 
#include "esp_sleep.h"
#include <Preferences.h> 
#include <WiFi.h>  
#include <esp_ota_ops.h>
#include "mbedtls/aes.h"
#include "mbedtls/md.h"    
#include "mbedtls/base64.h"
#include "glyph_map_core.h"
#include "glyph_field_core.h"
#include "glyph_trip_core.h"

#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>

#define Module Modulino_Module_Fix
#include <Modulino.h>
#undef Module

#include <Button2.h> 
#include <RadioLib.h> 
#include <SD.h>
#include <LittleFS.h>
#include <GxEPD.h>
#include <GxDEPG0213BN/GxDEPG0213BN.h> 
#include <GxIO/GxIO_SPI/GxIO_SPI.h>
#include <U8g2_for_Adafruit_GFX.h>
#include <SparkFun_u-blox_GNSS_Arduino_Library.h>
#include <Adafruit_SHT4x.h>
#include <Adafruit_LSM6DSOX.h>
#include <Adafruit_LIS3MDL.h>

#include "glyph_medical_core.h"
#include "glyph_types.h"
#include "glyph_safety_core.h"

// Data compilarii, ZZ.LL.AA, cu .N pentru a doua compilare din aceeasi zi
// (03.10.26.2). SCHIMB-O LA FIECARE BUILD PE CARE IL PUBLICI:
// aplicatia compara acest numar cu cel de pe site ca sa spuna daca aparatul a
// ramas in urma. Doua compilari diferite sub acelasi numar inseamna ca ti se
// spune "up to date" cand nu esti. flasher/publish.py refuza sa publice asa.
const String OS_VERSION = "02.01.27.12";

#define PIN_BAT_ADC        1   
#define BTN_PIN            0   
#define RADIO_POW_PIN      35   

#define SDCARD_MOSI        11
#define SDCARD_SCLK        14
#define SDCARD_MISO        2
#define SDCARD_CS          13

#define EDP_CS             15
#define EDP_DC             16
#define EDP_RSET           47
#define EDP_BUSY           48

#define RADIO_SCLK         5
#define RADIO_MISO         3
#define RADIO_MOSI         6
#define RADIO_CS           7
#define RADIO_DIO1         33
#define RADIO_RST          8
#define RADIO_BUSY         34

#define I2C_SDA            43
#define I2C_SCL            44

bool qwiic_ok = false;
String chipId();
bool buttons_ok = false;
// The GLYPH carrier board (hardware/glyph-carrier) has its A, B, C buttons
// on a PCF8574 at 0x20, ports P0..P2, low while pressed; without it they
// are the Arduino Modulino Buttons.
static const uint8_t PCF_BUTTONS_ADDR = 0x20;
bool pcfButtons = false;
bool sht_ok = false;
bool imu_ok = false;
bool mag_ok = false;
bool gps_ok = false;
bool sdDetected = false;

// Defined here because the main sketch is concatenated first by the Arduino
// builder, so the symbol must exist from the start.
DeviceHealth health;

TaskHandle_t buttonTaskHandle;
TaskHandle_t sensorTaskHandle;
SemaphoreHandle_t i2cMutex;

volatile bool raw_A = false, raw_B = false, raw_C = false;
volatile bool latched_pA = false, latched_pB = false, latched_pC = false;
volatile bool new_gps_data = false;

volatile bool virt_pA = false;
volatile bool virt_pB = false;
volatile bool virt_pC = false;
volatile bool virt_longA = false;
volatile bool virt_longB = false;
volatile bool virt_longC = false;
volatile bool virt_comboAB = false;
volatile bool virt_comboAC = false;
volatile bool virt_comboBC = false;

RTC_DATA_ATTR SystemState currentState = PAGE_INIT_LANG; 

bool requestUIUpdate = false; 
bool fullRefreshNeeded = true; 
unsigned long lastFullRefreshTime = 0; 
RTC_DATA_ATTR int mapZoomLevel = ZOOM_HILLS;
bool simActive = false;

String currentKmlOverlay = ""; 
String kmlFiles[MAX_KML_FILES];
int kmlFileCount = 0;
int kmlSelectionIndex = 0;

RTC_DATA_ATTR bool isRecording = false; 
RTC_DATA_ATTR char currentRecordDate[32] = ""; 
RTC_DATA_ATTR bool secureMode = true; 
RTC_DATA_ATTR int currentScreenRotation = 3; 
RTC_DATA_ATTR double sessionTotalDistance = 0.0;
// Where and at what scale the map was last drawn (renderMap), so a new fix
// redraws it only when the marker would move on the glass.
double mapDrawnLat = 0, mapDrawnLon = 0, mapDrawnScale = 0;
unsigned long mapDrawnAt = 0;
bool mapHadFix = false, mapHasLast = false;
double mapLastLat = 0, mapLastLon = 0;
uint32_t mapLastAt = 0;
RTC_DATA_ATTR uint8_t trailBreak[(MAX_BREADCRUMBS+7)/8] = {};
bool sdGapPending = false;
unsigned long recStartedMs = 0;       // millis() when the recording started
// The phone asked GLYPH to stay awake while it is linked (CMD_HOLD:1), to
// keep its notifications coming. Cleared when the link ends.
bool phoneHold = false;

RTC_DATA_ATTR float currentTemp = 0.0;
RTC_DATA_ATTR float currentHum = 0.0;
RTC_DATA_ATTR float currentAx = 0.0;
RTC_DATA_ATTR float currentAy = 0.0;
RTC_DATA_ATTR float currentAz = 0.0;


RTC_DATA_ATTR float currentHeading = 0.0; 
RTC_DATA_ATTR float currentSpeed = 0.0;

RTC_DATA_ATTR bool gpsTimeValid = false;
RTC_DATA_ATTR uint16_t gpsYear = 0;
RTC_DATA_ATTR uint8_t gpsMonth = 0, gpsDay = 0, gpsHour = 0, gpsMinute = 0, gpsSecond = 0;

float kmlCacheMinLat = 90, kmlCacheMaxLat = -90, kmlCacheMinLon = 180, kmlCacheMaxLon = -180;
float kmlCacheDistance = 0.0;
bool kmlCacheValid = false;
bool returningRoute = false, routeBreaks = false;
bool standbyGps = false, standbyMedical = false, medicalPrompt=false;
bool autoReserve = false, showLastFix = false, climateLog = false;
bool reserveLatched = false;
volatile bool fieldTimeOk = false;
int kmlCachePointCount = 0;
int logState = 0;
uint32_t trackSampleAt = 0;
bool trackGap = false;
volatile uint32_t envAt = 0;
char fieldFix[52] = "", fixInfo[28] = "";
FieldDrain fieldDrain;
void fieldTick();
bool rescuePower=false, rescueHistory=false, rescueBeacon=false;
void rescueTick();
void rescueOpen();
void rescueButtons(bool a,bool b,bool c);
void rescueRender();
void rescueSample(const char *fix, const char *details);
void rescueCancelPacket();
bool rescueQueue(const String &body);

void tripBegin();
void tripTick();
void tripOpen();
void tripButtons(bool a,bool b,bool c);
void tripAck(uint32_t counter,bool team);
void tripRender();
void tripReport();
void resetMapAudit();
void renderPolitical(int zoom);
bool drawAtlas(double lat,double lon,double scale,double cosL,int cx,int cy,int w,int h,int zoom);
bool drawRoads(double lat,double lon,double scale,double cosL,int cx,int cy,int w,int h,int zoom);
void tripMap(double lat,double lon,double scale,double cosLat,int cx,int cy,int w,int h);
volatile bool tripDetect=false,tripImpactPending=false;
bool tripAlert=false;
int tripPage=0;
volatile float fieldYawRate=0;
volatile uint32_t fieldImuAt=0, fieldImpactAt=0;
uint32_t rescueSince=0;
char lastDetail[46]="";
void expeditionTick();
void routeFlag();
void expeditionButton();
void expeditionRender();
void rescueStats(char *buf,size_t len);
void learnUse();
void expeditionReport();
bool expeditionCommand(const String &cmd);
void sendField();
bool fieldCommand(const String &cmd);
void flipRoute();
String kmlCacheFor = "";   // the overlay the cache was built from

const String KML_CLOSING = "    </coordinates></LineString></Placemark>\n  </Document>\n</kml>\n";

int lastRenderedMinute = -1;
RTC_DATA_ATTR double lastRenderedLat = 0.0;
RTC_DATA_ATTR double lastRenderedLon = 0.0;
RTC_DATA_ATTR double lastLoggedLat = 0.0; 
RTC_DATA_ATTR double lastLoggedLon = 0.0;

Teammate teammates[MAX_TEAMMATES];
int teammateCount = 0;

RTC_DATA_ATTR unsigned long sessionActivityTime = 0;
RTC_DATA_ATTR bool inDeepSleepMode = false;
// The e-paper shows "battery empty" from a low-battery shutdown. Kept across
// deep sleep so a timer wake knows the notice is there to be cleared.
RTC_DATA_ATTR bool battEmptyOnScreen = false;
RTC_DATA_ATTR bool medCardOnScreen = false;   // glyph_medical.ino
unsigned long lastSensorCheck = 0;
volatile unsigned long lastPhysicalMovement = 0; 

Preferences prefs;
RTC_DATA_ATTR int currentLang = 1; 
RTC_DATA_ATTR float currentFreq = 868.0; 
RTC_DATA_ATTR int timeOffset = 2;
// The minutes of a half- or quarter-hour zone (+5:30 is 5 and 30, -3:30 is
// -3 and -30): both parts carry the sign.
RTC_DATA_ATTR int timeOffsetMin = 0;
// A short message over the current page (glyph_setup.ino, showNotice).
String uiNoticeText = "";
unsigned long uiNoticeUntil = 0;
RTC_DATA_ATTR bool useAmPmFormat = false; 
String myName = ""; 
String myTeam = "ALPHA"; 

RTC_DATA_ATTR PowerMode currentPowerMode = NORMAL_MODE;
int mainMenuItem = 0;
// Main menu order. Items are looked up by id, so the order can change
// without touching the button code.
enum MainMenuId { MI_MAP, MI_POLITICAL, MI_COMPASS, MI_TRIP, MI_RADIO, MI_PEOPLE, MI_SAFE, MI_RESCUE, MI_MED, MI_CLOCK, MI_BOOKS, MI_TEAM, MI_POWER, MI_PHONE, MI_LANG, MI_UTC };
const MainMenuId MAIN_MENU[] = { MI_MAP, MI_POLITICAL, MI_COMPASS, MI_TRIP, MI_RADIO, MI_PEOPLE, MI_SAFE, MI_RESCUE, MI_MED, MI_CLOCK, MI_BOOKS, MI_TEAM, MI_POWER, MI_PHONE, MI_LANG, MI_UTC };
const int MAIN_MENU_COUNT = sizeof(MAIN_MENU) / sizeof(MAIN_MENU[0]); 
int menuSelection = 0; 
int tempLangSelection = 0; 
int tempTimeSelection = 2; 

const int LANG_COUNT = 11;
const char* langNames[11] = { "Romana", "English", "Espanol", "Francais", "Deutsch", "Italiano", "Portugues", "Polski", "Nederlands", "Turkce", "Zhongwen" };
const char* tr_map[11] = { "HARTA TACTICA", "TACTICAL MAP", "MAPA TACTICO", "CARTE TACTIQUE", "TAKTIK-KARTE", "MAPPA TATTICA", "MAPA TATICO", "MAPA TAKTYCZNA", "KAART", "HARITA", "ZHAN SHU DI TU" };
const char* tr_clock[11] = { "CEAS & SENZORI", "CLOCK & SENSORS", "RELOJ Y SENS.", "HORLOGE & CAPT.", "UHR & SENSOREN", "OROLOGIO & SENS.", "RELOGIO & SENS.", "ZEGAR & CZUJNIKI", "KLOK & SENS.", "SAAT & SENS.", "SHIZHONG & SENS" };
const char* tr_radio[11] = { "MESAGERIE", "MESSENGER", "MENSAJERO", "MESSAGERIE", "NACHRICHTEN", "MESSAGGERIA", "MENSAGEIRO", "KOMUNIKATOR", "MESSENGER", "MESAJLASMA", "TONG XIN" };
const char* tr_team[11] = { "ECHIPA", "TEAM", "EQUIPO", "EQUIPE", "TEAM", "SQUADRA", "EQUIPE", "DRUZYNA", "TEAM", "TAKIM", "TUAN DUI" };
const char* tr_power[11] = { "MOD SISTEM", "SYSTEM MODE", "SISTEMA", "SYSTEME", "SYSTEM", "SISTEMA", "SISTEMA", "SYSTEM", "SYSTEEM", "SISTEM", "XI TONG" };
const char* tr_compass[11] = { "BUSOLA","COMPASS","BRUJULA","BOUSSOLE","KOMPASS","BUSSOLA","BUSSOLA","KOMPAS","KOMPAS","PUSULA","COMPASS" };
const char* tr_people[11] = { "OAMENI", "PEOPLE", "GENTE", "CONTACTS", "LEUTE", "PERSONE", "PESSOAS", "LUDZIE", "MENSEN", "KISILER", "REN" };
const char* tr_safe[11] = { "SIGURANTA", "SAFETY TIMER", "SEGURIDAD", "SECURITE", "SICHERHEIT", "SICUREZZA", "SEGURANCA", "ALARM CZASOWY", "VEILIGHEID", "GUVENLIK", "AN QUAN" };
const char* tr_med[11] = { "FISA MEDICALA", "MEDICAL CARD", "FICHA MEDICA", "FICHE MEDICALE", "NOTFALLKARTE", "SCHEDA MEDICA", "FICHA MEDICA", "KARTA MEDYCZNA", "MEDISCHE KAART", "SAGLIK KARTI", "YI LIAO KA" };
const char* tr_phone[11] = { "TELEFON", "PHONE", "TELEFONO", "TELEPHONE", "TELEFON", "TELEFONO", "TELEFONE", "TELEFON", "TELEFOON", "TELEFON", "SHOU JI" };
const char* tr_pair_code[11] = { "COD ASOCIERE", "PAIRING CODE", "CODIGO VINCULO", "CODE APPAIRAGE", "KOPPLUNGSCODE", "CODICE ABBIN.", "CODIGO PAREAR", "KOD PAROWANIA", "KOPPELCODE", "ESLESME KODU", "PEI DUI MA" };
const char* tr_forget_phone[11] = { "UITA TELEFONUL", "FORGET PHONE", "OLVIDAR TELEFONO", "OUBLIER TELEPHONE", "HANDY VERGESSEN", "DIMENTICA TEL.", "ESQUECER TEL.", "ZAPOMNIJ TELEFON", "VERGEET TELEFOON", "TELEFONU UNUT", "WANG JI SHOU JI" };
const char* tr_paired[11] = { "ASOCIAT", "PAIRED", "VINCULADO", "APPAIRE", "GEKOPPELT", "ABBINATO", "PAREADO", "SPAROWANO", "GEKOPPELD", "ESLESTI", "YI PEI DUI" };
const char* tr_pair_failed[11] = { "ASOCIERE ESUATA", "PAIRING FAILED", "VINCULO FALLIDO", "ECHEC APPAIRAGE", "KOPPLUNG FEHLER", "ABBIN. FALLITO", "FALHA AO PAREAR", "BLAD PAROWANIA", "KOPPELEN MISLUKT", "ESLESME HATASI", "PEI DUI SHI BAI" };
const char* tr_enter_code[11] = { "SCRIE CODUL PE TELEFON", "TYPE THIS ON THE PHONE", "ESCRIBELO EN EL TEL.", "SAISIR SUR LE TEL.", "AM HANDY EINGEBEN", "SCRIVILO SUL TEL.", "DIGITE NO TELEFONE", "WPISZ NA TELEFONIE", "TYP DIT OP DE TEL.", "TELEFONA YAZIN", "ZAI SHOU JI SHU RU" };
const char* tr_confirm_b[11] = { "B: CONFIRMA", "B: CONFIRM", "B: CONFIRMAR", "B: CONFIRMER", "B: BESTAETIGEN", "B: CONFERMA", "B: CONFIRMAR", "B: POTWIERDZ", "B: BEVESTIG", "B: ONAYLA", "B: QUE REN" };
const char* tr_no_phone[11] = { "NICIUN TELEFON ASOCIAT", "NO PHONE PAIRED", "SIN TELEFONO", "AUCUN TELEPHONE", "KEIN HANDY GEKOPPELT", "NESSUN TELEFONO", "NENHUM TELEFONE", "BRAK TELEFONU", "GEEN TELEFOON", "TELEFON YOK", "WEI PEI DUI" };
const char* tr_open_link[11] = { "FARA COD: ORICE TELEFON", "NO CODE: ANY PHONE", "SIN CODIGO: CUALQUIERA", "SANS CODE: TOUT TEL.", "OHNE CODE: JEDES HANDY", "SENZA CODICE: TUTTI", "SEM CODIGO: QUALQUER", "BEZ KODU: KAZDY", "ZONDER CODE: ELKE", "KODSUZ: HER TELEFON", "WU MA: REN HE SHOU JI" };
const char* tr_sos_sending[11] = { "TRANSMITE", "BROADCASTING", "TRANSMITIENDO", "EMISSION", "SENDET", "IN TRASMISSIONE", "TRANSMITINDO", "NADAWANIE", "UITZENDEN", "YAYINLANIYOR", "FA SONG ZHONG" };
const char* tr_sos_round[11] = { "RUNDA", "ROUND", "RONDA", "TOUR", "RUNDE", "GIRO", "RONDA", "RUNDA", "RONDE", "TUR", "LUN" };
const char* tr_sos_next[11] = { "URMATORUL APEL IN", "NEXT CALL IN", "PROXIMA LLAMADA EN", "PROCHAIN APPEL DANS", "NAECHSTER RUF IN", "PROSSIMA CHIAMATA TRA", "PROXIMA CHAMADA EM", "NASTEPNE WEZWANIE ZA", "VOLGENDE OPROEP OVER", "SONRAKI CAGRI", "XIA CI HU JIAO" };
const char* tr_sos_stop[11] = { "ORICE BUTON: OPRESTE", "ANY BUTTON: STOP", "CUALQUIER BOTON: PARAR", "TOUT BOUTON: ARRET", "BELIEBIGE TASTE: STOPP", "QUALSIASI TASTO: STOP", "QUALQUER BOTAO: PARAR", "DOWOLNY PRZYCISK: STOP", "ELKE KNOP: STOP", "HERHANGI TUS: DUR", "REN YI JIAN: TING ZHI" };
const char* tr_no_fix[11] = { "FARA POZITIE GPS", "NO GPS POSITION", "SIN POSICION GPS", "PAS DE POSITION GPS", "KEINE GPS-POSITION", "NESSUNA POSIZIONE GPS", "SEM POSICAO GPS", "BRAK POZYCJI GPS", "GEEN GPS-POSITIE", "GPS KONUMU YOK", "WU GPS WEI ZHI" };
const char* tr_sleeping[11] = { "IN REPAUS", "SLEEPING", "EN REPOSO", "EN VEILLE", "SCHLAEFT", "IN RIPOSO", "EM REPOUSO", "USPIONY", "SLAAPT", "UYKUDA", "XIU MIAN" };
const char* tr_wake_boot[11] = { "APASA BOOT CA SA-L PORNESTI", "PRESS BOOT TO WAKE IT", "PULSA BOOT PARA DESPERTAR", "APPUYEZ BOOT POUR REVEILLER", "BOOT DRUECKEN ZUM WECKEN", "PREMI BOOT PER SVEGLIARE", "PRIMA BOOT PARA ACORDAR", "WCISNIJ BOOT, ABY WYBUDZIC", "DRUK BOOT OM TE WEKKEN", "UYANDIRMAK ICIN BOOT", "AN BOOT HUAN XING" };
const char* tr_wake_move[11] = { "sau tine un buton / misca-l: max 8 min", "or hold a button / move it: up to 8 min", "o manten un boton / muevelo: hasta 8 min", "ou maintenez un bouton / bougez: 8 min max", "oder Taste halten / bewegen: bis 8 Min", "o tieni un tasto / muovilo: fino a 8 min", "ou segure um botao / mova: ate 8 min", "lub przytrzymaj przycisk / rusz: do 8 min", "of houd een knop / beweeg: tot 8 min", "veya tusu tut / hareket et: 8 dk'ya kadar", "huo an zhu an jian / yi dong: 8 fen zhong" };
const char* tr_lang[11] = {"LIMBA", "LANGUAGE", "IDIOMA", "LANGUE", "SPRACHE", "LINGUA", "IDIOMA", "JEZYK", "TAAL", "DIL", "YU YAN" };
const char* tr_gps[11] = { "LIPSA SEMNAL GPS", "NO GPS SIGNAL", "SIN SENAL GPS", "PAS DE SIGNAL GPS", "KEIN GPS-SIGNAL", "NESSUN SEGNALE GPS", "SEM SINAL GPS", "BRAK SYGNALU GPS", "GEEN GPS-SIGNAAL", "GPS SINYALI YOK", "WU GPS XIN HAO" };
const char* tr_sel_region[11] = { "SELECTEAZA REGIUNEA:", "SELECT REGION:", "SELECCIONE REGION:", "CHOISIR REGION:", "REGION WAEHLEN:", "SELEZIONA REGIONE:", "SELECIONAR REGIAO:", "WYBIERZ REGION:", "KIES REGIO:", "BOLGE SECIN:", "XUAN ZE QU YU:" };
const char* tr_set_username[11] = { "SETATI USERNAME", "SET USERNAME", "ASIGNAR USERNAME", "DEFINIR USERNAME", "USERNAME EINGEBEN", "IMPOSTA USERNAME", "DEFINIR USERNAME", "USTAW USERNAME", "STEL USERNAME IN", "USERNAME AYARLA", "SHE ZHI YONG HU" };
const char* tr_use_phone_only[11] = { "FOLOSESTE TELEFONUL", "USE YOUR PHONE", "USA TU TELEFONO", "UTILISEZ TELEPHONE", "NUTZE DEIN HANDY", "USA IL TELEFONO", "USE O TELEFONE", "UZYJ TELEFONU", "GEBRUIK TELEFOON", "TELEFONU KULLAN", "SHI YONG SHOU JI" };
const char* tr_or_serial[11] = { "SAU WEB SERIAL", "OR WEB SERIAL", "O WEB SERIAL", "OU WEB SERIAL", "ODER WEB SERIAL", "O WEB SERIAL", "OU WEB SERIAL", "LUB WEB SERIAL", "OF WEB SERIAL", "VEYA WEB SERIAL", "HUO WEB SERIAL" };
const char* tr_set_utc[11] = { "SETATI FUS ORAR", "SET UTC OFFSET", "AJUSTAR UTC", "REGLER UTC", "UTC OFFSET EINGEBEN", "IMPOSTA UTC", "AJUSTAR UTC", "USTAW UTC", "STEL UTC IN", "UTC AYARLA", "SHE ZHI UTC" };
const char* tr_utc_hint[11] = { "A: - | C: + | B: SAVE", "A: - | C: + | B: SAVE", "A: - | C: + | B: GUARDA", "A: - | C: + | B: SAUVER", "A:- | C:+ | B:SPEICHERN", "A: - | C: + | B: SALVA", "A: - | C: + | B: SALVAR", "A: - | C: + | B: ZAPISZ", "A: - | C: + | B: BEWAAR", "A: - | C: + | B: KAYDET", "A: - | C: + | B: BAO CUN" };
const char* tr_welcome[11] = { "BUN VENIT", "WELCOME", "BIENVENIDO", "BIENVENUE", "WILLKOMMEN", "BENVENUTO", "BEM-VINDO", "WITAJ", "WELKOM", "HOSGELDINIZ", "HUAN YING" };
const char* tr_lang_hint1[11] = { "A: SUS/INAPOI | C: JOS", "A: UP/BACK | C: DOWN", "A: ATRAS | C: BAJAR", "A: RETOUR | C: DEFILER", "A: ZURUCK | C: SCROLL", "A: INDIETRO | C: SCORRI", "A: VOLTAR | C: ROLAR", "A: WSTECZ | C: W DOL", "A: TERUG | C: OMLAAG", "A: GERI | C: ASAGI", "A: SHANG | C: XIA" };
const char* tr_lang_hint2[11] = { "B: SELECTIE", "B: SELECT", "B: ELEGIR", "B: CHOISIR", "B: AUSWAHL", "B: SELEZIONA", "B: SELECIONAR", "B: WYBRAC", "B: KIEZEN", "B: SECMEK", "B: XUAN ZE" };
const char* tr_compose[11] = { "COMPUNE", "COMPOSE", "REDACTAR", "COMPOSER", "VERFASSEN", "COMPONI", "COMPOR", "UTWORZ", "OPSTELLEN", "YAZ", "BIAN XIE" };
const char* tr_team_name[11] = { "NUME ECHIPA", "TEAM NAME", "NOMBRE EQUIPO", "NOM EQUIPE", "TEAMNAME", "NOME SQUADRA", "NOME EQUIPE", "NAZWA DRUZYNY", "TEAMNAAM", "TAKIM ADI", "TUAN DUI MING" };
const char* tr_team_dash[11] = { "RADAR ECHIPA", "TEAM RADAR", "RADAR EQUIPO", "RADAR EQUIPE", "TEAM RADAR", "RADAR SQUADRA", "RADAR EQUIPE", "RADAR DRUZYNY", "TEAM RADAR", "TAKIM RADARI", "TUAN DUI LEI DA" };
const char* tr_change_name[11] = { "B: SCHIMBA | A: INAPOI", "B: CHANGE | A: BACK", "B: CAMBIAR | A: ATRAS", "B: CHANGER | A: RETOUR", "B: ANDERN | A: ZURUCK", "B: CAMBIA | A: INDIETRO", "B: MUDAR | A: VOLTAR", "B: ZMIEN | A: WSTECZ", "B: WIJZIGEN | A: TERUG", "B: DEGISTIR | A: GERI", "B: GENG GAI | A: FAN HUI" };
const char* tr_no_team[11] = { "FARA DATE ECHIPA", "NO TEAM DATA", "SIN DATOS EQUIPO", "AUCUNE DONNEE", "KEINE TEAMDATEN", "NESSUN DATO", "SEM DADOS EQUIPE", "BRAK DANYCH", "GEEN TEAMDATA", "TAKIM VERISI YOK", "WU TUAN DUI SHU JU" };
const char* tr_secure_rx[11] = { "SECURE", "SECURE", "SEGURO", "SECURISE", "SICHER", "SICURO", "SEGURO", "BEZPIECZNY", "VEILIG", "GUVENLI", "AN QUAN" };
const char* tr_public_rx[11] = { "PUBLIC", "PUBLIC", "PUBLICO", "PUBLIC", "OFFENTLICH", "PUBBLICO", "PUBLICO", "PUBLICZNY", "OPENBAAR", "GENEL", "GONG KAI" };
const char* tr_no_msg[11] = { "NICIUN MESAJ", "NO MESSAGES YET", "SIN MENSAJES", "AUCUN MESSAGE", "KEINE NACHRICHTEN", "NESSUN MESSAGGIO", "SEM MENSAGENS", "BRAK WIADOMOSCI", "GEEN BERICHTEN", "MESAJ YOK", "ZAN WU XIAO XI" };
const char* tr_mode_sec[11] = { "C: PRIVAT", "C: SECURE", "C: SEGURO", "C: PRIVE", "C: PRIVAT", "C: PRIVATO", "C: PRIVADO", "C: TAJNE", "C: PRIVE", "C: GIZLI", "C: SI MI" };
const char* tr_mode_pub[11] = { "C: PUBLIC", "C: PUBLIC", "C: PUBLICO", "C: PUBLIC", "C: OFFENTLICH", "C: PUBBLICO", "C: PUBLICO", "C: PUBLICZNY", "C: OPENBAAR", "C: GENEL", "C: GONG KAI" };
const char* tr_write[11] = { "B: SCRIE", "B: WRITE", "B: ESCRIBIR", "B: ECRIRE", "B: SCHREIBEN", "B: SCRIVI", "B: ESCREVER", "B: PISZ", "B: SCHRIJF", "B: YAZ", "B: XIE XIAO XI" };
const char* tr_sensors_title[11] = { "SENZORI", "SENSORS", "SENSORES", "CAPTEURS", "SENSOREN", "SENSORI", "SENSORES", "CZUJNIKI", "SENSOREN", "SENSORLER", "CHUAN GAN QI" };
const char* tr_route_start[11] = { "TRASEU INCEPUT", "ROUTE STARTED", "RUTA INICIADA", "ROUTE DEMARREE", "ROUTE GESTARTET", "PERCORSO INIZIATO", "ROTA INICIADA", "TRASA ROZPOCZETA", "ROUTE GESTART", "ROTA BASLADI", "LU XIAN KAI SHI" };
const char* tr_route_stop[11] = { "TRASEU OPRIT", "ROUTE STOPPED", "RUTA DETENIDA", "ROUTE ARRETEE", "ROUTE GESTOPPT", "PERCORSO FERMATO", "ROTA PARADA", "TRASA ZATRZYMANA", "ROUTE GESTOPT", "ROTA DURDURULDU", "LU XIAN TING ZHI" };
const char* tr_rebooting[11] = { "REPORNIRE...", "REBOOTING...", "REINICIANDO...", "REDEMARRAGE...", "NEUSTART...", "RIAVVIO...", "REINICIANDO...", "PONOWNE URUCH...", "HERSTARTEN...", "YENIDEN BASLIYOR...", "CHONG QI ZHONG..." };
const char* tr_batt_low[11] = { "BATERIE SCAZUTA", "LOW BATTERY", "BATERIA BAJA", "BATTERIE FAIBLE", "AKKU SCHWACH", "BATTERIA BASSA", "BATERIA FRACA", "NISKI POZIOM BATERII", "BATTERIJ BIJNA LEEG", "PIL AZ", "DIAN LIANG DI" };
const char* tr_saving[11] = { "SE SALVEAZA...", "SAVING...", "GUARDANDO...", "SAUVEGARDE...", "SPEICHERN...", "SALVATAGGIO...", "SALVANDO...", "ZAPISYWANIE...", "OPSLAAN...", "KAYDEDILIYOR...", "BAO CUN ZHONG..." };
const char* tr_standby[11] = { "STANDBY", "STANDBY", "EN ESPERA", "VEILLE", "STANDBY", "STANDBY", "EM ESPERA", "CZUWANIE", "STANDBY", "BEKLEME", "DAI JI" };
const char* tr_books[11] = { "CARTI", "BOOKS", "LIBROS", "LIVRES", "BUECHER", "LIBRI", "LIVROS", "KSIAZKI", "BOEKEN", "KITAPLAR", "SHU JI" };
const char* tr_no_books[11] = { "NICIO CARTE", "NO BOOKS YET", "SIN LIBROS", "AUCUN LIVRE", "KEINE BUECHER", "NESSUN LIBRO", "SEM LIVROS", "BRAK KSIAZEK", "GEEN BOEKEN", "KITAP YOK", "MEI YOU SHU" };
const char* tr_add_books[11] = { "Adauga carti din aplicatie", "Add books from the phone app", "Anade libros desde la app", "Ajoutez-en depuis l'appli", "Buecher per App hinzufuegen", "Aggiungi libri dall'app", "Adicione livros pela app", "Dodaj ksiazki z aplikacji", "Voeg boeken toe via de app", "Uygulamadan kitap ekleyin", "Yong shou ji tian jia shu" };
const char* tr_use_phone[11] = { "Tel. Keyboard Activ", "Phone keyboard active", "Teclado tel. activo", "Clavier tel. actif", "Handy-Tastatur aktiv", "Tastiera tel. attiva", "Teclado tel. ativo", "Klawiatura tel. akt.", "Telefoon toetsenbord", "Telefon klavyesi aktif", "Shou ji jian pan" };

const char* tr_calib_title[11] = { "CALIBRARE BUSOLA", "COMPASS CALIB", "CALIBRAR BRUJULA", "CALIBRER BOUSSOLE", "KOMPASS KALIB", "CALIBRA BUSSOLA", "CALIBRAR BUSSOLA", "KALIBRACJA KOMPASU", "KOMPAS KALIB.", "PUSULA KALIB.", "ZHI NAN ZHEN XIAO ZHUN" };
const char* tr_calib_msg[11] = { "ROTITI APARATUL 360", "SPIN DEVICE 360", "GIRE EL DISP. 360", "TOURNEZ A 360", "UM 360 GRAD DREHEN", "RUOTA DI 360 GRADI", "GIRE O DISP. 360", "OBROC O 360", "DRAAI 360 GRADEN", "360 DERECE DONDUR", "XUAN ZHUAN 360" };
const char* tr_calib_ok[11] = { "CALIBRAT! APASA B", "CALIBRATED! PRESS B", "LISTO! PULSE B", "TERMINE! PRESSEZ B", "FERTIG! DRUCKE B", "PRONTO! PREMI B", "PRONTO! APERTE B", "GOTOWE! WCISNIJ B", "KLAAR! DRUK B", "HAZIR! B BASIN", "XIAO ZHUN WAN CHENG! AN B" };

const char* tr_prompt_name[11] = { "Utilizator:", "User:", "Usuario:", "Utilisateur:", "Benutzer:", "Utente:", "Usuario:", "Uzytkownik:", "Gebruiker:", "Kullanici:", "Yonghu:" };
const char* tr_prompt_time[11] = { "UTC (+2/-5):", "UTC (+2/-5):", "UTC (+2/-5):", "UTC (+2/-5):", "UTC (+2/-5):", "UTC (+2/-5):", "UTC (+2/-5):", "UTC (+2/-5):", "UTC (+2/-5):", "UTC (+2/-5):", "UTC (+2/-5):" };
const char* tr_prompt_msg[11] = { "Mesaj:", "Message:", "Mensaje:", "Message:", "Nachricht:", "Messaggio:", "Mensagem:", "Wiadomosc:", "Bericht:", "Mesaj:", "Xiao xi:" };
const char* tr_prompt_team[11] = { "Echipa:", "Team:", "Equipo:", "Equipe:", "Team:", "Squadra:", "Equipe:", "Druzyna:", "Team:", "Takim:", "Tuan dui:" };

String msgDraft = "";
String teamDraft = "";

String loraHistory[MAX_LORA_MSGS];
int loraMsgCount = 0;
// Messages that came in while another page was open: the header shows an
// envelope until the messenger page is opened.
uint8_t unreadMsgs = 0;
bool loraListening = false;

bool promptNeedsResend = false;
bool introMode = false;
unsigned long phoneConnectedTime = 0;

BLEServer *pServer = NULL;
BLECharacteristic * pTxCharacteristic;
bool deviceConnected = false;
bool oldDeviceConnected = false;
// Cate legaturi s-au rupt de la pornire. Apare in diagnostic.
volatile uint32_t bleDisconnects = 0;

// Static buffer, not an Arduino String: assigning a String mallocs, and malloc
// with interrupts disabled can hang or crash on ESP32, so the critical section
// does only a memcpy. 256 because a base64 file chunk with prefix reaches 233
// bytes; a buffer shorter than the longest command truncates it silently.
#define BLE_RX_BUF_SIZE 256
// A few slots, not one. With a single slot, a second write that landed before
// loop() picked up the first simply replaced it: two quick taps lost one, and
// any two commands sent back to back depended on luck. Four lines of 256
// bytes is 1 KB, and loop() drains them every pass.
#define BLE_RX_SLOTS 4
volatile char bleRxQueue[BLE_RX_SLOTS][BLE_RX_BUF_SIZE];
volatile uint8_t bleRxHead = 0, bleRxTail = 0, bleRxCount = 0;
volatile uint32_t bleRxDropped = 0;
portMUX_TYPE bleMux = portMUX_INITIALIZER_UNLOCKED;

RTC_DATA_ATTR GeoPoint breadcrumbs[MAX_BREADCRUMBS];     
RTC_DATA_ATTR int breadcrumbIdx = 0;

SPIClass SDSPI(HSPI); 
GxIO_Class io(SDSPI, EDP_CS, EDP_DC, EDP_RSET);
GxEPD_Class display(io, EDP_RSET, EDP_BUSY);
U8G2_FOR_ADAFRUIT_GFX u8g2Fonts;

Adafruit_SHT4x sht40 = Adafruit_SHT4x();
Adafruit_LSM6DSOX imu; 
Adafruit_LIS3MDL mag;
SFE_UBLOX_GNSS myGNSS; 
ModulinoButtons mButtons; 
SX1262 radio = new Module(RADIO_CS, RADIO_DIO1, RADIO_RST, RADIO_BUSY);

float batVoltage = 0.0;
RTC_DATA_ATTR double lastLat = 0, lastLon = 0; 
RTC_DATA_ATTR float lastAlt = 0;
RTC_DATA_ATTR byte lastSIV = 0;
float gnssVerticalError = -1;
uint16_t gnssPdop = 0;
uint8_t gnssFixType = 0;
RTC_DATA_ATTR float lastAccuracy = 0.0; 
bool hasGpsFix = false;
float courseError = 360;
void compassLoad();
void compassService();
void renderCompass();
void compassButtons(bool a, bool b, bool c);
volatile uint32_t lastGnssSampleMs = 0;
bool liveGnssFix() {
    const uint32_t at = lastGnssSampleMs;
    return at && !simActive && hasGpsFix && millis() - at < 30000UL;
}
bool gpsCourseValid() {
    return liveGnssFix() && millis() - lastGnssSampleMs < 12000UL && currentSpeed >= 2.5f
        && courseError > 0 && courseError <= 25 && isfinite(currentHeading);
}

void initBLE();
void checkSerialInput();
void handleButtons();
void evaluateSleep();
void checkBLEInput();
void sendTelemetryBLE();

// SD card, as seen from the phone (glyph_files.ino)
void sendSDListing();
void startFileTransfer(const String &rawName);
void abortFileTransfer(const char *reason);
void serviceFileTransfer();
bool fileTransferBusy();
void startUpload(const String &arg);
void uploadChunk(const String &b64);
void finishUpload();
void abortUpload(const char *reason);
bool uploadBusy();
void startWifiOta(const String &arg);
void startWifiOta2(const String &arg);
void wifiOtaNetwork(const String &arg);
int  bleUploadChunkBytes();
void serviceWifiOta();
void abortWifiOta(const char *reason);
bool wifiOtaBusy();
bool showWifiOtaScreen();
bool wifiOtaInput(bool pressed);
void reportWifiOta();
bool otaPartitionAvailable();
uint32_t otaPartitionBytes();
void reportDiagnostics();
void updateUI();
void sendInputPrompt(String msg);
void logGPS(double lat, double lon, float alt);
void pingActivity();
void logLoraMessage(String msg, bool secure);
void checkSDHotplug();
void logSystemData(String type);
void buttonTask(void * pvParameters);
void sensorTask(void * pvParameters);
int getBatteryPercent();
void sampleBattery();
bool batteryLow();
bool batteryCharging();
int percentForVoltage(float v);
float batteryTrustedVoltage();
extern bool batCharging;
void checkBatteryCutoff();
void stopRecordingSafely();
// Books (glyph_books.ino) and route helpers (sd_kml.ino), used before their files.
void renderBookList();
void renderReader();
void openBookList();
void scanBooks();
bool handleBookButtons(bool pA, bool pB, bool pC);
void forgetBookmark(const String &name);
bool routeProgress(double lat, double lon, double &offKm, double &leftKm);
int routeNearestIndex(double lat, double lon, double &distKm);
void forgetTerrain(bool removeFile);
bool sdMapBounds(double &south, double &west, double &north, double &east);
bool drawTerrain(double centerLat, double centerLon, double scale, double cosLat,
                 int cx, int cy, int w, int h, bool roads);
void drawKMLOverlay(double centerLat, double centerLon, float scale,
                    float cosLat, int cx, int cy, int walkedTo, int w, int h);
void loadKMLCache();
bool routeFlashReady();
bool isMemRoute(const String &overlay);
String routeDisplayName(String overlay);
String healthBadge();
bool inSetupPage();
double calculateDistance(double lat1, double lon1, double lat2, double lon2);
void enterDeepSleep8Min(bool showUI);
bool usbHostPresent();
void cancelSosBroadcast(bool byUser);
void acquireSD();
void getAESKey(byte* key);
void applyRadioProfile();
int beginRadio(float freq);
void applyPowerMode(PowerMode mode);
void upsertTeammate(const String &name, double lat, double lon);
GlyphMessage parseTeamPlain(const uint8_t *in, size_t len);
size_t buildTeamPlain(uint8_t *out, size_t cap, uint8_t type, uint32_t counter,
                      const String &body, double lat, double lon);
extern uint32_t txCounter;
uint32_t nextTxCounter();

// The mesh (glyph_mt.ino) and the team on it (glyph_mesh.ino)
void radioListen();
String fitMessage(const String &s);
void mtBegin();
bool mtActive();
bool mtWork();
void mtPoll();
void serviceMt();
bool mtSendText(String text, String ref = "");
int  mtSendSos(const String &text, int target, bool newRound);
MtTx *mtQueueTeam(uint8_t type, const String &body, bool withPosition, uint8_t hops);
void mtTeamAcked(uint32_t counter);
uint8_t mtReplyHops(const MtHeader &h);
String mtScreenText(const String &s);
void showIncoming(const String &body, bool sos, bool fromTeam);
void mtSendMissed();
String mtStatusLine();
int  mtDutyPercent();
void mtSendNodes();
bool mtPhoneText(const String &cmd);
void mtSetShare(bool on);
void mtSendShareState();
void mtSetNet(bool on);
bool medicalFilled();
bool handleMedicalCommand(const String &cmd);
void renderMedical();
void groupBegin();
bool groupOn();
bool groupMode();
String groupName();
int  chatMode();
void setChatMode(int mode);
void sendChatMode();
bool handleGroupCommand(const String &cmd);
uint8_t mtPublicHash();
void mtIntroduceToGroup();
void safetyBegin();
bool safetyOn();
bool serviceSafety();
void safetyBatteryLow();
bool handleSafetyCommand(const String &cmd);
String safetyMenuState();
void renderSafety();
void handleSafetyButtons(bool pA, bool pB, bool pC);
int  peopleCount();
void renderPeople();
void handlePeopleButtons(bool pA, bool pB, bool pC);
String draftToName();
extern String draftTo;
void editorReset();
void editorUndoPress(String &draft);
void renderTextEditor(const char *title, const String &draft, const char *saveLabel);
extern bool mtAttention;
void teamReceived(const GlyphMessage &msg, const MtHeader &h, float snr, float rssi);
void sendRangePing();
void logRangeSample(const String &peer, float rssi, float snr, double peerLat, double peerLon);
bool takeCounter(const String &sender, uint32_t counter);
void serviceSosBroadcast();
void startSosBroadcast();
bool sosActive();
bool sosArmed();
int  sosRounds();
void stopSosCompletely();
void pushLoraHistory(String screenMsg);
long sosSecondsToNext();
// The watch's link and protocol (ble_phone.ino, glyph_watch.ino).
bool watchLinkReady();
void notifyWatch(const String &line);
void watchHears(const String &msg);
void watchHeard(bool sos, const String &body);
void serviceWatch();
bool takeWatchLine(char *out, size_t size);
bool routeStatus(char *out, size_t size);
void clearActiveRoute();
File openMemRoute();
void dropBleLinks();
void bleStackReleased();
double calculateBearing(double lat1, double lon1, double lat2, double lon2);
String watchHistoryLine(const String &entry);
void watchReaderPage();
bool readerPageText(String &title, int &percent, String &text);
void openBookFromWatch(int i);
void scanBooks();
String bookDisplayName(const String &file);
bool processVirtualCommand(String cmd);
void setTeamName(String name);
void invalidateTeamKey();
void setGpsPosition(double lat, double lon, float alt);
void getGpsPosition(double &lat, double &lon, float &alt);
void getGpsPosition(double &lat, double &lon);
void getLocalDateTime(int &year, int &month, int &day, int &hour, int &minute, int &second);
String formatLocalTime();
String formatLocalDateFile();
String formatLocalTimeSec();

void setup() {
    Serial.begin(115200); 
    Serial.println("\n[GLYPH OS] Boot initialization...");
    WiFi.mode(WIFI_OFF);    
    
    inDeepSleepMode = false;

    i2cMutex = xSemaphoreCreateMutex();

    pinMode(EDP_CS, OUTPUT); digitalWrite(EDP_CS, HIGH);
    pinMode(SDCARD_CS, OUTPUT); digitalWrite(SDCARD_CS, HIGH);
    pinMode(RADIO_CS, OUTPUT); digitalWrite(RADIO_CS, HIGH);
    pinMode(RADIO_POW_PIN, OUTPUT); digitalWrite(RADIO_POW_PIN, HIGH); 
    pinMode(RADIO_DIO1, INPUT); 
    
    Wire.setPins(I2C_SDA, I2C_SCL); 
    Wire.begin(); 
    Wire.setClock(400000);
    for (byte i = 8; i < 120; i++) {
        Wire.beginTransmission(i);
        if (Wire.endTransmission() == 0) {
            qwiic_ok = true;
            break;
        }
    }

    prefs.begin("glyph_os", false); 
    const uint8_t idleMode=prefs.getUChar("medMode",prefs.getBool("medIdle",false)?1:0);
    standbyMedical=idleMode==1 || idleMode==2;
    standbyGps=idleMode==2;
    tripBegin();
    autoReserve = prefs.getBool("reserve",false);
    climateLog = prefs.getBool("climate",false);
    showLastFix = prefs.getBool("lastFix",false);
    mtBegin();              // reads its settings, so after prefs.begin()
    groupBegin();
    safetyBegin();
    compassLoad();

    if (qwiic_ok) {
        // The buttons: the GLYPH carrier board's PCF8574, or the Modulino.
        Wire.beginTransmission(PCF_BUTTONS_ADDR);
        pcfButtons = (Wire.endTransmission() == 0);
        if (pcfButtons) {
            Wire.beginTransmission(PCF_BUTTONS_ADDR);
            Wire.write(0xFF);                // every port an input, pulled up
            Wire.endTransmission();
        } else {
            Modulino.begin();
            mButtons.begin();
        }
        buttons_ok = true;
        
        sht_ok = sht40.begin(); 
        if(sht_ok) {
            sht40.setPrecision(SHT4X_HIGH_PRECISION);
            sht40.setHeater(SHT4X_NO_HEATER);
        }
        
        mag_ok = mag.begin_I2C(0x1C) || mag.begin_I2C(0x1E);
        if (mag_ok) {
            mag.setDataRate(LIS3MDL_DATARATE_10_HZ);
            mag.setOperationMode(LIS3MDL_POWERDOWNMODE);
        }
        imu_ok = imu.begin_I2C(0x6A) || imu.begin_I2C(0x6B);
        if (imu_ok) {
            // Only the accelerometer is used (motion and wake). The gyro
            // is off and 26 Hz is plenty to see the device picked up:
            // about half a milliamp less than the 104 Hz default.
            imu.setGyroDataRate(LSM6DS_RATE_SHUTDOWN);
            imu.setAccelDataRate(LSM6DS_RATE_26_HZ);
        }
    } else {
        buttons_ok = false;
        sht_ok = false;
        imu_ok = false;
        mag_ok = false;
    }

    gps_ok = myGNSS.begin();
    if(gps_ok) {
        myGNSS.setI2COutput(COM_TYPE_UBX);
        // autoPVT makes the module push NAV-PVT, so getPVT() does not block.
        myGNSS.setAutoPVT(true);
        // u-blox M8 receiver description, CFG-NAV5 dynModel: the default
        // "portable" model allows car-like accelerations, so at walking speed
        // the filter follows multipath noise and the track zig-zags. The
        // pedestrian model assumes low speed and low acceleration (limits:
        // 30 m/s, 9000 m), which is exactly a hiker, and gives a calmer line
        // and fewer false "moving" points while standing still.
        myGNSS.setDynamicModel(DYN_MODEL_PEDESTRIAN);
    }
    
    SPI.begin(RADIO_SCLK, RADIO_MISO, RADIO_MOSI); 
    SDSPI.begin(SDCARD_SCLK, SDCARD_MISO, SDCARD_MOSI, SDCARD_CS);
    
    display.init(0); 
    display.setRotation(currentScreenRotation); 
    u8g2Fonts.begin(display);
    
    esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
    
    // The battery ran out with the medical card on the glass. Starting up would
    // wipe the card and then die, so nothing but charge starts GLYPH again.
    if (medCardOnScreen && (cause == ESP_SLEEP_WAKEUP_TIMER || cause == ESP_SLEEP_WAKEUP_EXT1)) {
        sampleBattery();
        const float enough = cause == ESP_SLEEP_WAKEUP_EXT1 ? BATTERY_WARN_V : BATTERY_RECOVER_V;
        if (batVoltage > 0.5f && batVoltage < enough) {
            esp_sleep_enable_timer_wakeup((uint64_t)DEEP_SLEEP_INTERVAL_MS * 1000ULL);
            esp_sleep_enable_ext1_wakeup(1ULL << BTN_PIN, ESP_EXT1_WAKEUP_ANY_LOW);
            esp_deep_sleep_start();
        }
    }

    if (cause == ESP_SLEEP_WAKEUP_TIMER) {
        // Shut down for an empty battery, the screen still says so: a timer
        // wake used to check only buttons and motion, so a charger changed
        // nothing and "battery empty" stayed on the glass even at 100%. Once
        // the pack has charge again, put the normal sleep screen back.
        if (battEmptyOnScreen) {
            sampleBattery();
            if (batVoltage >= BATTERY_RECOVER_V) {
                battEmptyOnScreen = false;
                enterDeepSleep8Min(true);   // never returns
            }
        }

        if (currentPowerMode == ECO_MODE && gps_ok && myGNSS.getGnssFixOk()) {
            logGPS((double)myGNSS.getLatitude()/1e7, (double)myGNSS.getLongitude()/1e7, myGNSS.getAltitudeMSL()/1e3);
        }

        if (!quickCheckActivity()) {
            esp_sleep_enable_timer_wakeup(5 * 60 * 1000000ULL);
            esp_sleep_enable_ext1_wakeup(1ULL << BTN_PIN, ESP_EXT1_WAKEUP_ANY_LOW);
            esp_deep_sleep_start(); 
        }
        currentState = PAGE_MENU_MAIN;
    }
    
    if (cause == ESP_SLEEP_WAKEUP_EXT1) {
        currentState = PAGE_MENU_MAIN;
    }
    // Starting up for real from here on: the screen gets redrawn.
    battEmptyOnScreen = false;
    medCardOnScreen = false;
    // Bluetooth only now: a timer wake that finds nothing to do goes back to
    // sleep within seconds, and used to start (and advertise) BLE every time.
    initBLE();
    esp_sleep_enable_ext1_wakeup(1ULL << BTN_PIN, ESP_EXT1_WAKEUP_ANY_LOW);
    
    sampleBattery();
    pingActivity();
    
    String savedVersion = prefs.getString("version", "");
    currentLang = prefs.getInt("lang", 1); 
    currentFreq = prefs.getFloat("freq", 868.0); 
    timeOffset = prefs.getInt("gmt", 2);
    // Minutes east of UTC, saved by firmware 03.10.26.3 and later; whole
    // hours ("gmt") before that.
    {
        int m = prefs.getInt("utcm", timeOffset * 60);
        timeOffset = m / 60;
        timeOffsetMin = m % 60;
    }
    useAmPmFormat = prefs.getBool("ampm", false); 
    tempTimeSelection = timeOffset;
    myName = prefs.getString("name", "");
    myTeam = prefs.getString("team", "ALPHA");
    // The route on the map survives sleep and restarts.
    currentKmlOverlay = prefs.getString("kml", "");

    // A device set up before keeps its settings across a firmware update.
    // The setup screens used to come back after every update, with the
    // language reset to English, because the stored version no longer
    // matched. Only a device never set up goes through them now.
    if (savedVersion.length() > 0 && savedVersion != OS_VERSION && myName.length() > 0) {
        prefs.putString("version", OS_VERSION);
        savedVersion = OS_VERSION;
    } 
    
    // Bluetooth runs in every mode and needs 80 MHz (see applyPowerMode).
    setCpuFrequencyMhz(CPU_MHZ_NORMAL);

    int radioState = beginRadio(currentFreq);
    if (radioState != RADIOLIB_ERR_NONE) {
        Serial.printf("[GLYPH OS] RADIO INIT FAILED, code %d\n", radioState);
    } else {
        radio.standby();
    }

    health.gpsOk     = gps_ok;
    health.imuOk     = imu_ok;
    health.shtOk     = sht_ok;
    health.buttonsOk = buttons_ok;
    checkSDHotplug();
    health.sdOk = sdDetected;

    if (savedVersion != OS_VERSION) { 
        currentLang = 1; 
        tempLangSelection = 1; 
        currentState = PAGE_INIT_LANG; 
    } 
    else if (myName == "") { 
        currentState = PAGE_INIT_NAME; 
        sendInputPrompt(tr_prompt_name[currentLang]); 
    } 
    else {
        if(currentState == PAGE_INIT_LANG || currentState == PAGE_INIT_FREQ || currentState == PAGE_INIT_NAME || currentState == PAGE_INIT_TIME ) {
            currentState = PAGE_MENU_MAIN;
        }
        // No book is open after a restart; the reader would have nothing to show.
        if (currentState == PAGE_READER || currentState == PAGE_BOOK_LIST) currentState = PAGE_MENU_MAIN;
        // REPEATER (3) was a mode before 06.10.26.2; the RTC keeps it over an update.
        if ((int)currentPowerMode >= POWER_MODE_COUNT) currentPowerMode = NORMAL_MODE;
        applyPowerMode(currentPowerMode);
    }

    // Buttons run on their own task so they never queue behind GPS work.
    xTaskCreatePinnedToCore(buttonTask, "BTN_Task", 4096, NULL, 4, &buttonTaskHandle, 0);
    xTaskCreatePinnedToCore(sensorTask, "SENS_Task", 8192, NULL, 1, &sensorTaskHandle, 0);

    updateUI();
}

// A firmware that arrived over Wi-Fi is on trial: until it has run for a while
// with Bluetooth up, any restart (a crash, the reset button) makes the
// bootloader go back to the one before. A broken update then repairs itself,
// with no USB. The core would otherwise approve it before setup() even ran.
extern "C" bool verifyRollbackLater() { return true; }

static void confirmFirmware() {
    static bool done = false;
    if (done || millis() < 20000UL || !pServer) return;
    done = true;
    esp_ota_mark_app_valid_cancel_rollback();
}

void loop() {
    checkSerialInput(); 
    handleButtons(); 
    serviceSosBroadcast();   // advances the SOS broadcast one packet per pass
    evaluateSleep(); 
    checkBLEInput(); 
    sendTelemetryBLE(); 

    serviceFileTransfer();
    serviceWifiOta(); 

    rescueTick();
    mtPoll();
    serviceMt();
    serviceSafety();
    compassService();
    expeditionTick();
    confirmFirmware();

    if (promptNeedsResend && deviceConnected && !introMode) {
        promptNeedsResend = false;
        if (currentState == PAGE_INIT_NAME) notifyPhone(">> " + String(tr_prompt_name[currentLang]));
        else if (currentState == PAGE_INIT_TIME) notifyPhone(">> " + String(tr_prompt_time[currentLang]));
        else if (currentState == PAGE_KEYBOARD) notifyPhone(">> " + String(tr_prompt_msg[currentLang]));
        else if (currentState == PAGE_TEAM_NAME_EDIT) notifyPhone(">> " + String(tr_prompt_team[currentLang]));
    }

    if (millis() - lastSensorCheck > 1000) {
        lastSensorCheck = millis(); 
        
        static unsigned long lastSdCheck = 0;
        if (millis() - lastSdCheck > (sdDetected ? SD_HOTPLUG_CHECK_MS : SD_HOTPLUG_EMPTY_MS)) {
            lastSdCheck = millis(); 
            bool wasSdDetected = sdDetected; 
            checkSDHotplug(); 
            health.sdOk = sdDetected;
            if (wasSdDetected != sdDetected) { 
                requestUIUpdate = true; 
                fullRefreshNeeded = false; 
            } 
        }

        const bool gpsLive = liveGnssFix();
        if (currentState == PAGE_MAP && (mapHadFix != (gpsLive || simActive) ||
            (!gpsLive && !simActive && mapHasLast && millis()-mapDrawnAt >= 60000UL)))
            requestUIUpdate = true;

        if (new_gps_data || simActive) {
            new_gps_data = false;

            double gLat, gLon; float gAlt;
            getGpsPosition(gLat, gLon, gAlt);
            if (gpsLive && lastAccuracy <= GPS_MAX_ACCURACY_M) {
                mapLastLat = gLat; mapLastLon = gLon;
                mapLastAt = lastGnssSampleMs; mapHasLast = true;
            }
            if (gpsLive || simActive) logGPS(gLat, gLon, gAlt);

            // Only pages that show the position redraw when it moves. Every
            // e-paper refresh costs power, and a menu or a book page looked
            // the same before and after.
            if (fabs(gLat - lastRenderedLat) > UI_POSITION_REDRAW_DEG ||
                fabs(gLon - lastRenderedLon) > UI_POSITION_REDRAW_DEG) {
                if (currentState == PAGE_MAP) {
                    // The map only changes when the marker moves on the
                    // glass: at a zoom of kilometres, 11 m is the same pixel
                    // and redrawing it every few steps cost a refresh each.
                    // A slow walk still gets a redraw every minute.
                    double cosL = cos(gLat * PI / 180.0);
                    double dy = (gLat - mapDrawnLat) * mapDrawnScale;
                    double dx = (gLon - mapDrawnLon) * mapDrawnScale * cosL;
                    if (mapDrawnScale <= 0 || dx * dx + dy * dy >= 9.0 ||
                        millis() - mapDrawnAt > 60000UL) {
                        lastRenderedLat = gLat;
                        lastRenderedLon = gLon;
                        requestUIUpdate = true;
                    }
                } else {
                    lastRenderedLat = gLat;
                    lastRenderedLon = gLon;
                    if (currentState == PAGE_CLOCK || currentState == PAGE_MENU_TEAM) requestUIUpdate = true;
                }
            }
        }
        
        if (currentState != STANDBY_MODE && currentState != PAGE_READER && gpsTimeValid) { 
            int currentMin = gpsMinute; 
            if (lastRenderedMinute == -1) {
                lastRenderedMinute = currentMin; 
            } else if (currentMin != lastRenderedMinute) { 
                lastRenderedMinute = currentMin; 
                requestUIUpdate = true; 
            } 
        }
        sampleBattery();
        checkBatteryCutoff();
        fieldTick();
        tripTick();

        static unsigned long lastSosDraw = 0;
        if (sosArmed() && !sosActive() && millis() - lastSosDraw > 15000UL) {
            lastSosDraw = millis();
            requestUIUpdate = true;
            fullRefreshNeeded = false;
        }

        // The e-paper only redraws when asked. Without this, a warning drawn
        // once stays on the glass after the condition clears: the low-battery
        // banner survived a recharge and needed a reset to remove. Any change
        // the user can see has to request a redraw itself.
        static bool lastBattLow  = false;
        static bool lastCharging = false;
        static int  lastBattPct  = -1;
        const bool  nowLow  = batteryLow();
        const bool  nowChg  = batteryCharging();
        const int   nowPct  = batteryShownPercent();
        if (nowLow != lastBattLow || nowChg != lastCharging || nowPct != lastBattPct) {
            lastBattLow  = nowLow;
            lastCharging = nowChg;
            lastBattPct  = nowPct;
            // A book page shows no battery; redrawing it would only flash.
            if (currentState != PAGE_READER) {
                requestUIUpdate = true;
                fullRefreshNeeded = false;
            }
        }

        static unsigned long lastSensorLog = 0;
        if (sdDetected && (millis() - lastSensorLog > TELEMETRY_LOG_INTERVAL_MS)) {
            lastSensorLog = millis(); 
            logSystemData("Auto_Log"); 
        }
    }
    
    if (requestUIUpdate && currentState != STANDBY_MODE) { 
        requestUIUpdate = false; 
        updateUI(); 
    }
    
    vTaskDelay(wifiOtaBusy() ? 1 : 10 / portTICK_PERIOD_MS);
}

// Moved to core_helpers.ino as formatLocalTime(), which also rolls the date.

String chipId() {
    static char id[13] = "";
    if (!id[0]) {
        uint64_t mac = ESP.getEfuseMac();
        for (int i = 0; i < 6; i++) {
            snprintf(id + i * 2, 3, "%02X", (unsigned)((mac >> (8 * i)) & 0xFF));
        }
    }
    return String(id);
}
