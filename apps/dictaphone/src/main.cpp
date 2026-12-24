// Cardputer dictaphone: 16 kHz mono 16-bit WAV on microSD. Offline. BtnA = record start/stop.
#include <M5Cardputer.h>
#include <shared_volume.h>
#include <launcher_return.h>
#include <shared_settings.h>
#include <Preferences.h>
#include <SD.h>
#include <SPI.h>
#include <WiFi.h>
#include <WebServer.h>
#include <vector>
#include <algorithm>
#include <time.h>
#include "dict_wav.h"

static const int SR = 16000, CH = 4096, NB = 4;   // 256 ms chunks: tolerant to slow SD writes
static int16_t mb[NB][CH];
static int mi = 0, submitted = 0;

enum State { LIST, REC, PLAY, CONFIRM, EXPORT };
static State st = LIST;
static uint16_t BG, FG, OR, DIM;
static Preferences prefs;
static bool sdOk = false;
static uint32_t counter = 0;
static String statusMsg;
static WebServer server(80);

struct Rec { String name; uint32_t size; };
static std::vector<Rec> recs; static int sel = 0;

static File wf, pf; static uint32_t dataBytes = 0, recStartMs = 0; static int level = 0; static String recName;
static int volume = 200;
static int16_t pb[3][2048]; static int pi = 0; static uint32_t playLeft = 0;
static unsigned long lastDraw = 0;

static bool timeValid() { return time(nullptr) > 1700000000; }
static String readCfg(const char* key) {
  File f = SD.open("/dictaphone.cfg"); String v;
  while (f && f.available()) { String l = f.readStringUntil('\n'); l.trim(); if (l.startsWith(String(key) + "=")) { v = l.substring(strlen(key) + 1); break; } }
  if (f) f.close(); return v;
}
// Wi-Fi: the launcher's network (Settings); else /dictaphone.cfg on the card (ssid=, pass=). tz= from the file. Wi-Fi is off otherwise.
static void syncTime() {
  String ssid, pass, tz = readCfg("tz");
  settings::wifiOr(ssid, pass, readCfg("ssid"), readCfg("pass"));
  if (!ssid.length()) { statusMsg = "NO WIFI: LAUNCHER > S"; return; }
  WiFi.mode(WIFI_STA); WiFi.begin(ssid.c_str(), pass.c_str());
  unsigned long t0 = millis(); while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) delay(100);
  if (WiFi.status() == WL_CONNECTED) {
    configTzTime(tz.length() ? tz.c_str() : "UTC0", "pool.ntp.org", "time.google.com");
    t0 = millis(); while (!timeValid() && millis() - t0 < 8000) delay(100);
  }
  WiFi.disconnect(true); WiFi.mode(WIFI_OFF);
  statusMsg = timeValid() ? "TIME OK" : "TIME FAILED";
  if (timeValid() && M5.Rtc.isEnabled()) { time_t t = time(nullptr); struct tm tm; gmtime_r(&t, &tm); M5.Rtc.setDateTime(&tm); }
}

static void scan() {
  recs.clear(); File d = SD.open("/rec");
  if (d) { for (File f = d.openNextFile(); f; f = d.openNextFile()) { String n = f.name(); if (n.endsWith(".wav")) recs.push_back({n, (uint32_t)f.size()}); f.close(); } d.close(); }
  std::sort(recs.begin(), recs.end(), [](const Rec& a, const Rec& b) { return a.name > b.name; });
  if (sel >= (int)recs.size()) sel = recs.empty() ? 0 : recs.size() - 1;
}

static void micOn() { M5Cardputer.Speaker.end(); settings::applyMic(); M5Cardputer.Mic.begin(); submitted = 0; mi = 0; }   // gain: launcher Settings
static void spkOn() { M5Cardputer.Mic.end(); M5Cardputer.Speaker.begin(); vol::apply(volume); }

