/*
 * ============================================================================
 *  MONOLITH-C3 v2.6 // NETHER EDITION (STRICT SEQUENTIAL & ZERO-JUMP BUILD)
 *  Hardware : ESP32-C3 + OLED SSD1306 (128x64 I2C) + 4 Tactile Buttons
 *  Pinout   : SDA=GPIO1, SCL=GPIO0 | UP=5, DOWN=6, LEFT=21, RIGHT=20
 *  Setting  : Arduino IDE -> Tools -> USB CDC On Boot -> Enabled
 * ============================================================================
 */

#include <Wire.h>
#include <WiFi.h>
#include <DNSServer.h>
#include <WebServer.h>
#include <time.h>
#include <sys/time.h>
#include <math.h>
#include <Preferences.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// -------------------- HARDWARE PIN CONFIGURATION ---------------------
#define PIN_SDA       1
#define PIN_SCL       0
#define PIN_BTN_UP    5
#define PIN_BTN_DOWN  6
#define PIN_BTN_LEFT  21
#define PIN_BTN_RIGHT 20

#define SCREEN_W 128
#define SCREEN_H 64

// ============================================================================
//  ALL ENUMS & STRUCTS DECLARED UP FRONT (SAFE FROM IDE AUTO-PROTOTYPES)
// ============================================================================
enum BtnID { BTN_UP = 0, BTN_DOWN = 1, BTN_LEFT = 2, BTN_RIGHT = 3, BTN_COUNT = 4 };

struct ButtonState {
  bool rawLast;
  bool stable;
  bool pressed;
  bool released;
  unsigned long lastChangeMs;
  unsigned long pressStartMs;
  bool holdTriggered;
};

enum AppMode {
  MODE_MENU = 0,
  MODE_CLOCK,
  MODE_MOCHI,
  MODE_WEATHER,
  MODE_COUNTDOWN,
  MODE_STOPWATCH,
  MODE_RADAR,
  MODE_WALLPAPER,
  MODE_PORTAL,
  MODE_TOTAL
};

struct FlipDigit {
  int currentVal;
  int targetVal;
  unsigned long flipStartMs;
  bool flipping;
};

enum MochiMood {
  MOOD_IDLE = 0,
  MOOD_HAPPY,
  MOOD_EXCITED,
  MOOD_LOVE,
  MOOD_SAD,
  MOOD_CRYING,
  MOOD_ANGRY,
  MOOD_FURIOUS,
  MOOD_SLEEPY,
  MOOD_SLEEPING,
  MOOD_SURPRISED,
  MOOD_CONFUSED,
  MOOD_SHY,
  MOOD_COOL,
  MOOD_PLAYFUL,
  MOOD_DIZZY,
  MOOD_HUNGRY,
  MOOD_GLITCH,
  MOOD_COUNT
};

struct MochiParticle {
  float x, y, vx, vy;
  uint8_t type;
  unsigned long bornMs;
  unsigned int lifeMs;
  bool active;
};

struct WeatherData {
  float tempC;
  float feelsC;
  float minC;
  float maxC;
  int humidity;
  float windKmh;
  int wmoCode;
  bool isDay;
  bool hasLive;
  unsigned long lastFetchMs;
  uint8_t syncHour;
  uint8_t syncMin;
};

struct WarpStar { float x, y, z; };
struct APInfo   { char ssid[14]; int32_t rssi; uint8_t ch; };
struct RainDrop { float x, y, spd; };

// -------------------- GLOBAL OBJECTS & VARIABLES ----------------------
Adafruit_SSD1306 display(SCREEN_W, SCREEN_H, &Wire, -1);
Preferences prefs;
DNSServer dnsServer;
WebServer webServer(80);

const uint8_t BTN_PINS[BTN_COUNT] = { PIN_BTN_UP, PIN_BTN_DOWN, PIN_BTN_LEFT, PIN_BTN_RIGHT };
ButtonState btns[BTN_COUNT];
const unsigned long DEBOUNCE_MS = 25;

const char* MENU_TITLES[] = {
  "01 // FLIP CHRONO",
  "02 // MOCHI PET",
  "03 // WEATHER LIVE",
  "04 // COUNTDOWN",
  "05 // STOPWATCH",
  "06 // 2.4G RF RADAR",
  "07 // WALLPAPERS",
  "08 // PORTAL SETUP"
};
const int MENU_ITEM_COUNT = 8;

AppMode currentMode = MODE_MENU;
int menuIndex = 0;

// Settings stored in NVS
String cfgWifiSSID = "";
String cfgWifiPass = "";
int tzOffsetHours  = 7; // Default WIB (UTC+7)
bool use24Hour     = true;
String cfgCityName = "JAKARTA";
float cfgLat       = -6.2088f;
float cfgLon       = 106.8456f;
bool ntpSynced     = false;
bool portalActive  = false;