static void startRec() {
  if (!sdOk) { statusMsg = "NO SD CARD"; return; }
  SD.mkdir("/rec");
  if (timeValid()) { char b[24]; time_t t = time(nullptr); struct tm tm; localtime_r(&t, &tm); strftime(b, sizeof b, "%Y%m%d_%H%M%S.wav", &tm); recName = b; }
  else { counter++; prefs.putUInt("ctr", counter); char b[24]; snprintf(b, sizeof b, "rec_%04lu.wav", (unsigned long)counter); recName = b; }
  wf = SD.open("/rec/" + recName, FILE_WRITE);
  if (!wf) { statusMsg = "SD WRITE FAILED"; return; }
  uint8_t h[dwav::HEADER_SIZE]; dwav::header(h, 0, SR); wf.write(h, sizeof h);
  dataBytes = 0; recStartMs = millis(); level = 0; statusMsg = "";
  micOn(); st = REC;
}

static void stopRec() {
  M5Cardputer.Mic.end();
  uint8_t h[dwav::HEADER_SIZE]; dwav::header(h, dataBytes, SR);
  wf.seek(0); wf.write(h, sizeof h); wf.close();   // finalise sizes in the header
  statusMsg = "SAVED"; scan(); sel = 0; st = LIST;
}

static void recPump() {
  if (!M5Cardputer.Mic.isEnabled()) return;
  if (M5Cardputer.Mic.record(mb[mi], CH, SR)) {
    if (submitted >= 2) {
      int16_t* done = mb[(mi + NB - 2) % NB];
      level = dwav::peakPercent(done, CH);
      size_t w = wf.write((const uint8_t*)done, CH * 2);
      dataBytes += w;
      if (w != CH * 2) { statusMsg = "SD FULL"; stopRec(); return; }
    }
    mi = (mi + 1) % NB; submitted++;
  }
}

static void startPlay() {
  if (recs.empty()) return;
  pf = SD.open("/rec/" + recs[sel].name); if (!pf) return;
  pf.seek(dwav::HEADER_SIZE); playLeft = pf.size() > 44 ? pf.size() - 44 : 0; pi = 0;
  spkOn(); st = PLAY;
}
static void stopPlay() { M5Cardputer.Speaker.stop(); pf.close(); st = LIST; }
static void playPump() {
  if (M5Cardputer.Speaker.isPlaying(0) < 2 && playLeft > 0) {
    size_t want = playLeft < sizeof pb[0] ? playLeft : sizeof pb[0];
    size_t got = pf.read((uint8_t*)pb[pi], want);
    if (got == 0) { playLeft = 0; return; }
    M5Cardputer.Speaker.playRaw(pb[pi], got / 2, SR, false, 1, 0);
    pi = (pi + 1) % 3; playLeft -= got;
  } else if (playLeft == 0 && M5Cardputer.Speaker.isPlaying(0) == 0) stopPlay();
}

// ---------- export over Wi-Fi: the device is an access point, files are served read-only ----------
static String apPass;
static void startExport() {
  if (!sdOk) { statusMsg = "NO SD CARD"; return; }
  apPass = String((unsigned long)(esp_random() % 90000000UL + 10000000UL));
  uint8_t mac[6]; WiFi.macAddress(mac); char ssid[24]; snprintf(ssid, sizeof ssid, "dictaphone-%02x%02x", mac[4], mac[5]);
  WiFi.mode(WIFI_AP); WiFi.softAP(ssid, apPass.c_str());
  server.on("/", []() {
    scan(); String h = "<html><body style='font-family:monospace'><h3>dictaphone</h3>";
    for (auto& r : recs) h += "<p><a href='/f?n=" + r.name + "'>" + r.name + "</a> " + String(r.size) + "</p>";
    server.send(200, "text/html", h + "</body></html>");
  });
  server.on("/files", []() { scan(); String s; for (auto& r : recs) s += r.name + " " + String(r.size) + "\n"; server.send(200, "text/plain", s); });
  server.on("/f", []() {
    String n = server.arg("n");
    if (n.indexOf('/') >= 0 || n.indexOf("..") >= 0 || !n.endsWith(".wav")) { server.send(400, "text/plain", "bad name"); return; }
    File f = SD.open("/rec/" + n); if (!f) { server.send(404, "text/plain", "not found"); return; }
    server.streamFile(f, "audio/wav"); f.close();
  });
  server.begin(); st = EXPORT; statusMsg = ssid;
}
static void stopExport() { server.stop(); WiFi.softAPdisconnect(true); WiFi.mode(WIFI_OFF); st = LIST; statusMsg = ""; }

// ---------- drawing ----------
static void bar(const char* l, const char* r) {
  auto& d = M5Cardputer.Display;
  d.fillRect(0, 0, 240, 20, FG); d.setTextSize(2); d.setTextColor(BG, FG);
  d.setCursor(4, 3); d.print(l);
  if (r) { d.setCursor(236 - 12 * strlen(r), 3); d.print(r); }
}
static void txt(const char* s, int sz, uint16_t fg, int x, int y, uint16_t bg = 0) { auto& d = M5Cardputer.Display; d.setTextSize(sz); d.setTextColor(fg, bg); d.setCursor(x, y); d.print(s); }
static void foot(const char* s) { txt(s, 1, DIM, 4, 125, BG); }
static void mmss(uint32_t s, char* b, size_t n) { snprintf(b, n, "%lu:%02lu", (unsigned long)(s / 60), (unsigned long)(s % 60)); }

static void drawList() {
  auto& d = M5Cardputer.Display; d.fillScreen(BG);
  char r[12]; snprintf(r, sizeof r, "%d REC", (int)recs.size());
  bar("DICTAPHONE", sdOk ? r : "NO SD");
  if (recs.empty()) { txt("PRESS A TO RECORD", 2, FG, 14, 50, BG); }
  for (int i = 0; i < 4; i++) {
    int k = sel - 1 + i; if (sel == 0) k = i;
    if (k < 0 || k >= (int)recs.size()) continue;
    int y = 24 + i * 24; bool on = k == sel;
    if (on) d.fillRect(0, y - 2, 240, 22, FG);
    char nm[28], du[12]; dwav::prettyName(recs[k].name.c_str(), nm, sizeof nm); mmss(dwav::seconds(recs[k].size, SR), du, sizeof du);
    txt(nm, 2, on ? BG : FG, 6, y + 2, on ? FG : BG);
    txt(du, 2, on ? BG : OR, 236 - 12 * strlen(du), y + 2, on ? FG : BG);
  }
  if (statusMsg.length()) txt(statusMsg.c_str(), 1, OR, 8, 108, BG);
  foot("A REC  ;. SEL  ENT PLAY  D DEL  W SEND");
}

static void drawRec() {
  auto& d = M5Cardputer.Display; d.fillScreen(BG);
  bar("RECORDING", "REC");
  char b[16]; mmss((millis() - recStartMs) / 1000, b, sizeof b);
  txt(b, 7, OR, 60, 28, BG);
  d.drawRect(10, 92, 220, 14, FG); d.fillRect(12, 94, level * 216 / 100, 10, FG);
  foot("PRESS A TO STOP AND SAVE");
}

static void drawPlay() {
  auto& d = M5Cardputer.Display; d.fillScreen(BG);
  bar("PLAYING", nullptr);
  char nm[28]; dwav::prettyName(recs[sel].name.c_str(), nm, sizeof nm); txt(nm, 2, FG, 8, 30, BG);
  uint32_t total = recs[sel].size > 44 ? recs[sel].size - 44 : 1;
  d.drawRect(10, 70, 220, 14, FG); d.fillRect(12, 72, (int)((uint64_t)(total - playLeft) * 216 / total), 10, OR);
  char v[16]; snprintf(v, sizeof v, "VOL %d/10", vol::level()); txt(v, 2, FG, 8, 94, BG);
  foot("ENT STOP  -/= VOLUME");
}