// ============================================================================
//  CAPTIVE PORTAL WEB PAGE (HTML + CSS + JS)
// ============================================================================
const char PORTAL_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>MONOLITH-C3 PORTAL</title>
<style>
*{box-sizing:border-box;font-family:monospace}
body{margin:0;padding:16px;background:#0a0a0c;color:#f0f0f5}
.wrap{max-width:440px;margin:auto}
h1{font-size:18px;letter-spacing:2px;border-bottom:2px solid #a855f7;padding-bottom:8px;margin:0 0 14px}
.card{background:#14141a;border:1px solid #2b2b38;border-radius:8px;padding:14px;margin-bottom:14px}
.card h2{font-size:13px;color:#c084fc;margin:0 0 10px;text-transform:uppercase}
label{display:block;font-size:11px;color:#9ca3af;margin:8px 0 4px}
input,select{width:100%;padding:9px;background:#0a0a0f;color:#fff;border:1px solid #383848;border-radius:5px;font-size:13px}
button{width:100%;margin-top:10px;padding:10px;background:#9333ea;color:#fff;border:none;border-radius:5px;font-weight:bold;cursor:pointer;font-size:13px}
button.sec{background:#1f2937;border:1px solid #374151}
.row{display:flex;gap:8px}.row>div{flex:1}
.st{font-size:12px;color:#34d399;margin-bottom:8px}
.msg{display:none;padding:8px;background:#1e1b4b;border:1px solid #818cf8;border-radius:5px;margin-bottom:12px;font-size:12px}
</style>
</head>
<body>
<div class="wrap">
  <h1>MONOLITH-C3 // PORTAL</h1>
  <div id="msg" class="msg"></div>
  <div class="card">
    <h2>System Status</h2>
    <div id="stat" class="st">Loading status...</div>
  </div>

  <div class="card">
    <h2>1. Time &amp; Date</h2>
    <button class="sec" onclick="syncPhoneTime()">AUTO SYNC FROM PHONE / PC</button>
    <label>Set Manually (Date &amp; Time)</label>
    <input type="datetime-local" id="dt">
    <div class="row">
      <div>
        <label>Time Zone (UTC)</label>
        <input type="number" id="tz" min="-12" max="14" value="7">
      </div>
      <div>
        <label>Clock Format</label>
        <select id="h24"><option value="1">24 Hour</option><option value="0">12 Hour (AM/PM)</option></select>
      </div>
    </div>
    <button onclick="saveTimeManual()">SAVE TIME</button>
  </div>

  <div class="card">
    <h2>2. Wi-Fi Connection (NTP &amp; Weather)</h2>
    <label>Pick a Network / Type the SSID</label>
    <select id="ssidList" onchange="document.getElementById('ssid').value=this.value"><option value="">-- Scanning --</option></select>
    <input type="text" id="ssid" placeholder="Wi-Fi name (SSID)" style="margin-top:6px">
    <label>Wi-Fi Password</label>
    <input type="password" id="pass" placeholder="Wi-Fi Password">
    <button onclick="saveWifi()">SAVE &amp; CONNECT</button>
  </div>

  <div class="card">
    <h2>3. Weather Location (Open-Meteo)</h2>
    <label>City Preset</label>
    <select id="cityPreset" onchange="applyCity()">
      <option value="">-- Select City --</option>
      <option value="JAKARTA,-6.2088,106.8456">Jakarta</option>
      <option value="BANDUNG,-6.9175,107.6191">Bandung</option>
      <option value="SURABAYA,-7.2575,112.7521">Surabaya</option>
      <option value="YOGYA,-7.7956,110.3695">Yogyakarta</option>
      <option value="BALI,-8.6705,115.2126">Denpasar (Bali)</option>
      <option value="MEDAN,3.5952,98.6722">Medan</option>
      <option value="MAKASSAR,-5.1477,119.4327">Makassar</option>
      <option value="SINGAPORE,1.3521,103.8198">Singapore</option>
      <option value="TOKYO,35.6762,139.6503">Tokyo</option>
    </select>
    <label>City Name</label>
    <input type="text" id="city" maxlength="12" value="JAKARTA">
    <div class="row">
      <div><label>Latitude</label><input type="text" id="lat" value="-6.2088"></div>
      <div><label>Longitude</label><input type="text" id="lon" value="106.8456"></div>
    </div>
    <button onclick="saveWeather()">SAVE LOCATION</button>
  </div>
</div>
<script>
function showMsg(t){const m=document.getElementById('msg');m.innerText=t;m.style.display='block';}
function applyCity(){
  const v=document.getElementById('cityPreset').value; if(!v)return;
  const p=v.split(',');
  document.getElementById('city').value=p[0];
  document.getElementById('lat').value=p[1];
  document.getElementById('lon').value=p[2];
}
async function loadStatus(){
  try{
    const r=await fetch('/status'); const d=await r.json();
    document.getElementById('stat').innerText=
      'Time: '+d.time+' | Wi-Fi: '+(d.connected?d.ssid+' ('+d.ip+')':'Disconnected');
    document.getElementById('tz').value=d.tz;
    document.getElementById('h24').value=d.h24?'1':'0';
    document.getElementById('ssid').value=d.ssid||'';
    document.getElementById('city').value=d.city||'JAKARTA';
    document.getElementById('lat').value=d.lat;
    document.getElementById('lon').value=d.lon;
    const sel=document.getElementById('ssidList');
    sel.innerHTML='<option value="">-- Available Networks --</option>';
    (d.aps||[]).forEach(a=>{const o=document.createElement('option');o.value=a;o.text=a;sel.add(o);});
  }catch(e){}
}
async function syncPhoneTime(){
  const now=new Date();
  const epoch=Math.floor(now.getTime()/1000);
  const tz=-Math.round(now.getTimezoneOffset()/60);
  document.getElementById('tz').value=tz;
  const body=new URLSearchParams({epoch:epoch,tz:tz,h24:document.getElementById('h24').value});
  await fetch('/settime',{method:'POST',body:body});
  showMsg('Device time synced from your phone/PC!');
  loadStatus();
}
async function saveTimeManual(){
  const dt=document.getElementById('dt').value;
  const tz=document.getElementById('tz').value;
  const h24=document.getElementById('h24').value;
  const body=new URLSearchParams({dt:dt,tz:tz,h24:h24});
  await fetch('/settime',{method:'POST',body:body});
  showMsg('Time settings saved!');
  loadStatus();
}
async function saveWifi(){
  const body=new URLSearchParams({
    ssid:document.getElementById('ssid').value,
    pass:document.getElementById('pass').value
  });
  await fetch('/savewifi',{method:'POST',body:body});
  showMsg('Wi-Fi credentials saved! Connecting...');
  setTimeout(loadStatus,3000);
}
async function saveWeather(){
  const body=new URLSearchParams({
    city:document.getElementById('city').value,
    lat:document.getElementById('lat').value,
    lon:document.getElementById('lon').value
  });
  await fetch('/setweather',{method:'POST',body:body});
  showMsg('Weather location updated!');
}
loadStatus();
</script>
</body>
</html>
)rawliteral";

// -------------------- NON-BLOCKING BUTTON SYSTEM -------------------
void initButtons() {
  for (int i = 0; i < BTN_COUNT; i++) {
    pinMode(BTN_PINS[i], INPUT_PULLUP);
    btns[i] = { HIGH, HIGH, false, false, 0, 0, false };
  }
}

void updateButtons() {
  unsigned long now = millis();
  for (int i = 0; i < BTN_COUNT; i++) {
    btns[i].pressed = false;
    btns[i].released = false;
    bool reading = digitalRead(BTN_PINS[i]);

    if (reading != btns[i].rawLast) {
      btns[i].lastChangeMs = now;
      btns[i].rawLast = reading;
    }

    if ((now - btns[i].lastChangeMs) >= DEBOUNCE_MS) {
      if (reading != btns[i].stable) {
        btns[i].stable = reading;
        if (reading == LOW) {
          btns[i].pressed = true;
          btns[i].pressStartMs = now;
          btns[i].holdTriggered = false;
        } else {
          btns[i].released = true;
        }
      }
    }
  }
}

inline bool btnDown(BtnID id)     { return btns[id].stable == LOW; }
inline bool btnPressed(BtnID id)  { return btns[id].pressed; }
inline bool btnReleased(BtnID id) { return btns[id].released; }
// Safe short tap (does not clash with btnHold on the same button)
inline bool btnShortTap(BtnID id) { return (btns[id].released && !btns[id].holdTriggered); }
inline bool btnHold(BtnID id, unsigned long ms) {
  if (btns[id].stable == LOW && !btns[id].holdTriggered && (millis() - btns[id].pressStartMs >= ms)) {
    btns[id].holdTriggered = true;
    return true;
  }
  return false;
}

// ============================================================================
//  TIME MANAGEMENT (TZ POSIX + MANUAL RTC + NTP SYNC)
// ============================================================================
void applyTimezone() {
  char tzStr[16];
  snprintf(tzStr, sizeof(tzStr), "UTC%+d", -tzOffsetHours);
  setenv("TZ", tzStr, 1);
  tzset();
}

void triggerTimeSync() {
  applyTimezone();
  if (WiFi.status() == WL_CONNECTED) {
    configTime((long)tzOffsetHours * 3600L, 0, "pool.ntp.org", "time.google.com");
  }
}

void setManualEpoch(time_t epochSec) {
  struct timeval tv;
  tv.tv_sec = epochSec;
  tv.tv_usec = 0;
  settimeofday(&tv, nullptr);
}

void setManualLocalDateTime(int yr, int mo, int dy, int hr, int mn, int sc) {
  applyTimezone();
  struct tm t;
  memset(&t, 0, sizeof(t));
  t.tm_year = yr - 1900;
  t.tm_mon  = mo - 1;
  t.tm_mday = dy;
  t.tm_hour = hr;
  t.tm_min  = mn;
  t.tm_sec  = sc;
  t.tm_isdst = 0;
  time_t epoch = mktime(&t);
  if (epoch > 0) setManualEpoch(epoch);
}

void getCurrentTimeStruct(struct tm &tInfo, bool &isReal) {
  time_t now = time(nullptr);
  if (now > 1700000000) {
    localtime_r(&now, &tInfo);
    isReal = true;
  } else {
    isReal = false;
    unsigned long secTotal = 12UL * 3600UL + (millis() / 1000UL);
    tInfo.tm_hour = (secTotal / 3600UL) % 24;
    tInfo.tm_min  = (secTotal / 60UL) % 60;
    tInfo.tm_sec  = secTotal % 60;
    tInfo.tm_wday = 4; tInfo.tm_mday = 24; tInfo.tm_mon = 11; tInfo.tm_year = 126;
  }
}

// ============================================================================
//  BOOT ANIMATION: NETHER PORTAL
// ============================================================================
void drawNetherFrame(float phase, bool showBootText, int progressPct) {
  display.drawRect(0, 0, 128, 64, SSD1306_WHITE);
  display.drawRect(3, 3, 122, 58, SSD1306_WHITE);
  display.fillRect(0, 0, 7, 7, SSD1306_WHITE);
  display.fillRect(121, 0, 7, 7, SSD1306_WHITE);
  display.fillRect(0, 57, 7, 7, SSD1306_WHITE);
  display.fillRect(121, 57, 7, 7, SSD1306_WHITE);

  const int cx = 64, cy = 32;
  for (int r = 5; r <= 30; r += 4) {
    int pts = 14 + r / 2;
    for (int i = 0; i < pts; i++) {
      float ang = (i / (float)pts) * 6.28318f + phase * (1.2f - r * 0.025f) + sin(phase + r) * 0.35f;
      int px = cx + (int)(cos(ang) * (r * 1.75f));
      int py = cy + (int)(sin(ang) * (r * 0.88f));
      if (px > 5 && px < 122 && py > 5 && py < 58) {
        display.drawPixel(px, py, SSD1306_WHITE);
        if ((i + r) % 3 == 0) display.drawPixel(px + 1, py, SSD1306_WHITE);
      }
    }
  }

  for (int e = 0; e < 10; e++) {
    int ex = 14 + ((e * 23 + (int)(phase * 9)) % 100);
    int ey = 56 - (((int)(phase * 28) + e * 17) % 48);
    display.fillRect(ex, ey, 2, 2, SSD1306_WHITE);
  }

  if (showBootText) {
    display.fillRect(18, 20, 92, 24, SSD1306_BLACK);
    display.drawRect(18, 20, 92, 24, SSD1306_WHITE);
    display.setTextSize(1);
    display.setTextColor(SSD1306_WHITE);
    display.setCursor(24, 24);
    display.print("NETHER // C3");
    display.drawRect(24, 35, 80, 5, SSD1306_WHITE);
    display.fillRect(25, 36, (78 * progressPct) / 100, 3, SSD1306_WHITE);
  }
}

void playNetherBoot() {
  unsigned long startMs = millis();
  const unsigned long BOOT_DUR = 2400;
  float phase = 0.0f;
  while (millis() - startMs < BOOT_DUR) {
    int pct = (int)(((millis() - startMs) * 100UL) / BOOT_DUR);
    phase += 0.16f;
    display.clearDisplay();
    drawNetherFrame(phase, true, pct);
    display.display();
    delay(22);
  }
}

// ============================================================================
//  SHARED SPLIT-FLAP ENGINE (USED BY CLOCK, COUNTDOWN AND STOPWATCH)
// ============================================================================
const unsigned long FLIP_DURATION_MS = 300;

bool sampleSegmentDigit(int d, int px, int py, int w, int h) {
  static const uint8_t SEG_MAP[10] = {
    0b0111111, 0b0000110, 0b1011011, 0b1001111, 0b1100110,
    0b1101101, 0b1111101, 0b0000111, 0b1111111, 0b1101111
  };
  if (d < 0 || d > 9) return false;
  const int padX = 3, padY = 3;
  int dx = px - padX, dy = py - padY, dw = w - padX * 2, dh = h - padY * 2;
  if (dx < 0 || dx >= dw || dy < 0 || dy >= dh) return false;
  const int t = 4; int midY = dh / 2; uint8_t mask = SEG_MAP[d];
  if ((dx == 0 || dx == dw - 1) && (dy == 0 || dy == dh - 1)) return false;
  bool a  = (mask & 0x01) && (dy < t) && (dx >= 1 && dx < dw - 1);
  bool b  = (mask & 0x02) && (dx >= dw - t) && (dy >= 1 && dy < midY);
  bool c  = (mask & 0x04) && (dx >= dw - t) && (dy >= midY && dy < dh - 1);
  bool d_ = (mask & 0x08) && (dy >= dh - t) && (dx >= 1 && dx < dw - 1);
  bool e  = (mask & 0x10) && (dx < t) && (dy >= midY && dy < dh - 1);
  bool f  = (mask & 0x20) && (dx < t) && (dy >= 1 && dy < midY);
  bool g  = (mask & 0x40) && (dy >= midY - t / 2 && dy < midY + t / 2) && (dx >= 2 && dx < dw - 2);
  return (a || b || c || d_ || e || f || g);
}

void drawSplitFlapCard(int x, int y, int w, int h, FlipDigit &fd) {
  int halfH = h / 2;
  display.drawRoundRect(x, y, w, h, 3, SSD1306_WHITE);
  float progress = 1.0f;
  if (fd.flipping) {
    unsigned long elapsed = millis() - fd.flipStartMs;
    if (elapsed >= FLIP_DURATION_MS) { fd.flipping = false; fd.currentVal = fd.targetVal; }
    else progress = (float)elapsed / (float)FLIP_DURATION_MS;
  }
  int topDigit = fd.flipping ? fd.targetVal : fd.currentVal;
  int botDigit = fd.currentVal;

  for (int py = 1; py < halfH; py++)
    for (int px = 1; px < w - 1; px++)
      if (sampleSegmentDigit(topDigit, px, py, w, h)) display.drawPixel(x + px, y + py, SSD1306_WHITE);

  for (int py = halfH + 1; py < h - 1; py++)
    for (int px = 1; px < w - 1; px++)
      if (sampleSegmentDigit(botDigit, px, py, w, h)) display.drawPixel(x + px, y + py, SSD1306_WHITE);

  if (fd.flipping) {
    if (progress < 0.5f) {
      int flapH = (int)((halfH - 1) * (1.0f - progress * 2.0f));
      if (flapH > 0) {
        int startY = halfH - flapH;
        display.fillRect(x + 1, y + startY, w - 2, flapH, SSD1306_BLACK);
        for (int dy = 0; dy < flapH; dy++) {
          int srcY = (dy * (halfH - 1)) / flapH;
          for (int px = 1; px < w - 1; px++)
            if (sampleSegmentDigit(fd.currentVal, px, srcY, w, h)) display.drawPixel(x + px, y + startY + dy, SSD1306_WHITE);
        }
        display.drawFastHLine(x + 1, y + startY, w - 2, SSD1306_WHITE);
      }
    } else {
      int flapH = (int)((halfH - 1) * ((progress - 0.5f) * 2.0f));
      if (flapH > 0) {
        int startY = halfH + 1;
        display.fillRect(x + 1, y + startY, w - 2, flapH, SSD1306_BLACK);
        for (int dy = 0; dy < flapH; dy++) {
          int srcY = halfH + 1 + (dy * (halfH - 2)) / flapH;
          for (int px = 1; px < w - 1; px++)
            if (sampleSegmentDigit(fd.targetVal, px, srcY, w, h)) display.drawPixel(x + px, y + startY + dy, SSD1306_WHITE);
        }
        display.drawFastHLine(x + 1, y + startY + flapH - 1, w - 2, SSD1306_WHITE);
      }
    }
  }
  display.drawFastHLine(x + 1, y + halfH, w - 2, SSD1306_BLACK);
  display.drawPixel(x, y + halfH, SSD1306_BLACK);
  display.drawPixel(x + w - 1, y + halfH, SSD1306_BLACK);
}

void updateFlipArray(FlipDigit digits[4], int vals[4], bool &initFlag) {
  if (!initFlag) {
    for (int i = 0; i < 4; i++) digits[i] = { vals[i], vals[i], 0, false };
    initFlag = true;
  } else {
    for (int i = 0; i < 4; i++) {
      if (vals[i] != digits[i].targetVal) {
        digits[i].currentVal = digits[i].targetVal;
        digits[i].targetVal = vals[i];
        digits[i].flipStartMs = millis();
        digits[i].flipping = true;
      }
    }
  }
}

void drawFourFlipCardsAndColon(FlipDigit digits[4], bool blinkColon, bool colonOn) {
  const int cardY = 13, cardW = 25, cardH = 38;
  drawSplitFlapCard(4,  cardY, cardW, cardH, digits[0]);
  drawSplitFlapCard(32, cardY, cardW, cardH, digits[1]);
  drawSplitFlapCard(71, cardY, cardW, cardH, digits[2]);
  drawSplitFlapCard(99, cardY, cardW, cardH, digits[3]);

  bool show = blinkColon ? (((millis() / 500) % 2) == 0) : colonOn;
  if (show) {
    display.fillRect(62, cardY + 11, 4, 4, SSD1306_WHITE);
    display.fillRect(62, cardY + 23, 4, 4, SSD1306_WHITE);
  }
}

// ============================================================================
//  MODULE 01: FLIP CHRONO + ON-DEVICE MANUAL TIME EDITOR + NTP
// ============================================================================
FlipDigit clockDigits[4];
bool clockInitDone = false;

bool clockEditMode = false;
int editField = 0;
int edH = 12, edM = 0, edD = 24, edMo = 12, edY = 2026;

void enterClockEditMode() {
  struct tm tInfo; bool isReal = false;
  getCurrentTimeStruct(tInfo, isReal);
  edH  = tInfo.tm_hour;
  edM  = tInfo.tm_min;
  edD  = tInfo.tm_mday;
  edMo = tInfo.tm_mon + 1;
  edY  = tInfo.tm_year + 1900;
  if (edY < 2024) edY = 2026;
  editField = 0;
  clockEditMode = true;
}

void runClockMode() {
  if (clockEditMode) {
    if (btnPressed(BTN_LEFT)) {
      setManualLocalDateTime(edY, edMo, edD, edH, edM, 0);
      prefs.putInt("tz", tzOffsetHours);
      clockEditMode = false;
      clockInitDone = false;
      return;
    }
    if (btnPressed(BTN_RIGHT)) editField = (editField + 1) % 6;
    int delta = 0;
    if (btnPressed(BTN_UP))   delta = 1;
    if (btnPressed(BTN_DOWN)) delta = -1;
    if (delta != 0) {
      switch (editField) {
        case 0: edH = (edH + delta + 24) % 24; break;
        case 1: edM = (edM + delta + 60) % 60; break;
        case 2: edD = ((edD - 1 + delta + 31) % 31) + 1; break;
        case 3: edMo = ((edMo - 1 + delta + 12) % 12) + 1; break;
        case 4: edY = constrain(edY + delta, 2024, 2099); break;
        case 5:
          tzOffsetHours += delta;
          if (tzOffsetHours > 14) tzOffsetHours = -12;
          if (tzOffsetHours < -12) tzOffsetHours = 14;
          break;
      }
    }

    display.clearDisplay();
    display.setTextSize(1); display.setTextColor(SSD1306_WHITE);
    display.setCursor(4, 1); display.print("SET TIME MANUALLY");
    display.drawFastHLine(0, 10, 128, SSD1306_WHITE);

    static const char* FLDS[6] = { "HOUR", "MIN", "DAY", "MONTH", "YEAR", "UTC" };
    int vals[6] = { edH, edM, edD, edMo, edY, tzOffsetHours };
    for (int i = 0; i < 6; i++) {
      int col = i % 3, row = i / 3;
      int bx = 3 + col * 41, by = 14 + row * 21;
      if (i == editField) {
        display.fillRoundRect(bx, by, 39, 18, 2, SSD1306_WHITE);
        display.setTextColor(SSD1306_BLACK);
      } else {
        display.drawRoundRect(bx, by, 39, 18, 2, SSD1306_WHITE);
        display.setTextColor(SSD1306_WHITE);
      }
      display.setCursor(bx + 3, by + 2); display.print(FLDS[i]);
      display.setCursor(bx + 3, by + 10);
      if (i == 5) display.printf("%+d", vals[i]);
      else display.printf("%02d", vals[i]);
    }
    display.setTextColor(SSD1306_WHITE);
    display.setCursor(2, 56); display.print("U/D:ADJ R:NEXT L:OK");
    display.display();
    return;
  }

  if (btnPressed(BTN_LEFT)) { currentMode = MODE_MENU; return; }
  if (btnPressed(BTN_UP))   { tzOffsetHours = (tzOffsetHours >= 14) ? -12 : tzOffsetHours + 1; prefs.putInt("tz", tzOffsetHours); triggerTimeSync(); }
  if (btnPressed(BTN_DOWN)) { tzOffsetHours = (tzOffsetHours <= -12) ? 14 : tzOffsetHours - 1; prefs.putInt("tz", tzOffsetHours); triggerTimeSync(); }

  if (btnHold(BTN_RIGHT, 750)) {
    enterClockEditMode();
    return;
  } else if (btnShortTap(BTN_RIGHT)) {
    use24Hour = !use24Hour;
    prefs.putBool("h24", use24Hour);
  }

  struct tm tInfo; bool isReal = false;
  getCurrentTimeStruct(tInfo, isReal);

  int displayHour = tInfo.tm_hour; bool isPM = false;
  if (!use24Hour) { isPM = (displayHour >= 12); displayHour %= 12; if (displayHour == 0) displayHour = 12; }

  int dVals[4] = { displayHour / 10, displayHour % 10, tInfo.tm_min / 10, tInfo.tm_min % 10 };
  updateFlipArray(clockDigits, dVals, clockInitDone);

  display.clearDisplay();
  static const char* DAYS[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
  static const char* MONS[] = {"JAN","FEB","MAR","APR","MAY","JUN","JUL","AUG","SEP","OCT","NOV","DEC"};
  display.setTextSize(1); display.setTextColor(SSD1306_WHITE);
  display.setCursor(2, 1);
  if (isReal) display.printf("%s %02d %s", DAYS[tInfo.tm_wday % 7], tInfo.tm_mday, MONS[tInfo.tm_mon % 12]);
  else display.print("SET: HOLD R");

  display.setCursor(74, 1); display.printf("UTC%+d", tzOffsetHours);
  if (WiFi.status() == WL_CONNECTED) display.fillCircle(123, 4, 2, SSD1306_WHITE);
  else display.drawCircle(123, 4, 2, SSD1306_WHITE);
  display.drawFastHLine(0, 10, 128, SSD1306_WHITE);

  drawFourFlipCardsAndColon(clockDigits, true, true);

  int secW = map(tInfo.tm_sec, 0, 59, 2, 92);
  display.drawRect(4, 55, 94, 7, SSD1306_WHITE);
  display.fillRect(5, 56, secW, 5, SSD1306_WHITE);
  display.setCursor(102, 55);
  if (!use24Hour) display.printf("%02d%c", tInfo.tm_sec, isPM ? 'P' : 'A');
  else display.printf(":%02d", tInfo.tm_sec);
  display.display();
}

// ============================================================================
//  MODULE 02: MOCHI-BOT // DASAI MOCHI PURE-WHITE SQUIRCLE STYLE (18 EXPRESSIONS)
// ============================================================================
const char* MOOD_NAMES[MOOD_COUNT] = {
  "IDLE", "HAPPY", "EXCITED", "LOVE", "SAD", "CRYING",
  "ANGRY", "FURIOUS", "SLEEPY", "SLEEPING", "SURPRISED", "CONFUSED",
  "SHY", "COOL", "PLAYFUL", "DIZZY", "HUNGRY", "GLITCH"
};

#define MOCHI_MAX_P 10
MochiParticle mochiP[MOCHI_MAX_P];

MochiMood mochiMood = MOOD_IDLE;
bool mochiAutoLife = true;

float curGazeX = 0, curGazeY = 0, tgtGazeX = 0, tgtGazeY = 0;
float curBounceY = 0, velBounceY = 0, curBlink = 1.0f;
bool isBlinking = false;
unsigned long blinkStartMs = 0, nextBlinkMs = 2500, nextGazeMs = 1500;
unsigned long lastAutoMoodMs = 0, lastInteractionMs = 0, moodToastUntilMs = 0, lastParticleSpawnMs = 0;
bool snackActive = false; float snackX = 64, snackY = -4;
bool headpatActive = false; unsigned long headpatUntilMs = 0;

void spawnMochiParticle(float x, float y, float vx, float vy, uint8_t type, unsigned int life) {
  for (int i = 0; i < MOCHI_MAX_P; i++) {
    if (!mochiP[i].active) { mochiP[i] = { x, y, vx, vy, type, millis(), life, true }; return; }
  }
}

void drawPixelHeart(int cx, int cy, int scale) {
  if (scale == 1) {
    static const uint8_t H5[5] = { 0b01010, 0b11111, 0b11111, 0b01110, 0b00100 };
    for (int r = 0; r < 5; r++)
      for (int c = 0; c < 5; c++)
        if (H5[r] & (1 << (4 - c))) display.drawPixel(cx - 2 + c, cy - 2 + r, SSD1306_WHITE);
  } else {
    static const uint16_t H11[10] = {
      0b01110001110, 0b11111011111, 0b11111111111, 0b11111111111, 0b11111111111,
      0b01111111110, 0b00111111100, 0b00011111000, 0b00001110000, 0b00000100000
    };
    int s = (scale >= 3) ? 2 : 1;
    for (int r = 0; r < 10; r++)
      for (int c = 0; c < 11; c++)
        if (H11[r] & (1 << (10 - c))) display.fillRect(cx - 5 * s + c * s, cy - 5 * s + r * s, s, s, SSD1306_WHITE);
  }
}

void drawPixelStar4(int cx, int cy, int r) {
  display.drawFastHLine(cx - r, cy, r * 2 + 1, SSD1306_WHITE);
  display.drawFastVLine(cx, cy - r, r * 2 + 1, SSD1306_WHITE);
  display.fillCircle(cx, cy, max(1, r / 2), SSD1306_WHITE);
}

void drawThickArc(int cx, int cy, int rx, int ry, float startRad, float endRad, int radPx) {
  for (float a = startRad; a <= endRad; a += 0.12f) {
    int px = cx + (int)(cos(a) * rx);
    int py = cy + (int)(sin(a) * ry);
    display.fillCircle(px, py, radPx, SSD1306_WHITE);
  }
  display.fillCircle(cx + (int)(cos(endRad) * rx), cy + (int)(sin(endRad) * ry), radPx, SSD1306_WHITE);
}

void drawThickLine(int x0, int y0, int x1, int y1, int radPx) {
  const int steps = 10;
  for (int i = 0; i <= steps; i++) {
    int px = x0 + ((x1 - x0) * i) / steps;
    int py = y0 + ((y1 - y0) * i) / steps;
    display.fillCircle(px, py, radPx, SSD1306_WHITE);
  }
}

void drawMochiSquircleEye(int cx, int cy, int w, int h, float openRatio) {
  int ch = max(3, (int)(h * openRatio));
  int cw = w + (int)((1.0f - openRatio) * 4.0f);
  int rad = min(6, min(cw / 2, ch / 2));
  display.fillRoundRect(cx - cw / 2, cy - ch / 2, cw, ch, rad, SSD1306_WHITE);
}

void setMochiMood(MochiMood newMood, bool showToast) {
  mochiMood = newMood;
  if (showToast) moodToastUntilMs = millis() + 1800;
  if (newMood == MOOD_SURPRISED || newMood == MOOD_EXCITED || newMood == MOOD_HAPPY) velBounceY = -3.8f;
  else if (newMood == MOOD_SAD || newMood == MOOD_SLEEPY) velBounceY = 1.5f;
}

void initMochi() {
  for (int i = 0; i < MOCHI_MAX_P; i++) mochiP[i].active = false;
  snackActive = false; headpatActive = false;
  lastInteractionMs = millis(); lastAutoMoodMs = millis(); moodToastUntilMs = millis() + 2000;
}

void triggerMochiInteraction() {
  unsigned long now = millis();
  lastInteractionMs = now;
  lastAutoMoodMs = now;
  if (mochiMood == MOOD_SLEEPING || mochiMood == MOOD_SLEEPY) {
    setMochiMood(MOOD_SURPRISED, true); velBounceY = -4.5f; return;
  }
  if (mochiMood == MOOD_ANGRY || mochiMood == MOOD_FURIOUS || mochiMood == MOOD_SAD || mochiMood == MOOD_CRYING) {
    headpatActive = true; headpatUntilMs = now + 1100;
    setMochiMood(MOOD_SHY, true);
    spawnMochiParticle(30, 20, -0.2f, -0.6f, 0, 1200);
    spawnMochiParticle(98, 20, 0.2f, -0.6f, 0, 1200);
    return;
  }
  if (!snackActive && random(0, 2) == 0) {
    snackActive = true; snackX = random(35, 93); snackY = -5;
    setMochiMood(MOOD_HUNGRY, false);
  } else {
    headpatActive = true; headpatUntilMs = now + 1100; velBounceY = -3.2f;
    setMochiMood((random(0, 2) == 0) ? MOOD_LOVE : MOOD_HAPPY, true);
    for (int k = 0; k < 3; k++)
      spawnMochiParticle(random(30, 98), random(15, 28), (random(-5, 6)) / 10.0f, -0.5f - (random(0, 4) / 10.0f), 0, 1100);
  }
}

void runMochiMode() {
  unsigned long now = millis();
  if (btnPressed(BTN_LEFT)) { currentMode = MODE_MENU; return; }

  // Reset both timers on manual selection so Auto-Life does not override it right away
  if (btnPressed(BTN_UP)) {
    lastInteractionMs = now;
    lastAutoMoodMs = now;
    setMochiMood((MochiMood)(((int)mochiMood - 1 + MOOD_COUNT) % MOOD_COUNT), true);
  }
  if (btnPressed(BTN_DOWN)) {
    lastInteractionMs = now;
    lastAutoMoodMs = now;
    setMochiMood((MochiMood)(((int)mochiMood + 1) % MOOD_COUNT), true);
  }

  if (btnHold(BTN_RIGHT, 800)) {
    mochiAutoLife = !mochiAutoLife;
    prefs.putBool("m_auto", mochiAutoLife);
    lastInteractionMs = now;
    lastAutoMoodMs = now;
    moodToastUntilMs = now + 2000;
    velBounceY = -2.5f;
  } else if (btnShortTap(BTN_RIGHT)) {
    triggerMochiInteraction();
  }

  if (mochiAutoLife && !snackActive) {
    unsigned long idleDur = now - lastInteractionMs;
    if (idleDur > 45000 && mochiMood != MOOD_SLEEPING) setMochiMood(MOOD_SLEEPING, false);
    else if (idleDur > 28000 && idleDur <= 45000 && mochiMood != MOOD_SLEEPY && mochiMood != MOOD_SLEEPING) setMochiMood(MOOD_SLEEPY, false);
    else if (idleDur <= 28000 && (now - lastAutoMoodMs > 10000)) {
      lastAutoMoodMs = now;
      static const MochiMood AUTO_POOL[] = { MOOD_IDLE, MOOD_IDLE, MOOD_HAPPY, MOOD_PLAYFUL, MOOD_CONFUSED, MOOD_COOL, MOOD_HUNGRY, MOOD_SHY, MOOD_EXCITED };
      setMochiMood(AUTO_POOL[random(0, 9)], false);
    }
  }

  if (!isBlinking && now >= nextBlinkMs) { isBlinking = true; blinkStartMs = now; nextBlinkMs = now + random(2000, 4800); }
  if (isBlinking) {
    unsigned long bEl = now - blinkStartMs;
    if (bEl < 70) curBlink = 1.0f - (bEl / 70.0f);
    else if (bEl < 150) curBlink = (bEl - 70) / 80.0f;
    else { curBlink = 1.0f; isBlinking = false; }
  } else curBlink = 1.0f;

  if (snackActive) {
    tgtGazeX = constrain((snackX - 64.0f) / 7.0f, -8.0f, 8.0f);
    tgtGazeY = constrain((snackY - 28.0f) / 7.0f, -5.0f, 5.0f);
    snackY += 1.4f;
    if (snackY >= 40) {
      snackActive = false; setMochiMood(MOOD_HAPPY, true); velBounceY = -3.5f;
      lastAutoMoodMs = now;
      spawnMochiParticle(55, 38, -0.5f, -0.9f, 1, 800); spawnMochiParticle(73, 38, 0.5f, -0.9f, 1, 800);
    }
  } else if (now >= nextGazeMs) {
    nextGazeMs = now + random(1100, 2900);
    tgtGazeX = random(-7, 8); tgtGazeY = random(-4, 5);
  }
  curGazeX += (tgtGazeX - curGazeX) * 0.16f;
  curGazeY += (tgtGazeY - curGazeY) * 0.16f;

  velBounceY += (-curBounceY * 0.25f); velBounceY *= 0.72f; curBounceY += velBounceY;
  if (headpatActive && now > headpatUntilMs) headpatActive = false;

  if (now - lastParticleSpawnMs > 520) {
    lastParticleSpawnMs = now;
    if (mochiMood == MOOD_LOVE) spawnMochiParticle(random(22, 106), 44, (random(-2, 3)) / 10.0f, -0.55f, 0, 1400);
    else if (mochiMood == MOOD_EXCITED || mochiMood == MOOD_HAPPY) spawnMochiParticle(random(14, 114), random(14, 48), 0, -0.35f, 1, 900);
    else if (mochiMood == MOOD_SAD || mochiMood == MOOD_CRYING) {
      spawnMochiParticle(40 + random(-2, 3), 38, 0, 0.9f, 2, 700);
      if (mochiMood == MOOD_CRYING) spawnMochiParticle(88 + random(-2, 3), 38, 0, 0.9f, 2, 700);
    } else if (mochiMood == MOOD_SLEEPING || mochiMood == MOOD_SLEEPY) spawnMochiParticle(96, 22, 0.28f, -0.45f, 3, 1600);
    else if (mochiMood == MOOD_FURIOUS) {
      spawnMochiParticle(16, 28, -0.8f, -0.3f, 4, 600);
      spawnMochiParticle(112, 28, 0.8f, -0.3f, 4, 600);
    } else if (mochiMood == MOOD_CONFUSED) spawnMochiParticle(104, 20, 0.1f, -0.25f, 5, 1100);
  }

  float tSec = now / 1000.0f;
  int ox = 0, oy = (int)curBounceY;
  if (mochiMood == MOOD_IDLE || mochiMood == MOOD_HAPPY || mochiMood == MOOD_PLAYFUL) oy += (int)(sin(tSec * 2.8f) * 1.8f);
  else if (mochiMood == MOOD_EXCITED) oy += (int)(sin(tSec * 9.0f) * 3.2f);
  else if (mochiMood == MOOD_SLEEPING || mochiMood == MOOD_SLEEPY) oy += (int)(sin(tSec * 1.4f) * 2.5f);
  else if (mochiMood == MOOD_ANGRY || mochiMood == MOOD_CRYING) ox += random(-1, 2);
  else if (mochiMood == MOOD_FURIOUS) { ox += random(-3, 4); oy += random(-2, 3); }
  else if (mochiMood == MOOD_DIZZY) { ox += (int)(cos(tSec * 5.0f) * 4.0f); oy += (int)(sin(tSec * 10.0f) * 2.5f); }
  else if (mochiMood == MOOD_SHY) ox += (int)(sin(tSec * 3.0f) * 2.5f);

  int gx = (int)curGazeX, gy = (int)curGazeY;
  int lx = 41 + ox + gx, rx = 87 + ox + gx, ey = 28 + oy + gy;
  int mx = 64 + ox + (gx * 3) / 4, my = 38 + oy + (gy * 3) / 4;

  display.clearDisplay();

  switch (mochiMood) {
    case MOOD_IDLE:
      drawMochiSquircleEye(lx, ey, 18, 24, curBlink);
      drawMochiSquircleEye(rx, ey, 18, 24, curBlink);
      drawThickArc(mx, my - 3, 7, 6, 0.25f, 2.89f, 1);
      break;

    case MOOD_HAPPY:
      drawThickArc(lx, ey + 5, 9, 8, 3.35f, 6.08f, 1);
      drawThickArc(rx, ey + 5, 9, 8, 3.35f, 6.08f, 1);
      drawThickArc(mx, my - 3, 8, 7, 0.20f, 2.94f, 1);
      break;

    case MOOD_EXCITED: {
      int starR = 10 + (int)(sin(tSec * 12.0f) * 2.0f);
      drawPixelStar4(lx, ey, starR);
      drawPixelStar4(rx, ey, starR);
      display.fillCircle(mx, my + 2, 7, SSD1306_WHITE);
      display.fillRect(mx - 8, my - 6, 16, 8, SSD1306_BLACK);
      break;
    }

    case MOOD_LOVE: {
      int hScale = ((millis() / 320) % 2 == 0) ? 3 : 2;
      drawPixelHeart(lx, ey, hScale);
      drawPixelHeart(rx, ey, hScale);
      drawThickArc(mx - 4, my - 1, 4, 4, 0.25f, 2.89f, 1);
      drawThickArc(mx + 4, my - 1, 4, 4, 0.25f, 2.89f, 1);
      break;
    }

    case MOOD_SAD:
      drawMochiSquircleEye(lx, ey + 1, 18, 22, curBlink * 0.9f);
      drawMochiSquircleEye(rx, ey + 1, 18, 22, curBlink * 0.9f);
      display.fillTriangle(lx - 11, ey - 12, lx - 11, ey - 2, lx + 8, ey - 12, SSD1306_BLACK);
      display.fillTriangle(rx + 11, ey - 12, rx + 11, ey - 2, rx - 8, ey - 12, SSD1306_BLACK);
      drawThickArc(mx, my + 7, 7, 5, 3.35f, 6.08f, 1);
      break;

    case MOOD_CRYING:
      drawThickLine(lx - 8, ey - 6, lx + 6, ey, 1);
      drawThickLine(lx - 8, ey + 6, lx + 6, ey, 1);
      drawThickLine(rx + 8, ey - 6, rx - 6, ey, 1);
      drawThickLine(rx + 8, ey + 6, rx - 6, ey, 1);
      display.fillRect(lx - 4, ey + 8, 5, 22, SSD1306_WHITE);
      display.fillRect(rx - 1, ey + 8, 5, 22, SSD1306_WHITE);
      display.drawRoundRect(mx - 5, my, 10, 7, 3, SSD1306_WHITE);
      break;

    case MOOD_ANGRY:
      drawMochiSquircleEye(lx, ey + 1, 18, 22, 0.95f);
      drawMochiSquircleEye(rx, ey + 1, 18, 22, 0.95f);
      display.fillTriangle(lx - 10, ey - 13, lx + 11, ey - 13, lx + 11, ey - 1, SSD1306_BLACK);
      display.fillTriangle(rx - 11, ey - 13, rx + 10, ey - 13, rx - 11, ey - 1, SSD1306_BLACK);
      if ((millis() / 220) % 2 == 0) {
        display.drawFastHLine(108, 8, 8, SSD1306_WHITE); display.drawFastHLine(108, 12, 8, SSD1306_WHITE);
        display.drawFastVLine(110, 6, 8, SSD1306_WHITE); display.drawFastVLine(114, 6, 8, SSD1306_WHITE);
      }
      drawThickArc(mx, my + 7, 7, 5, 3.35f, 6.08f, 1);
      break;

    case MOOD_FURIOUS:
      display.fillTriangle(lx - 10, ey - 9, lx + 10, ey + 3, lx - 8, ey + 9, SSD1306_WHITE);
      display.fillTriangle(rx + 10, ey - 9, rx - 10, ey + 3, rx + 8, ey + 9, SSD1306_WHITE);
      display.fillRoundRect(mx - 9, my, 18, 10, 3, SSD1306_WHITE);
      display.fillRect(mx - 6, my + 3, 12, 4, SSD1306_BLACK);
      break;

    case MOOD_SLEEPY:
      drawMochiSquircleEye(lx, ey + 4, 18, 18, 0.42f);
      drawMochiSquircleEye(rx, ey + 4, 18, 18, 0.42f);
      display.fillRect(lx - 10, ey - 6, 20, 7, SSD1306_BLACK);
      display.fillRect(rx - 10, ey - 6, 20, 7, SSD1306_BLACK);
      display.drawCircle(mx, my + 4, 3 + (int)(abs(sin(tSec * 2.0f)) * 3.0f), SSD1306_WHITE);
      break;

    case MOOD_SLEEPING:
      drawThickArc(lx, ey - 2, 9, 6, 0.20f, 2.94f, 1);
      drawThickArc(rx, ey - 2, 9, 6, 0.20f, 2.94f, 1);
      display.drawCircle(mx, my + 4, 2 + ((millis() / 700) % 2), SSD1306_WHITE);
      break;

    case MOOD_SURPRISED:
      drawMochiSquircleEye(lx, ey, 21, 26, 1.0f);
      drawMochiSquircleEye(rx, ey, 21, 26, 1.0f);
      display.drawCircle(mx, my + 4, 5, SSD1306_WHITE);
      display.drawCircle(mx, my + 4, 4, SSD1306_WHITE);
      break;

    case MOOD_CONFUSED:
      drawMochiSquircleEye(lx, ey - 1, 18, 24, curBlink);
      drawMochiSquircleEye(rx, ey + 3, 17, 11, curBlink * 0.85f);
      drawThickLine(mx - 6, my + 4, mx + 6, my + 1, 1);
      break;

    case MOOD_SHY:
      drawMochiSquircleEye(41 + ox - 4, 31 + oy, 18, 22, curBlink);
      drawMochiSquircleEye(87 + ox - 4, 31 + oy, 18, 22, curBlink);
      for (int b = 0; b < 3; b++) {
        display.drawLine(17 + ox + b * 4, 44 + oy, 20 + ox + b * 4, 40 + oy, SSD1306_WHITE);
        display.drawLine(99 + ox + b * 4, 44 + oy, 102 + ox + b * 4, 40 + oy, SSD1306_WHITE);
      }
      drawThickArc(mx - 4, my + 1, 4, 4, 0.25f, 2.89f, 1);
      drawThickArc(mx + 4, my + 1, 4, 4, 0.25f, 2.89f, 1);
      break;

    case MOOD_COOL: {
      display.fillRoundRect(lx - 15, ey - 8, 29, 17, 5, SSD1306_WHITE);
      display.fillRoundRect(rx - 14, ey - 8, 29, 17, 5, SSD1306_WHITE);
      display.fillRect(lx + 13, ey - 6, 20, 4, SSD1306_WHITE);
      int glint = ((millis() / 35) % 44) - 18;
      if (glint > -12 && glint < 12) {
        display.drawLine(lx + glint, ey - 7, lx + glint - 6, ey + 8, SSD1306_BLACK);
        display.drawLine(rx + glint, ey - 7, rx + glint - 6, ey + 8, SSD1306_BLACK);
      }
      drawThickLine(mx - 6, my + 4, mx + 4, my + 4, 1);
      drawThickLine(mx + 4, my + 4, mx + 9, my, 1);
      break;
    }

    case MOOD_PLAYFUL:
      drawThickLine(lx - 8, ey - 6, lx + 7, ey, 1);
      drawThickLine(lx - 8, ey + 6, lx + 7, ey, 1);
      drawMochiSquircleEye(rx, ey, 18, 24, 1.0f);
      drawThickLine(mx - 7, my + 1, mx + 7, my + 1, 1);
      display.fillRoundRect(mx - 2, my + 1, 8, 9, 4, SSD1306_WHITE);
      display.drawFastVLine(mx + 2, my + 3, 5, SSD1306_BLACK);
      break;

    case MOOD_DIZZY: {
      for (int eye = 0; eye < 2; eye++) {
        int ex = (eye == 0) ? lx : rx;
        float a = tSec * 7.5f + eye * 1.5f;
        drawThickLine(ex - (int)(cos(a) * 8), ey - (int)(sin(a) * 8),
                      ex + (int)(cos(a) * 8), ey + (int)(sin(a) * 8), 1);
        drawThickLine(ex + (int)(sin(a) * 8), ey - (int)(cos(a) * 8),
                      ex - (int)(sin(a) * 8), ey + (int)(cos(a) * 8), 1);
      }
      display.drawCircle(mx, my + 4, 4, SSD1306_WHITE);
      break;
    }

    case MOOD_HUNGRY:
      drawMochiSquircleEye(lx, ey, 19, 25, curBlink);
      drawMochiSquircleEye(rx, ey, 19, 25, curBlink);
      drawThickArc(mx, my - 2, 7, 6, 0.25f, 2.89f, 1);
      display.fillRect(mx + 5, my + 4, 2, 4 + ((millis() / 200) % 4), SSD1306_WHITE);
      break;

    case MOOD_GLITCH: {
      int jx = random(-4, 5);
      drawMochiSquircleEye(lx + jx, ey, 18, 24, 1.0f);
      drawMochiSquircleEye(rx - jx, ey, 18, 24, 1.0f);
      for (int g = 0; g < 4; g++) {
        int gyLine = random(12, 54);
        display.fillRect(random(0, 70), gyLine, random(20, 58), 2, SSD1306_BLACK);
        display.drawFastHLine(random(0, 80), gyLine + 2, random(15, 45), SSD1306_WHITE);
      }
      display.fillRect(mx - 10 + random(-3, 4), my + 2, 20, 3, SSD1306_WHITE);
      break;
    }
  }

  if (snackActive) {
    int sx = (int)snackX, sy = (int)snackY;
    display.fillCircle(sx, sy, 4, SSD1306_WHITE);
    display.drawPixel(sx - 1, sy - 1, SSD1306_BLACK);
  }
  if (headpatActive) {
    int px = 64 + (int)(sin(tSec * 14.0f) * 14.0f);
    display.fillRoundRect(px - 10, 2, 20, 6, 3, SSD1306_WHITE);
    display.drawFastVLine(px - 4, 4, 4, SSD1306_BLACK);
    display.drawFastVLine(px + 4, 4, 4, SSD1306_BLACK);
  }

  for (int i = 0; i < MOCHI_MAX_P; i++) {
    if (!mochiP[i].active) continue;
    if (now - mochiP[i].bornMs >= mochiP[i].lifeMs) { mochiP[i].active = false; continue; }
    mochiP[i].x += mochiP[i].vx; mochiP[i].y += mochiP[i].vy;
    int px = (int)mochiP[i].x, py = (int)mochiP[i].y;
    switch (mochiP[i].type) {
      case 0: drawPixelHeart(px, py, 1); break;
      case 1: drawPixelStar4(px, py, 2); break;
      case 2: display.fillRect(px, py, 2, 4, SSD1306_WHITE); break;
      case 3: display.setTextSize(1); display.setTextColor(SSD1306_WHITE); display.setCursor(px, py); display.print("z"); break;
      case 4: display.drawCircle(px, py, 2, SSD1306_WHITE); break;
      case 5: display.setTextSize(1); display.setTextColor(SSD1306_WHITE); display.setCursor(px, py); display.print("?"); break;
    }
  }

  if (now < moodToastUntilMs) {
    display.fillRect(0, 0, 128, 10, SSD1306_BLACK);
    display.drawFastHLine(0, 10, 128, SSD1306_WHITE);
    display.setTextSize(1); display.setTextColor(SSD1306_WHITE);
    display.setCursor(2, 1);  display.printf("%02d/%02d %s", (int)mochiMood + 1, MOOD_COUNT, MOOD_NAMES[mochiMood]);
    display.setCursor(98, 1); display.print(mochiAutoLife ? "AUTO" : "LOCK");
  }
  display.display();
}

// ============================================================================
//  MODULE 03: WEATHER LIVE (REAL OPEN-METEO DATA + CYBER-TELEMETRY LAYOUT)
// ============================================================================
WeatherData wData = { 29.0f, 32.0f, 24.0f, 33.0f, 74, 11.0f, 2, true, false, 0, 0, 0 };
int weatherPreviewIdx = 0;
String wStatusMsg = "NOT SYNCED";
RainDrop wRain[14];
bool weatherInitDone = false;

bool extractJsonFloat(const String &json, const char* key, float &outVal) {
  int idx = json.indexOf(key);
  if (idx < 0) return false;
  int colon = json.indexOf(':', idx + strlen(key));
  if (colon < 0) return false;
  int pos = colon + 1;
  int len = json.length();
  while (pos < len && (json[pos] == ' ' || json[pos] == '[' || json[pos] == '\t')) pos++;
  String numStr = "";
  while (pos < len) {
    char c = json[pos];
    if ((c >= '0' && c <= '9') || c == '-' || c == '.') {
      numStr += c;
      pos++;
    } else {
      break;
    }
  }
  if (numStr.length() == 0) return false;
  outVal = numStr.toFloat();
  return true;
}

void fetchLiveWeather() {
  if (WiFi.status() != WL_CONNECTED) {
    wStatusMsg = "NO WIFI";
    return;
  }

  display.clearDisplay();
  display.drawRoundRect(8, 18, 112, 28, 3, SSD1306_WHITE);
  display.setTextSize(1); display.setTextColor(SSD1306_WHITE);
  display.setCursor(16, 24); display.print("OPEN-METEO LIVE");
  display.setCursor(22, 35); display.print("FETCHING DATA...");
  display.display();

  WiFiClient client;
  client.setTimeout(4000);
  if (!client.connect("api.open-meteo.com", 80)) {
    wStatusMsg = "CONN ERR";
    return;
  }

  String req = "GET /v1/forecast?latitude=" + String(cfgLat, 4) +
               "&longitude=" + String(cfgLon, 4) +
               "&current=temperature_2m,relative_humidity_2m,apparent_temperature,is_day,weather_code,wind_speed_10m"
               "&daily=temperature_2m_max,temperature_2m_min&timezone=auto&forecast_days=1 HTTP/1.0\r\n"
               "Host: api.open-meteo.com\r\n"
               "User-Agent: ESP32-Monolith/2.6\r\n"
               "Accept: application/json\r\n"
               "Connection: close\r\n\r\n";
  client.print(req);

  unsigned long t0 = millis();
  while (!client.available() && client.connected() && (millis() - t0 < 4500)) {
    delay(10);
  }
  if (!client.available()) {
    wStatusMsg = "TIMEOUT";
    client.stop();
    return;
  }

  String statusLine = client.readStringUntil('\n');
  if (statusLine.indexOf("200") < 0) {
    wStatusMsg = "HTTP ERR";
    client.stop();
    return;
  }

  while (client.connected() || client.available()) {
    String line = client.readStringUntil('\n');
    if (line == "\r" || line.length() == 0) break;
  }

  String payload = client.readString();
  client.stop();

  int curPos = payload.indexOf("\"current\":");
  if (curPos < 0) {
    wStatusMsg = "JSON ERR";
    return;
  }

  int dailyPos = payload.indexOf("\"daily\":");
  String curJson = (dailyPos > curPos) ? payload.substring(curPos, dailyPos) : payload.substring(curPos);

  float t = 0, fl = 0, h = 0, w = 0, wc = 0, iday = 1;
  bool gotTemp = extractJsonFloat(curJson, "\"temperature_2m\"", t);
  if (gotTemp) wData.tempC = t;
  if (extractJsonFloat(curJson, "\"apparent_temperature\"", fl)) wData.feelsC = fl;
  else wData.feelsC = wData.tempC;
  if (extractJsonFloat(curJson, "\"relative_humidity_2m\"", h)) wData.humidity = (int)h;
  if (extractJsonFloat(curJson, "\"wind_speed_10m\"", w)) wData.windKmh = w;
  if (extractJsonFloat(curJson, "\"weather_code\"", wc)) wData.wmoCode = (int)wc;
  if (extractJsonFloat(curJson, "\"is_day\"", iday)) wData.isDay = ((int)iday == 1);

  if (dailyPos >= 0) {
    String dailyJson = payload.substring(dailyPos);
    float mxT = wData.tempC, mnT = wData.tempC;
    if (extractJsonFloat(dailyJson, "\"temperature_2m_max\"", mxT)) wData.maxC = mxT;
    if (extractJsonFloat(dailyJson, "\"temperature_2m_min\"", mnT)) wData.minC = mnT;
  }

  if (gotTemp) {
    struct tm tInfo; bool isReal = false;
    getCurrentTimeStruct(tInfo, isReal);
    wData.syncHour = tInfo.tm_hour;
    wData.syncMin  = tInfo.tm_min;
    wData.hasLive = true;
    wData.lastFetchMs = millis();
    weatherPreviewIdx = 0;
    wStatusMsg = "LIVE";
  } else {
    wStatusMsg = "PARSE ERR";
  }
}

void initWeather() {
  for (int i = 0; i < 14; i++) {
    wRain[i] = { (float)random(4, 48), (float)random(26, 51), 1.4f + (random(0, 14) / 10.0f) };
  }
  weatherInitDone = true;
  if (WiFi.status() == WL_CONNECTED && (!wData.hasLive || millis() - wData.lastFetchMs > 300000)) {
    fetchLiveWeather();
  } else if (WiFi.status() != WL_CONNECTED && !wData.hasLive) {
    wStatusMsg = "NO WIFI";
  }
}

const char* getWeatherLabel(int code, bool isDay) {
  if (code == 0) return isDay ? "CLEAR" : "CLEAR NIGHT";
  if (code <= 2) return "CLOUDY";
  if (code == 3) return "OVERCAST";
  if (code <= 48) return "FOG";
  if (code <= 57) return "DRIZZLE";
  if (code <= 67 || (code >= 80 && code <= 82)) return "RAIN";
  if (code >= 71 && code <= 77) return "SNOW";
  if (code >= 95) return "STORM!";
  return "CLOUDY";
}

void drawCloudLayer(int cx, int cy, bool outlined) {
  if (outlined) {
    display.drawCircle(cx - 8, cy + 2, 5, SSD1306_WHITE);
    display.drawCircle(cx, cy - 2, 7, SSD1306_WHITE);
    display.drawCircle(cx + 8, cy + 2, 5, SSD1306_WHITE);
  } else {
    display.fillCircle(cx - 8, cy + 2, 6, SSD1306_WHITE);
    display.fillCircle(cx, cy - 2, 8, SSD1306_WHITE);
    display.fillCircle(cx + 9, cy + 2, 6, SSD1306_WHITE);
    display.fillRect(cx - 8, cy + 2, 18, 6, SSD1306_WHITE);
  }
}

void runWeatherMode() {
  if (!weatherInitDone) initWeather();
  if (btnPressed(BTN_LEFT))  { currentMode = MODE_MENU; return; }
  if (btnPressed(BTN_RIGHT)) { fetchLiveWeather(); }
  if (btnPressed(BTN_UP))    { weatherPreviewIdx = (weatherPreviewIdx + 6) % 7; }
  if (btnPressed(BTN_DOWN))  { weatherPreviewIdx = (weatherPreviewIdx + 1) % 7; }

  if (weatherPreviewIdx == 0 && WiFi.status() == WL_CONNECTED && (!wData.hasLive || (millis() - wData.lastFetchMs > 600000))) {
    static unsigned long lastAutoTryMs = 0;
    if (millis() - lastAutoTryMs > 15000) {
      lastAutoTryMs = millis();
      fetchLiveWeather();
    }
  }

  int code = wData.wmoCode;
  bool isDay = wData.isDay;
  float temp = wData.tempC, feels = wData.feelsC, mnC = wData.minC, mxC = wData.maxC;
  int hum = wData.humidity;
  float wind = wData.windKmh;

  if (weatherPreviewIdx > 0) {
    static const int PREV_CODES[6]   = { 0, 0, 2, 63, 95, 45 };
    static const bool PREV_DAY[6]    = { true, false, true, true, false, true };
    static const float PREV_TMP[6]   = { 33.0f, 25.0f, 28.0f, 24.0f, 22.0f, 19.0f };
    int p = weatherPreviewIdx - 1;
    code = PREV_CODES[p]; isDay = PREV_DAY[p]; temp = PREV_TMP[p];
    feels = temp + 2.0f; mnC = temp - 3.0f; mxC = temp + 2.0f;
  }

  unsigned long now = millis();
  float tSec = now / 1000.0f;

  display.clearDisplay();
  display.setTextSize(1); display.setTextColor(SSD1306_WHITE);

  display.fillCircle(5, 5, 2, SSD1306_WHITE);
  display.setCursor(10, 1); display.print(cfgCityName.substring(0, min(9, (int)cfgCityName.length())));

  display.setCursor(68, 1);
  if (weatherPreviewIdx > 0) {
    display.printf("PRV %d/6", weatherPreviewIdx);
  } else if (wData.hasLive) {
    display.printf("LIVE %02d:%02d", wData.syncHour, wData.syncMin);
  } else {
    display.print(wStatusMsg);
  }
  display.drawFastHLine(0, 10, 128, SSD1306_WHITE);

  const int wx = 26, wy = 32;
  if (code == 0 && isDay) {
    int coreR = 7 + ((now / 600) % 2);
    display.fillCircle(wx, wy, coreR, SSD1306_WHITE);
    display.drawCircle(wx, wy, coreR + 2, SSD1306_BLACK);
    for (int i = 0; i < 8; i++) {
      float a = tSec * 1.1f + i * 0.7854f;
      display.drawLine(wx + (int)(cos(a) * 11), wy + (int)(sin(a) * 11),
                       wx + (int)(cos(a) * 16), wy + (int)(sin(a) * 16), SSD1306_WHITE);
    }
  } else if (code == 0 && !isDay) {
    display.fillCircle(wx - 2, wy, 10, SSD1306_WHITE);
    display.fillCircle(wx + 3, wy - 3, 9, SSD1306_BLACK);
    if ((now / 320) % 2 == 0) drawPixelStar4(wx + 14, wy - 11, 2);
    if ((now / 480) % 2 == 1) drawPixelStar4(wx - 16, wy - 13, 2);
    drawPixelStar4(wx + 13, wy + 10, 1);
    drawPixelStar4(wx - 15, wy + 12, 1);
  } else if (code <= 3) {
    int d1 = (int)(sin(tSec * 1.2f) * 4.0f);
    int d2 = (int)(cos(tSec * 0.9f) * 5.0f);
    if (code <= 2) {
      if (isDay) display.fillCircle(wx - 11, wy - 9, 5, SSD1306_WHITE);
      else { display.fillCircle(wx - 11, wy - 9, 5, SSD1306_WHITE); display.fillCircle(wx - 9, wy - 11, 4, SSD1306_BLACK); }
    }
    drawCloudLayer(wx + d2 - 2, wy - 3, true);
    drawCloudLayer(wx + d1 + 2, wy + 4, false);
  } else if (code >= 45 && code <= 48) {
    for (int l = 0; l < 5; l++) {
      int lx = 6 + (int)(sin(tSec * 1.8f + l * 0.9f) * 6.0f);
      display.drawFastHLine(lx, 19 + l * 7, 34 - (l % 2) * 8, SSD1306_WHITE);
      display.drawFastHLine(lx + 2, 20 + l * 7, 26, SSD1306_WHITE);
    }
  } else {
    int drift = (int)(sin(tSec * 1.8f) * 3.0f);
    drawCloudLayer(wx + drift, 22, false);
    for (int i = 0; i < 14; i++) {
      wRain[i].y += wRain[i].spd;
      wRain[i].x -= 0.45f;
      if (wRain[i].y > 51 || wRain[i].x < 2) { wRain[i].y = 29; wRain[i].x = random(6, 48); }
      display.drawLine((int)wRain[i].x, (int)wRain[i].y, (int)wRain[i].x - 1, (int)wRain[i].y + 3, SSD1306_WHITE);
    }
    if (code >= 95 && ((now / 110) % 12 == 0)) {
      display.drawLine(wx + 2, 29, wx - 4, 39, SSD1306_WHITE);
      display.drawLine(wx - 4, 39, wx + 3, 39, SSD1306_WHITE);
      display.drawLine(wx + 3, 39, wx - 3, 50, SSD1306_WHITE);
    }
  }

  display.drawFastVLine(54, 11, 43, SSD1306_WHITE);

  display.setTextSize(2);
  display.setCursor(58, 13);
  display.printf("%2d", (int)round(temp));
  display.drawCircle(85, 15, 2, SSD1306_WHITE);
  display.setCursor(90, 13);
  display.print("C");

  const char* lbl = getWeatherLabel(code, isDay);
  display.fillRoundRect(58, 31, 67, 10, 2, SSD1306_WHITE);
  display.setTextSize(1);
  display.setTextColor(SSD1306_BLACK);
  int lblLen = strlen(lbl) * 6;
  display.setCursor(58 + (67 - lblLen) / 2, 32);
  display.print(lbl);

  display.setTextColor(SSD1306_WHITE);
  display.setCursor(58, 44);
  display.printf("H:%d%%", hum);
  display.setCursor(94, 44);
  display.printf("W:%d", (int)round(wind));

  display.drawFastHLine(0, 54, 128, SSD1306_WHITE);
  display.setCursor(2, 56);
  if (wData.hasLive || weatherPreviewIdx > 0) {
    display.printf("FL:%dC %d-%dC", (int)round(feels), (int)round(mnC), (int)round(mxC));
  } else {
    display.print("SET UP WIFI");
  }
  display.setCursor(86, 56);
  display.print("[R:UPD]");

  display.display();
}

// ============================================================================
//  MODULE 04: COUNTDOWN TIMER (HOLD U+D 2s TO SWITCH MINUTES/SECONDS)
// ============================================================================
FlipDigit cdDigits[4];
bool cdInitDone = false;
int cdEditUnit = 0; // 0 = MINUTES, 1 = SECONDS
unsigned long cdSetMs = 300000UL;    // Default 05:00
unsigned long cdTotalMs = 300000UL;
unsigned long cdRemainMs = 300000UL;
bool cdRunning = false;
bool cdFinished = false;
unsigned long cdLastTickMs = 0;

unsigned long cdChordStartMs = 0;
bool cdChordActive = false;
bool cdChordDone = false;
bool cdIgnoreRelease = false;
unsigned long cdLastRepeatMs = 0;

void adjustCountdownUnit(int delta) {
  unsigned long secLeft = (cdRemainMs + 999) / 1000;
  int mm = min(99, (int)(secLeft / 60));
  int ss = (int)(secLeft % 60);
  if (cdEditUnit == 0) {
    mm = (mm + delta + 100) % 100;
  } else {
    ss = (ss + delta + 60) % 60;
  }
  cdSetMs = ((unsigned long)mm * 60UL + (unsigned long)ss) * 1000UL;
  cdTotalMs = cdSetMs;
  cdRemainMs = cdSetMs;
  cdFinished = false;
}

void resetCountdownToSaved() {
  cdTotalMs = cdSetMs;
  cdRemainMs = cdSetMs;
  cdRunning = false;
  cdFinished = false;
  cdInitDone = false;
}

void runCountdownMode() {
  unsigned long now = millis();
  if (cdRunning) {
    unsigned long elapsed = now - cdLastTickMs;
    cdLastTickMs = now;
    if (elapsed >= cdRemainMs) { cdRemainMs = 0; cdRunning = false; cdFinished = true; }
    else cdRemainMs -= elapsed;
  }

  if (cdFinished) {
    if (btnPressed(BTN_LEFT)) { currentMode = MODE_MENU; return; }
    if (btnPressed(BTN_RIGHT) || btnPressed(BTN_UP) || btnPressed(BTN_DOWN)) {
      if (btnDown(BTN_UP) || btnDown(BTN_DOWN)) cdIgnoreRelease = true;
      resetCountdownToSaved();
      return;
    }

    int zVals[4] = { 0, 0, 0, 0 };
    updateFlipArray(cdDigits, zVals, cdInitDone);
    bool flash = ((now / 280) % 2 == 0);

    display.clearDisplay();
    if (flash) {
      display.fillRect(0, 0, 128, 10, SSD1306_WHITE);
      display.setTextColor(SSD1306_BLACK);
    } else {
      display.setTextColor(SSD1306_WHITE);
    }
    display.setTextSize(1);
    display.setCursor(2, 1); display.print("COUNTDOWN");
    display.setCursor(74, 1); display.print("TIME UP!");
    display.setTextColor(SSD1306_WHITE);
    display.drawFastHLine(0, 10, 128, SSD1306_WHITE);

    if (flash) drawFourFlipCardsAndColon(cdDigits, false, true);

    display.drawRect(4, 55, 94, 7, SSD1306_WHITE);
    display.setCursor(102, 55); display.print("END!");
    display.display();
    return;
  }

  if (btnPressed(BTN_LEFT)) {
    cdChordActive = false; cdChordDone = false; cdIgnoreRelease = false;
    currentMode = MODE_MENU;
    return;
  }

  if (btnHold(BTN_RIGHT, 700)) {
    resetCountdownToSaved();
  } else if (btnShortTap(BTN_RIGHT)) {
    if (cdRemainMs > 0) {
      cdRunning = !cdRunning;
      cdLastTickMs = now;
    }
  }

  int chordPct = 0;
  if (!cdRunning) {
    bool bothDown = (btnDown(BTN_UP) && btnDown(BTN_DOWN));
    if (bothDown) {
      if (!cdChordActive) {
        cdChordActive = true;
        cdChordStartMs = now;
        cdChordDone = false;
        cdIgnoreRelease = true;
      }
      unsigned long held = now - cdChordStartMs;
      chordPct = min(100, (int)((held * 100UL) / 2000UL));
      if (held >= 2000UL && !cdChordDone) {
        cdChordDone = true;
        cdEditUnit = 1 - cdEditUnit; // Toggle between 0 (MINUTES) and 1 (SECONDS)
      }
    } else {
      if (btnDown(BTN_UP) && !cdChordActive && (now - btns[BTN_UP].pressStartMs >= 450)) {
        if (now - cdLastRepeatMs >= 120) {
          cdLastRepeatMs = now;
          cdIgnoreRelease = true;
          adjustCountdownUnit(1);
        }
      } else if (btnDown(BTN_DOWN) && !cdChordActive && (now - btns[BTN_DOWN].pressStartMs >= 450)) {
        if (now - cdLastRepeatMs >= 120) {
          cdLastRepeatMs = now;
          cdIgnoreRelease = true;
          adjustCountdownUnit(-1);
        }
      }

      if (btnReleased(BTN_UP) && !cdIgnoreRelease) {
        adjustCountdownUnit(1);
      }
      if (btnReleased(BTN_DOWN) && !cdIgnoreRelease) {
        adjustCountdownUnit(-1);
      }

      if (!btnDown(BTN_UP) && !btnDown(BTN_DOWN)) {
        cdChordActive = false;
        cdChordDone = false;
        cdIgnoreRelease = false;
      }
    }
  }

  unsigned long secLeft = (cdRemainMs + 999) / 1000;
  int mm = min(99, (int)(secLeft / 60));
  int ss = (int)(secLeft % 60);
  int pct = (cdTotalMs > 0) ? (int)((cdRemainMs * 100UL) / cdTotalMs) : 0;

  int cdVals[4] = { mm / 10, mm % 10, ss / 10, ss % 10 };
  updateFlipArray(cdDigits, cdVals, cdInitDone);

  display.clearDisplay();
  display.setTextSize(1); display.setTextColor(SSD1306_WHITE);
  display.setCursor(2, 1);  display.print("COUNTDOWN");

  if (cdChordActive && !cdChordDone) {
    display.drawRect(74, 2, 50, 6, SSD1306_WHITE);
    display.fillRect(75, 3, (48 * chordPct) / 100, 4, SSD1306_WHITE);
  } else {
    display.setCursor(72, 1);
    if (cdRunning) display.print("RUNNING");
    else display.print((cdEditUnit == 0) ? "SET:MIN" : "SET:SEC");
  }
  display.drawFastHLine(0, 10, 128, SSD1306_WHITE);

  drawFourFlipCardsAndColon(cdDigits, cdRunning, true);

  if (!cdRunning) {
    if (cdEditUnit == 0) display.fillRect(4,  52, 53, 2, SSD1306_WHITE);
    else                 display.fillRect(71, 52, 53, 2, SSD1306_WHITE);
  }

  int barW = map(pct, 0, 100, 0, 92);
  display.drawRect(4, 55, 94, 7, SSD1306_WHITE);
  if (barW > 0) display.fillRect(5, 56, barW, 5, SSD1306_WHITE);
  display.setCursor(102, 55);
  display.printf("%3d%%", pct);

  display.display();
}

// ============================================================================
//  MODULE 05: PRECISION STOPWATCH (SPLIT-FLAP STYLE + 3 LAP MEMORY)
// ============================================================================
FlipDigit swDigits[4];
bool swInitDone = false;
bool swRunning = false;
bool swViewLaps = false;
unsigned long swAccumMs = 0, swLastMs = 0;
unsigned long swLaps[3] = {0, 0, 0};
int swLapCount = 0;
unsigned long swLapToastUntilMs = 0;

void runStopwatchMode() {
  unsigned long now = millis();
  if (swRunning) { swAccumMs += (now - swLastMs); swLastMs = now; }

  if (btnPressed(BTN_LEFT)) {
    if (swViewLaps) { swViewLaps = false; return; }
    currentMode = MODE_MENU;
    return;
  }

  if (swViewLaps) {
    if (btnPressed(BTN_UP) || btnPressed(BTN_RIGHT)) { swViewLaps = false; return; }
    display.clearDisplay();
    display.setTextSize(1); display.setTextColor(SSD1306_WHITE);
    display.setCursor(2, 1);  display.print("STOPWATCH LAPS");
    display.setCursor(92, 1); display.print("[L:OK]");
    display.drawFastHLine(0, 10, 128, SSD1306_WHITE);

    for (int i = 0; i < swLapCount; i++) {
      unsigned long l = swLaps[i];
      int y = 14 + i * 16;
      display.drawRoundRect(4, y, 120, 14, 2, SSD1306_WHITE);
      display.setCursor(10, y + 3);
      display.printf("LAP %d   %02lu:%02lu.%02lu", swLapCount - i, (l / 60000) % 100, (l / 1000) % 60, (l / 10) % 100);
    }
    display.display();
    return;
  }

  if (btnHold(BTN_RIGHT, 700)) {
    swRunning = false; swAccumMs = 0; swLapCount = 0;
    swLaps[0] = swLaps[1] = swLaps[2] = 0;
    swInitDone = false;
  } else if (btnShortTap(BTN_RIGHT)) {
    swRunning = !swRunning;
    swLastMs = now;
  }

  if (btnPressed(BTN_UP)) {
    if (swRunning) {
      swLaps[2] = swLaps[1]; swLaps[1] = swLaps[0]; swLaps[0] = swAccumMs;
      if (swLapCount < 3) swLapCount++;
      swLapToastUntilMs = now + 2200;
    } else if (swLapCount > 0) {
      swViewLaps = true;
      return;
    }
  }
  if (btnPressed(BTN_DOWN) && !swRunning) {
    swAccumMs = 0; swLapCount = 0;
    swLaps[0] = swLaps[1] = swLaps[2] = 0;
    swInitDone = false;
  }

  unsigned long cs = (swAccumMs / 10) % 100;
  unsigned long ss = (swAccumMs / 1000) % 60;
  unsigned long mm = (swAccumMs / 60000) % 100;

  int swVals[4] = { (int)(mm / 10), (int)(mm % 10), (int)(ss / 10), (int)(ss % 10) };
  updateFlipArray(swDigits, swVals, swInitDone);

  display.clearDisplay();
  display.setTextSize(1); display.setTextColor(SSD1306_WHITE);
  display.setCursor(2, 1);

  if (now < swLapToastUntilMs && swLapCount > 0) {
    unsigned long l = swLaps[0];
    display.printf("L%d %02lu:%02lu.%02lu", swLapCount, (l / 60000) % 100, (l / 1000) % 60, (l / 10) % 100);
  } else {
    display.print("STOPWATCH");
  }

  display.setCursor(74, 1);
  if (swRunning) display.print("RUN[U:LP]");
  else if (swLapCount > 0) display.print("U:LAPS");
  else if (swAccumMs > 0) display.print("PAUSED");
  else display.print("READY");
  display.drawFastHLine(0, 10, 128, SSD1306_WHITE);

  drawFourFlipCardsAndColon(swDigits, swRunning, true);

  int csW = map((int)cs, 0, 99, 2, 92);
  display.drawRect(4, 55, 94, 7, SSD1306_WHITE);
  display.fillRect(5, 56, csW, 5, SSD1306_WHITE);
  display.setCursor(102, 55);
  display.printf(".%02lu", cs);

  display.display();
}

// ============================================================================
//  MODULE 06: 2.4GHz RF RADAR & SPECTRUM ANALYZER
// ============================================================================
#define MAX_APS 12
APInfo apList[MAX_APS];
int apCount = 0, chLoad[14] = {0};
float radarAngle = 0.0f; bool scanInProgress = false; unsigned long lastScanStartMs = 0;

void startAsyncRFScan() { WiFi.mode(WIFI_STA); WiFi.scanNetworks(true); scanInProgress = true; lastScanStartMs = millis(); }

void runRadarMode() {
  if (btnPressed(BTN_LEFT))  { WiFi.scanDelete(); scanInProgress = false; currentMode = MODE_MENU; return; }
  if (btnPressed(BTN_RIGHT)) startAsyncRFScan();

  int res = WiFi.scanComplete();
  if (res >= 0) {
    apCount = min(res, MAX_APS); memset(chLoad, 0, sizeof(chLoad));
    for (int i = 0; i < res; i++) {
      int c = WiFi.channel(i); if (c >= 1 && c <= 13) chLoad[c]++;
      if (i < MAX_APS) {
        String s = WiFi.SSID(i); if (s.length() == 0) s = "<HIDDEN>";
        strncpy(apList[i].ssid, s.c_str(), 13); apList[i].ssid[13] = '\0';
        apList[i].rssi = WiFi.RSSI(i); apList[i].ch = c;
      }
    }
    WiFi.scanDelete(); scanInProgress = false; lastScanStartMs = millis();
  } else if (!scanInProgress && (millis() - lastScanStartMs > 4500)) startAsyncRFScan();

  radarAngle += 0.14f; if (radarAngle > 6.28318f) radarAngle -= 6.28318f;
  display.clearDisplay();
  display.setTextSize(1); display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  if (apCount > 0) display.printf("AP:%02d %.11s %ld", apCount, apList[0].ssid, (long)apList[0].rssi);
  else display.print("RF 2.4G SCANNING...");
  display.drawFastHLine(0, 9, 128, SSD1306_WHITE);

  const int rcx = 28, rcy = 37, rMax = 24;
  display.drawCircle(rcx, rcy, rMax, SSD1306_WHITE); display.drawCircle(rcx, rcy, rMax / 2, SSD1306_WHITE);
  display.drawFastHLine(rcx - rMax, rcy, rMax * 2, SSD1306_WHITE); display.drawFastVLine(rcx, rcy - rMax, rMax * 2, SSD1306_WHITE);
  display.drawLine(rcx, rcy, rcx + (int)(cos(radarAngle) * rMax), rcy + (int)(sin(radarAngle) * rMax), SSD1306_WHITE);
  for (int i = 0; i < apCount; i++) {
    float ang = (apList[i].ch / 13.0f) * 6.28318f + (i * 0.4f);
    int dist = map(constrain(apList[i].rssi, -95, -30), -30, -95, 3, rMax - 2);
    display.fillCircle(rcx + (int)(cos(ang) * dist), rcy + (int)(sin(ang) * dist), 1, SSD1306_WHITE);
  }
  display.setCursor(62, 12); display.print("CH 1..13");
  for (int ch = 1; ch <= 13; ch++) {
    int bx = 60 + (ch - 1) * 5, h = min(36, chLoad[ch] * 7 + (chLoad[ch] > 0 ? 3 : 1));
    display.fillRect(bx, 58 - h, 3, h, SSD1306_WHITE);
  }
  display.drawFastHLine(60, 59, 65, SSD1306_WHITE);
  if (scanInProgress) display.fillCircle(124, 15, 2, ((millis() / 150) % 2) ? SSD1306_WHITE : SSD1306_BLACK);
  display.display();
}

// ============================================================================
//  MODULE 07: 7 ANIMATED WALLPAPERS + OPTIONAL CLOCK OVERLAY
// ============================================================================
int wallMode = 0;
bool wallShowClock = true;
unsigned long wallToastUntilMs = 0;

int8_t mtxY[21];
#define NUM_WARP 26
WarpStar warp[NUM_WARP];
float netherPhase = 0.0f;
float cubeAngX = 0, cubeAngY = 0, cubeAngZ = 0;
#define GOL_W 64
#define GOL_H 32
uint8_t golGrid[GOL_H][GOL_W], golNext[GOL_H][GOL_W];
unsigned long lastGolStepMs = 0;
int lisA = 3, lisB = 2; float lisPhase = 0;

void seedGameOfLife() {
  for (int y = 0; y < GOL_H; y++)
    for (int x = 0; x < GOL_W; x++)
      golGrid[y][x] = (random(0, 100) < 28) ? 1 : 0;
}

void stepGameOfLife() {
  int alive = 0;
  for (int y = 0; y < GOL_H; y++) {
    for (int x = 0; x < GOL_W; x++) {
      int n = 0;
      for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++)
          if (dx != 0 || dy != 0) n += golGrid[(y + dy + GOL_H) % GOL_H][(x + dx + GOL_W) % GOL_W];
      golNext[y][x] = golGrid[y][x] ? ((n == 2 || n == 3) ? 1 : 0) : ((n == 3) ? 1 : 0);
      alive += golNext[y][x];
    }
  }
  memcpy(golGrid, golNext, sizeof(golGrid));
  if (alive < 15) seedGameOfLife();
}

void drawWireCube(float scale, float ax, float ay, float az) {
  static const float verts[8][3] = { {-1,-1,-1},{1,-1,-1},{1,1,-1},{-1,1,-1},{-1,-1,1},{1,-1,1},{1,1,1},{-1,1,1} };
  static const uint8_t edges[12][2] = { {0,1},{1,2},{2,3},{3,0},{4,5},{5,6},{6,7},{7,4},{0,4},{1,5},{2,6},{3,7} };
  int px[8], py[8];
  float cx = cos(ax), sx = sin(ax), cy = cos(ay), sy = sin(ay), cz = cos(az), sz = sin(az);
  for (int i = 0; i < 8; i++) {
    float x = verts[i][0], y = verts[i][1], z = verts[i][2];
    float y1 = y * cx - z * sx, z1 = y * sx + z * cx;
    float x2 = x * cy + z1 * sy, z2 = -x * sy + z1 * cy;
    float x3 = x2 * cz - y1 * sz, y3 = x2 * sz + y1 * cz;
    float f = (scale * 2.2f) / (3.2f + z2);
    px[i] = 64 + (int)(x3 * f); py[i] = 32 + (int)(y3 * f);
  }
  for (int i = 0; i < 12; i++) display.drawLine(px[edges[i][0]], py[edges[i][0]], px[edges[i][1]], py[edges[i][1]], SSD1306_WHITE);
}

void initWallpapers() {
  for (int i = 0; i < 21; i++) mtxY[i] = random(-20, 64);
  for (int i = 0; i < NUM_WARP; i++) warp[i] = { (float)random(-60, 61), (float)random(-30, 31), (float)random(5, 60) };
  seedGameOfLife();
  wallToastUntilMs = millis() + 1800;
}

void runWallpaperMode() {
  static const char* WALL_NAMES[7] = {
    "01 NETHER VORTEX", "02 MATRIX RAIN", "03 WARP STARS",
    "04 CYBER WAVES", "05 HYPER-CUBE", "06 GAME OF LIFE", "07 LISSAJOUS"
  };

  if (btnPressed(BTN_LEFT)) { currentMode = MODE_MENU; return; }
  if (btnPressed(BTN_UP))   { wallMode = (wallMode + 6) % 7; wallToastUntilMs = millis() + 1600; }
  if (btnPressed(BTN_DOWN)) { wallMode = (wallMode + 1) % 7; wallToastUntilMs = millis() + 1600; }
  if (btnHold(BTN_RIGHT, 700)) {
    wallShowClock = !wallShowClock;
    wallToastUntilMs = millis() + 1200;
  }

  display.clearDisplay();
  float tSec = millis() / 1000.0f;

  switch (wallMode) {
    case 0:
      netherPhase += (btnShortTap(BTN_RIGHT) ? 0.5f : 0.14f);
      drawNetherFrame(netherPhase, false, 0);
      break;

    case 1:
      display.setTextSize(1); display.setTextColor(SSD1306_WHITE);
      for (int c = 0; c < 21; c++) {
        mtxY[c] += (btnDown(BTN_RIGHT) ? 4 : 2);
        if (mtxY[c] > 80) mtxY[c] = random(-24, 0);
        for (int t = 0; t < 4; t++) {
          int cy = mtxY[c] - t * 8;
          if (cy >= 0 && cy < 64) {
            display.setCursor(c * 6, cy);
            display.print((char)('0' + ((c + cy / 8 + (int)(tSec * 8)) % 10)));
          }
        }
      }
      break;

    case 2:
      for (int i = 0; i < NUM_WARP; i++) {
        warp[i].z -= (btnDown(BTN_RIGHT) ? 2.8f : 1.1f);
        if (warp[i].z <= 1.0f) warp[i] = { (float)random(-60, 61), (float)random(-30, 31), 58.0f };
        int sx = 64 + (int)((warp[i].x / warp[i].z) * 40.0f);
        int sy = 32 + (int)((warp[i].y / warp[i].z) * 40.0f);
        int ox = 64 + (int)((warp[i].x / (warp[i].z + 3.5f)) * 40.0f);
        int oy = 32 + (int)((warp[i].y / (warp[i].z + 3.5f)) * 40.0f);
        if (sx >= 0 && sx < 128 && sy >= 0 && sy < 64) display.drawLine(ox, oy, sx, sy, SSD1306_WHITE);
      }
      break;

    case 3:
      for (int row = 0; row < 5; row++) {
        int baseY = 18 + row * 10;
        int prevX = 0, prevY = baseY;
        for (int x = 0; x <= 128; x += 6) {
          int wy = baseY + (int)(sin(x * 0.09f + tSec * (2.2f + row * 0.4f) + row) * (5 + row));
          if (x > 0) display.drawLine(prevX, prevY, x, wy, SSD1306_WHITE);
          prevX = x; prevY = wy;
        }
      }
      break;

    case 4:
      if (btnShortTap(BTN_RIGHT)) { cubeAngX += 0.6f; cubeAngY += 0.9f; }
      cubeAngX += 0.03f; cubeAngY += 0.045f; cubeAngZ += 0.02f;
      drawWireCube(26.0f, cubeAngX, cubeAngY, cubeAngZ);
      drawWireCube(13.0f, -cubeAngX * 1.4f, -cubeAngY * 1.2f, cubeAngZ);
      break;

    case 5:
      if (btnShortTap(BTN_RIGHT)) seedGameOfLife();
      if (millis() - lastGolStepMs > 80) { lastGolStepMs = millis(); stepGameOfLife(); }
      for (int y = 0; y < GOL_H; y++)
        for (int x = 0; x < GOL_W; x++)
          if (golGrid[y][x]) display.fillRect(x * 2, y * 2, 2, 2, SSD1306_WHITE);
      break;

    case 6: {
      if (btnShortTap(BTN_RIGHT)) { lisA = random(1, 8); lisB = random(1, 8); if (lisA == lisB) lisB++; }
      lisPhase += 0.05f;
      int prevX = 0, prevY = 0;
      for (int i = 0; i <= 110; i++) {
        float t = (i / 110.0f) * 6.28318f;
        int lx = 64 + (int)(54.0f * sin(lisA * t + lisPhase));
        int ly = 32 + (int)(25.0f * sin(lisB * t));
        if (i > 0) display.drawLine(prevX, prevY, lx, ly, SSD1306_WHITE);
        prevX = lx; prevY = ly;
      }
      break;
    }
  }

  if (wallShowClock) {
    struct tm tInfo; bool isReal = false;
    getCurrentTimeStruct(tInfo, isReal);
    display.fillRoundRect(88, 51, 38, 12, 2, SSD1306_BLACK);
    display.drawRoundRect(88, 51, 38, 12, 2, SSD1306_WHITE);
    display.setTextSize(1); display.setTextColor(SSD1306_WHITE);
    display.setCursor(92, 53);
    display.printf("%02d:%02d", tInfo.tm_hour, tInfo.tm_min);
  }

  if (millis() < wallToastUntilMs) {
    display.fillRect(0, 0, 128, 10, SSD1306_BLACK);
    display.drawFastHLine(0, 10, 128, SSD1306_WHITE);
    display.setTextSize(1); display.setTextColor(SSD1306_WHITE);
    display.setCursor(2, 1); display.print(WALL_NAMES[wallMode]);
  }
  display.display();
}

// ============================================================================
//  MODULE 08: CAPTIVE PORTAL WI-FI + WEB SETUP SERVER
// ============================================================================
char portalPass[9] = "";          // 8 random digits, regenerated each time the portal opens
bool portalRoutesReady = false;

// Reject other networks (e.g. home Wi-Fi); the portal is served only over its own AP
bool fromPortalAP() {
  if (webServer.client().localIP() == WiFi.softAPIP()) return true;
  webServer.send(403, "text/plain", "Forbidden");
  return false;
}

void handlePortalRoot() {
  if (!fromPortalAP()) return;
  webServer.send_P(200, "text/html", PORTAL_HTML);
}

void handlePortalStatus() {
  if (!fromPortalAP()) return;
  struct tm tInfo; bool isReal = false;
  getCurrentTimeStruct(tInfo, isReal);
  char timeBuf[24];
  snprintf(timeBuf, sizeof(timeBuf), "%04d-%02d-%02d %02d:%02d:%02d",
           tInfo.tm_year + 1900, tInfo.tm_mon + 1, tInfo.tm_mday,
           tInfo.tm_hour, tInfo.tm_min, tInfo.tm_sec);

  String json = "{";
  json += "\"time\":\"" + String(timeBuf) + "\",";
  json += "\"connected\":" + String(WiFi.status() == WL_CONNECTED ? "true" : "false") + ",";
  json += "\"ssid\":\"" + cfgWifiSSID + "\",";
  json += "\"ip\":\"" + WiFi.localIP().toString() + "\",";
  json += "\"tz\":" + String(tzOffsetHours) + ",";
  json += "\"h24\":" + String(use24Hour ? "true" : "false") + ",";
  json += "\"city\":\"" + cfgCityName + "\",";
  json += "\"lat\":" + String(cfgLat, 4) + ",";
  json += "\"lon\":" + String(cfgLon, 4) + ",";
  json += "\"aps\":[";
  int n = WiFi.scanComplete();
  if (n > 0) {
    int limit = min(n, 8);
    for (int i = 0; i < limit; i++) {
      if (i > 0) json += ",";
      String s = WiFi.SSID(i); s.replace("\"", "");
      json += "\"" + s + "\"";
    }
  }
  json += "]}";
  webServer.send(200, "application/json", json);
}

void handlePortalSaveWifi() {
  if (!fromPortalAP()) return;
  if (webServer.hasArg("ssid")) {
    cfgWifiSSID = webServer.arg("ssid");
    cfgWifiPass = webServer.arg("pass");
    prefs.putString("w_ssid", cfgWifiSSID);
    prefs.putString("w_pass", cfgWifiPass);
    WiFi.begin(cfgWifiSSID.c_str(), cfgWifiPass.c_str());
  }
  webServer.send(200, "text/plain", "OK");
}

void handlePortalSetTime() {
  if (!fromPortalAP()) return;
  if (webServer.hasArg("tz")) {
    tzOffsetHours = constrain(webServer.arg("tz").toInt(), -12, 14);
    prefs.putInt("tz", tzOffsetHours);
  }
  if (webServer.hasArg("h24")) {
    use24Hour = (webServer.arg("h24") == "1");
    prefs.putBool("h24", use24Hour);
  }
  applyTimezone();

  if (webServer.hasArg("epoch") && webServer.arg("epoch").length() > 5) {
    time_t ep = (time_t)strtoul(webServer.arg("epoch").c_str(), nullptr, 10);
    setManualEpoch(ep);
  } else if (webServer.hasArg("dt") && webServer.arg("dt").length() >= 16) {
    String dt = webServer.arg("dt");
    int yr = dt.substring(0, 4).toInt();
    int mo = dt.substring(5, 7).toInt();
    int dy = dt.substring(8, 10).toInt();
    int hr = dt.substring(11, 13).toInt();
    int mn = dt.substring(14, 16).toInt();
    setManualLocalDateTime(yr, mo, dy, hr, mn, 0);
  }
  webServer.send(200, "text/plain", "OK");
}

void handlePortalSetWeather() {
  if (!fromPortalAP()) return;
  if (webServer.hasArg("city")) {
    cfgCityName = webServer.arg("city");
    cfgCityName.toUpperCase();
    if (cfgCityName.length() > 12) cfgCityName = cfgCityName.substring(0, 12);
    prefs.putString("w_city", cfgCityName);
  }
  if (webServer.hasArg("lat")) { cfgLat = webServer.arg("lat").toFloat(); prefs.putFloat("w_lat", cfgLat); }
  if (webServer.hasArg("lon")) { cfgLon = webServer.arg("lon").toFloat(); prefs.putFloat("w_lon", cfgLon); }
  wData.hasLive = false;
  webServer.send(200, "text/plain", "OK");
}

void handleCaptiveRedirect() {
  if (!fromPortalAP()) return;
  webServer.sendHeader("Location", "http://192.168.4.1/", true);
  webServer.send(302, "text/plain", "");
}

void startCaptivePortal() {
  WiFi.mode(WIFI_AP_STA);
  snprintf(portalPass, sizeof(portalPass), "%08lu", (unsigned long)(esp_random() % 100000000UL));
  WiFi.softAP("MONOLITH-C3", portalPass);
  WiFi.scanNetworks(true);

  dnsServer.start(53, "*", WiFi.softAPIP());
  if (!portalRoutesReady) {
    webServer.on("/", HTTP_GET, handlePortalRoot);
    webServer.on("/status", HTTP_GET, handlePortalStatus);
    webServer.on("/savewifi", HTTP_POST, handlePortalSaveWifi);
    webServer.on("/settime", HTTP_POST, handlePortalSetTime);
    webServer.on("/setweather", HTTP_POST, handlePortalSetWeather);
    webServer.on("/generate_204", HTTP_GET, handleCaptiveRedirect);
    webServer.on("/hotspot-detect.html", HTTP_GET, handleCaptiveRedirect);
    webServer.on("/connecttest.txt", HTTP_GET, handleCaptiveRedirect);
    webServer.onNotFound(handleCaptiveRedirect);
    portalRoutesReady = true;
  }
  webServer.begin();
  portalActive = true;
}

void stopCaptivePortal() {
  dnsServer.stop();
  webServer.stop();
  WiFi.scanDelete();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  if (cfgWifiSSID.length() > 0 && WiFi.status() != WL_CONNECTED) {
    WiFi.begin(cfgWifiSSID.c_str(), cfgWifiPass.c_str());
  }
  portalActive = false;
}

void runPortalMode() {
  if (!portalActive) startCaptivePortal();
  dnsServer.processNextRequest();
  webServer.handleClient();

  if (btnPressed(BTN_LEFT)) {
    stopCaptivePortal();
    currentMode = MODE_MENU;
    return;
  }

  display.clearDisplay();
  display.setTextSize(1); display.setTextColor(SSD1306_WHITE);
  display.setCursor(2, 1); display.print("CAPTIVE PORTAL ON");
  display.drawFastHLine(0, 10, 128, SSD1306_WHITE);

  display.setCursor(2, 13); display.print("WIFI : MONOLITH-C3");
  display.setCursor(2, 21); display.printf("PASS : %s", portalPass);
  display.setCursor(2, 29); display.print("IP   : 192.168.4.1");
  display.setCursor(2, 37); display.printf("USERS: %d CONNECTED", WiFi.softAPgetStationNum());
  display.setCursor(2, 45);
  if (WiFi.status() == WL_CONNECTED) display.printf("NET  : %.14s", cfgWifiSSID.c_str());
  else display.print("NET  : OFFLINE");

  display.setCursor(2, 56); display.print("[L: CLOSE & BACK]");
  display.display();
}

// ============================================================================
//  MAIN LAUNCHER / BRUTALIST DOCK MENU
// ============================================================================
void runMenuMode() {
  if (btnPressed(BTN_UP))   menuIndex = (menuIndex + MENU_ITEM_COUNT - 1) % MENU_ITEM_COUNT;
  if (btnPressed(BTN_DOWN)) menuIndex = (menuIndex + 1) % MENU_ITEM_COUNT;
  if (btnPressed(BTN_RIGHT)) {
    btns[BTN_RIGHT].holdTriggered = true; // this press was consumed by the menu
    switch (menuIndex) {
      case 0: currentMode = MODE_CLOCK;     clockInitDone = false; clockEditMode = false; break;
      case 1: currentMode = MODE_MOCHI;     initMochi(); break;
      case 2: currentMode = MODE_WEATHER;   initWeather(); break;
      case 3: currentMode = MODE_COUNTDOWN; cdInitDone = false; cdChordActive = false; cdIgnoreRelease = false; break;
      case 4: currentMode = MODE_STOPWATCH; swInitDone = false; swViewLaps = false; break;
      case 5: currentMode = MODE_RADAR;     startAsyncRFScan(); break;
      case 6: currentMode = MODE_WALLPAPER; initWallpapers(); break;
      case 7: currentMode = MODE_PORTAL;    startCaptivePortal(); break;
    }
    return;
  }

  display.clearDisplay();
  display.setTextSize(1); display.setTextColor(SSD1306_WHITE);

  struct tm tInfo; bool isReal = false;
  getCurrentTimeStruct(tInfo, isReal);

  display.setCursor(2, 1);  display.print("MONOLITH-C3");
  display.setCursor(76, 1); display.printf("%02d:%02d", tInfo.tm_hour, tInfo.tm_min);
  if (WiFi.status() == WL_CONNECTED) {
    display.fillRect(114, 5, 2, 3, SSD1306_WHITE);
    display.fillRect(117, 3, 2, 5, SSD1306_WHITE);
    display.fillRect(120, 1, 2, 7, SSD1306_WHITE);
  } else {
    display.setCursor(112, 1); display.print("--");
  }
  display.drawFastHLine(0, 10, 128, SSD1306_WHITE);

  int startIdx = max(0, min(menuIndex - 1, MENU_ITEM_COUNT - 3));
  for (int i = 0; i < 3; i++) {
    int idx = startIdx + i;
    int y = 13 + i * 17;
    if (idx == menuIndex) {
      display.fillRoundRect(2, y, 120, 15, 2, SSD1306_WHITE);
      display.setTextColor(SSD1306_BLACK);
      display.setCursor(6, y + 4); display.print(MENU_TITLES[idx]);
      display.setTextColor(SSD1306_WHITE);
    } else {
      display.drawRoundRect(2, y, 120, 15, 2, SSD1306_WHITE);
      display.setCursor(6, y + 4); display.print(MENU_TITLES[idx]);
    }
  }

  display.drawFastVLine(125, 13, 49, SSD1306_WHITE);
  int thumbY = 13 + (menuIndex * 39) / (MENU_ITEM_COUNT - 1);
  display.fillRect(124, thumbY, 3, 10, SSD1306_WHITE);
  display.display();
}

// ============================================================================
//  FACTORY RESET (HOLD PIN_BTN_LEFT / GPIO 21 FOR 5 SECONDS)
// ============================================================================
void performFactoryReset() {
  if (portalActive) {
    dnsServer.stop();
    webServer.stop();
    WiFi.softAPdisconnect(true);
  }

  prefs.clear();
  prefs.end();

  WiFi.mode(WIFI_STA);
  delay(50);
  WiFi.disconnect(true, true);

  struct timeval tv = { 0, 0 };
  settimeofday(&tv, nullptr);

  display.clearDisplay();
  display.fillRect(4, 14, 120, 36, SSD1306_WHITE);
  display.setTextColor(SSD1306_BLACK);
  display.setTextSize(1);
  display.setCursor(16, 22); display.print("FACTORY RESET OK");
  display.setCursor(14, 34); display.print("RESTARTING...");
  display.display();

  delay(1500);
  ESP.restart();
}

bool handleFactoryResetHold() {
  if (btns[BTN_LEFT].stable == LOW) {
    unsigned long holdMs = millis() - btns[BTN_LEFT].pressStartMs;

    if (holdMs >= 5000UL) {
      performFactoryReset();
      return true;
    }

    if (holdMs >= 1500UL) {
      int pct = (int)(((holdMs - 1500UL) * 100UL) / 3500UL);
      int secLeft = (int)((5000UL - holdMs + 999UL) / 1000UL);

      display.clearDisplay();
      display.drawRect(4, 6, 120, 52, SSD1306_WHITE);
      display.fillRect(4, 6, 120, 12, SSD1306_WHITE);
      display.setTextSize(1);
      display.setTextColor(SSD1306_BLACK);
      display.setCursor(16, 8);
      display.print("! FACTORY RESET !");

      display.setTextColor(SSD1306_WHITE);
      display.setCursor(12, 24);
      display.printf("HOLD: %d sec", secLeft);
      display.setCursor(12, 34);
      display.print("RELEASE TO CANCEL");

      display.drawRect(12, 46, 104, 7, SSD1306_WHITE);
      display.fillRect(13, 47, (102 * pct) / 100, 5, SSD1306_WHITE);
      display.display();
      return true;
    }
  }
  return false;
}

// ============================================================================
//  SETUP & MAIN LOOP
// ============================================================================
void setup() {
  Serial.begin(115200);
  initButtons();

  prefs.begin("monolith", false);
  tzOffsetHours = prefs.getInt("tz", 7);
  use24Hour     = prefs.getBool("h24", true);
  mochiAutoLife = prefs.getBool("m_auto", true);
  cfgWifiSSID   = prefs.getString("w_ssid", "");
  cfgWifiPass   = prefs.getString("w_pass", "");
  cfgCityName   = prefs.getString("w_city", "JAKARTA");
  cfgLat        = prefs.getFloat("w_lat", -6.2088f);
  cfgLon        = prefs.getFloat("w_lon", 106.8456f);

  applyTimezone();

  Wire.begin(PIN_SDA, PIN_SCL);
  Wire.setClock(400000);

  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3D)) {
      for (;;) delay(100);
    }
  }

  if (cfgWifiSSID.length() > 0) {
    WiFi.mode(WIFI_STA);
    WiFi.begin(cfgWifiSSID.c_str(), cfgWifiPass.c_str());
  }

  playNetherBoot();

  if (WiFi.status() == WL_CONNECTED) triggerTimeSync();
  randomSeed(esp_random());
}

void loop() {
  updateButtons();

  if (handleFactoryResetHold()) {
    delay(12);
    return;
  }

  if (currentMode != MODE_RADAR && currentMode != MODE_PORTAL && WiFi.status() == WL_CONNECTED && !ntpSynced) {
    static unsigned long lastNtpTrigger = 0;
    if (millis() - lastNtpTrigger > 5000) {
      lastNtpTrigger = millis();
      triggerTimeSync();
      time_t now = time(nullptr);
      if (now > 1700000000) ntpSynced = true;
    }
  }

  switch (currentMode) {
    case MODE_MENU:      runMenuMode();      break;
    case MODE_CLOCK:     runClockMode();     break;
    case MODE_MOCHI:     runMochiMode();     break;
    case MODE_WEATHER:   runWeatherMode();   break;
    case MODE_COUNTDOWN: runCountdownMode(); break;
    case MODE_STOPWATCH: runStopwatchMode(); break;
    case MODE_RADAR:     runRadarMode();     break;
    case MODE_WALLPAPER: runWallpaperMode(); break;
    case MODE_PORTAL:    runPortalMode();    break;
    default:             currentMode = MODE_MENU; break;
  }

  delay(12);
}