static void drawConfirm() {
  auto& d = M5Cardputer.Display; d.fillScreen(BG); bar("DELETE?", nullptr);
  char nm[28]; dwav::prettyName(recs[sel].name.c_str(), nm, sizeof nm); txt(nm, 2, FG, 8, 40, BG);
  txt("Y = DELETE   N = KEEP", 2, OR, 8, 80, BG);
}

static void drawExport() {
  auto& d = M5Cardputer.Display; d.fillScreen(BG); bar("SEND", "WIFI");
  txt("JOIN WIFI:", 1, DIM, 8, 28, BG); txt(statusMsg.c_str(), 2, FG, 8, 40, BG);
  txt("PASSWORD:", 1, DIM, 8, 62, BG); txt(apPass.c_str(), 2, OR, 8, 74, BG);
  txt("OPEN HTTP://192.168.4.1/", 1, FG, 8, 100, BG);
  foot("ANY KEY = STOP");
}

void setup() {
  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true);
  launcher::armReturn();   // under the launcher: next reset returns to it
  M5Cardputer.Display.setRotation(1);
  auto& d = M5Cardputer.Display;
  BG = BLACK; FG = d.color565(238, 234, 226); OR = d.color565(255, 140, 0); DIM = d.color565(120, 120, 116);
  prefs.begin("dictaphone", false); counter = prefs.getUInt("ctr", 0); volume = 200;   // own volume replaced by the shared level (base the level scales)
  SPI.begin(40, 39, 14, 12); sdOk = SD.begin(12, SPI, 25000000);
  if (sdOk) SD.mkdir("/rec");
  if (M5.Rtc.isEnabled()) {
    m5::rtc_datetime_t dt; if (M5.Rtc.getDateTime(&dt) && dt.date.year >= 2024) {
      struct tm tm = {}; tm.tm_year = dt.date.year - 1900; tm.tm_mon = dt.date.month - 1; tm.tm_mday = dt.date.date;
      tm.tm_hour = dt.time.hours; tm.tm_min = dt.time.minutes; tm.tm_sec = dt.time.seconds;
      struct timeval tv = {mktime(&tm), 0}; settimeofday(&tv, nullptr);
    }
  }
  if (sdOk) scan();
  vol::apply(volume);
}

static void appLoop();
void loop() { appLoop(); launcher::poll(); vol::overlay(); }
static void appLoop() {
  vol::update();
  if (st == REC) recPump();
  if (st == PLAY) playPump();
  bool anyKey = false, enter = false; char c = 0;
  if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
    auto k = M5Cardputer.Keyboard.keysState(); anyKey = true; enter = k.enter; for (char ch : k.word) c = ch;
  }
  bool a = M5Cardputer.BtnA.wasPressed();
  switch (st) {
    case LIST:
      if (a) startRec();
      else if (c == ';' && sel > 0) sel--;
      else if (c == '.' && sel + 1 < (int)recs.size()) sel++;
      else if (enter && !recs.empty()) startPlay();
      else if (c == 'd' && !recs.empty()) st = CONFIRM;
      else if (c == 'w') startExport();
      else if (c == 't' && sdOk) { statusMsg = "WIFI..."; drawList(); syncTime(); }
      break;
    case REC:
      if (a) stopRec();
      break;
    case PLAY:
      if (enter || a) stopPlay();
      else if (c == '-' || c == '=') vol::setLevel(vol::level() + (c == '=' ? 1 : -1));   // shared level, same as Fn + - / =
      break;
    case CONFIRM:
      if (c == 'y') { SD.remove("/rec/" + recs[sel].name); scan(); st = LIST; statusMsg = "DELETED"; }
      else if (anyKey) st = LIST;
      break;
    case EXPORT:
      server.handleClient();
      if (anyKey || a) stopExport();
      break;
  }
  if (vol::expired() || millis() - lastDraw > (st == REC ? 250 : 100)) {
    lastDraw = millis();
    switch (st) { case LIST: drawList(); break; case REC: drawRec(); break; case PLAY: drawPlay(); break; case CONFIRM: drawConfirm(); break; case EXPORT: drawExport(); break; }
  }
}
