// Cardputer sleep noise monitor: dBFS per interval to CSV on microSD, snore / loud-event heuristics, morning summary.
// Not a medical device. Audio is never stored: only levels.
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
#include "sleep_dsp.h"
using namespace sdsp;

static const int SR = 16000, CH = 1600, NB = 4;   // 100 ms chunks
static int16_t mb[NB][CH];
static int mi = 0, submitted = 0;

enum State { IDLE, RUN, SUMMARY, LIST, EXPORT };
static State st = IDLE;
static uint16_t BG, FG, OR, DIM;
static Preferences prefs;
static int intervalS = 10;
static uint32_t nightCounter = 0;
static bool sdOk = false;

// night state
static Detector det; static Accum acc; static Summary sum;
static File csv; static String csvName;
static uint32_t runStartMs = 0, tickMs = 0, rowStartMs = 0;
static bool rowSnore = false; static int rowLoud = 0, rowEp = 0;
static float lastDb = -100;
static unsigned long wakeUntil = 0, lastNightDraw = 0;

// chart cells (decimated when full)
struct Cell { int8_t avg, peak; uint8_t flags; };  // flags: 1 snoring, 2 loud, 4 episode start
static const int MAXC = 240;
static Cell cells[MAXC]; static int nCells = 0, cellRows = 1, curRows = 0;
static Cell curCell = {-100, -100, 0};

static std::vector<String> nights; static int selNight = 0;
static String statusMsg;
static WebServer server(80);

static void cellsReset() { nCells = 0; cellRows = 1; curRows = 0; curCell = {-100, -100, 0}; }
static void cellsAdd(float avg, float peak, uint8_t fl) {
  Cell n = {(int8_t)lroundf(avg), (int8_t)lroundf(peak), fl};
  if (curRows == 0) curCell = n;
  else { if (n.avg > curCell.avg) curCell.avg = n.avg; if (n.peak > curCell.peak) curCell.peak = n.peak; curCell.flags |= fl; }
  if (++curRows < cellRows) return;
  if (nCells == MAXC) {   // full: merge pairs, cells become twice as long
    for (int i = 0; i < MAXC / 2; i++) {
      Cell a = cells[2 * i], b = cells[2 * i + 1];
      cells[i] = {a.avg > b.avg ? a.avg : b.avg, a.peak > b.peak ? a.peak : b.peak, (uint8_t)(a.flags | b.flags)};
    }
    nCells = MAXC / 2; cellRows *= 2;
    if (curRows < cellRows) return;
  }
  cells[nCells++] = curCell; curRows = 0;
}

// ---------- time ----------
static bool timeValid() { return time(nullptr) > 1700000000; }
static String stamp(char sep = '_') {
  char b[24]; time_t t = time(nullptr); struct tm tm; localtime_r(&t, &tm);
  strftime(b, sizeof b, sep == '_' ? "%Y%m%d_%H%M%S" : "%H:%M:%S", &tm); return String(b);
}
static String readCfg(const char* key) {
  File f = SD.open("/sleep-noise.cfg"); String v;
  while (f && f.available()) { String l = f.readStringUntil('\n'); l.trim(); if (l.startsWith(String(key) + "=")) { v = l.substring(strlen(key) + 1); break; } }
  if (f) f.close(); return v;
}
static void syncTime() {   // Wi-Fi: the launcher's network (Settings), else /sleep-noise.cfg on the card (ssid=, pass=); tz= from the file
  String ssid, pass, tz = readCfg("tz");
  settings::wifiOr(ssid, pass, readCfg("ssid"), readCfg("pass"));
  if (!ssid.length()) { statusMsg = "NO WIFI: LAUNCHER > S"; return; }
  statusMsg = "WIFI..."; WiFi.mode(WIFI_STA); WiFi.begin(ssid.c_str(), pass.c_str());
  unsigned long t0 = millis(); while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) delay(100);
  if (WiFi.status() == WL_CONNECTED) {
    configTzTime(tz.length() ? tz.c_str() : "UTC0", "pool.ntp.org", "time.google.com");
    t0 = millis(); while (!timeValid() && millis() - t0 < 8000) delay(100);
  }
  WiFi.disconnect(true); WiFi.mode(WIFI_OFF);
  statusMsg = timeValid() ? "TIME OK" : "TIME FAILED";
  if (timeValid() && M5.Rtc.isEnabled()) { time_t t = time(nullptr); struct tm tm; gmtime_r(&t, &tm); M5.Rtc.setDateTime(&tm); }
}

// ---------- mic ----------
static void micOn() { M5Cardputer.Speaker.end(); settings::applyMic(); M5Cardputer.Mic.begin(); submitted = 0; mi = 0; }   // gain: launcher Settings
static void micOff() { M5Cardputer.Mic.end(); }

// ---------- night ----------
static void startNight() {
  if (!sdOk) { statusMsg = "NO SD CARD"; return; }
  SD.mkdir("/sleep");
  String nm;
  if (timeValid()) nm = "night_" + stamp();
  else { nightCounter++; prefs.putUInt("ctr", nightCounter); char b[24]; snprintf(b, sizeof b, "night_%04lu", (unsigned long)nightCounter); nm = b; }
  csvName = "/sleep/" + nm + ".csv";
  csv = SD.open(csvName, FILE_WRITE);
  if (!csv) { statusMsg = "SD WRITE FAILED"; return; }
  csv.println("t_s,clock,avg_dbfs,peak_dbfs,snoring,loud,episodes"); csv.flush();
  det = Detector(); acc.reset(); sum = Summary(); cellsReset();
  runStartMs = millis(); tickMs = 0; rowStartMs = 0; rowSnore = false; rowLoud = 0; rowEp = 0;
  st = RUN; wakeUntil = millis() + 8000; M5Cardputer.Display.fillScreen(BG); micOn();
}

static void flushRow(uint32_t tS) {
  char line[96];
  String clk = timeValid() ? stamp(':') : String("");
  snprintf(line, sizeof line, "%lu,%s,%.1f,%.1f,%d,%d,%d", (unsigned long)tS, clk.c_str(), acc.avg(), acc.peak, rowSnore ? 1 : 0, rowLoud, rowEp);
  csv.println(line); csv.flush();
  sum.row(acc.peak, rowSnore, intervalS);
  cellsAdd(acc.avg(), acc.peak, (rowSnore ? 1 : 0) | (rowLoud ? 2 : 0) | (rowEp ? 4 : 0));
  acc.reset(); rowSnore = false; rowLoud = 0; rowEp = 0;
}

static void onChunk(const int16_t* s) {
  float db = levelDb(s, CH); lastDb = db;
  det.feed(db, tickMs); acc.add(db);
  if (det.snoring(tickMs)) rowSnore = true;
  Event e; while (det.pop(e)) { sum.event(e); if (e.type == EV_LOUD) rowLoud++; else rowEp++; }
  tickMs += 100;
  if (tickMs - rowStartMs >= (uint32_t)intervalS * 1000) { rowStartMs = tickMs; flushRow(tickMs / 1000); }
}

static void stopNight() {
  micOff(); det.flush(tickMs);
  Event e; while (det.pop(e)) { sum.event(e); if (e.type == EV_LOUD) rowLoud++; else rowEp++; }
  if (acc.n) flushRow(tickMs / 1000);
  csv.close(); M5Cardputer.Display.setBrightness(80); st = SUMMARY; statusMsg = csvName.substring(7);
}

// load an old night from CSV
static void loadNight(const String& path) {
  File f = SD.open(path); if (!f) return;
  sum = Summary(); cellsReset(); f.readStringUntil('\n');
  uint32_t prev = 0; int iv = 10; bool first = true;
  while (f.available()) {
    String l = f.readStringUntil('\n'); l.trim(); if (!l.length()) continue;
    float v[7] = {0}; String clk; int k = 0, p = 0;
    while (k < 7 && p <= (int)l.length()) { int q = l.indexOf(',', p); if (q < 0) q = l.length(); String t = l.substring(p, q); if (k == 1) clk = t; else v[k] = t.toFloat(); k++; p = q + 1; }
    uint32_t t = (uint32_t)v[0]; if (first) { if (t > 0) iv = t; first = false; } else if (t > prev) iv = t - prev; prev = t;
    sum.row(v[3], v[4] > 0, iv); sum.episodes += (int)v[6]; sum.loud += (int)v[5];
    cellsAdd(v[2], v[3], (v[4] > 0 ? 1 : 0) | (v[5] > 0 ? 2 : 0) | (v[6] > 0 ? 4 : 0));
  }
  f.close(); statusMsg = path.substring(path.lastIndexOf('/') + 1);
}

static void scanNights() {
  nights.clear(); File d = SD.open("/sleep");
  if (d) { for (File f = d.openNextFile(); f; f = d.openNextFile()) { String n = f.name(); if (n.endsWith(".csv")) nights.push_back(n); f.close(); } d.close(); }
  std::sort(nights.begin(), nights.end(), [](const String& a, const String& b) { return a > b; });
  selNight = 0;
}

// ---------- export over Wi-Fi (access point on the device) ----------
static String apPass;
static void startExport() {
  if (!sdOk) { statusMsg = "NO SD CARD"; return; }
  apPass = String((unsigned long)(esp_random() % 90000000UL + 10000000UL));
  uint8_t mac[6]; WiFi.macAddress(mac); char ssid[24]; snprintf(ssid, sizeof ssid, "sleepnoise-%02x%02x", mac[4], mac[5]);
  WiFi.mode(WIFI_AP); WiFi.softAP(ssid, apPass.c_str());
  server.on("/", []() {
    scanNights(); String h = "<html><body style='font-family:monospace'><h3>sleep-noise</h3>";
    for (auto& n : nights) h += "<p><a href='/f?n=" + n + "'>" + n + "</a></p>";
    server.send(200, "text/html", h + "</body></html>");
  });
  server.on("/files", []() { scanNights(); String s; for (auto& n : nights) s += n + "\n"; server.send(200, "text/plain", s); });
  server.on("/f", []() {
    String n = server.arg("n");
    if (n.indexOf('/') >= 0 || n.indexOf("..") >= 0 || !n.endsWith(".csv")) { server.send(400, "text/plain", "bad name"); return; }
    File f = SD.open("/sleep/" + n); if (!f) { server.send(404, "text/plain", "not found"); return; }
    server.sendHeader("Content-Disposition", "attachment; filename=\"" + n + "\"");
    server.streamFile(f, "text/csv"); f.close();
  });
  server.begin(); st = EXPORT; statusMsg = ssid;
}
static void stopExport() { server.stop(); WiFi.softAPdisconnect(true); WiFi.mode(WIFI_OFF); st = IDLE; }

// ---------- drawing ----------
static void bar(const char* l, const char* r) {
  auto& d = M5Cardputer.Display;
  d.fillRect(0, 0, 240, 20, FG); d.setTextSize(2); d.setTextColor(BG, FG);
  d.setCursor(4, 3); d.print(l);
  if (r) { d.setCursor(236 - 12 * strlen(r), 3); d.print(r); }
}
static void txt(const char* s, int sz, uint16_t fg, int x, int y) { auto& d = M5Cardputer.Display; d.setTextSize(sz); d.setTextColor(fg, BG); d.setCursor(x, y); d.print(s); }
static void foot(const char* s) { txt(s, 1, DIM, 4, 125); }

static void drawChart(int y0, int h) {
  auto& d = M5Cardputer.Display;
  int total = nCells + (curRows ? 1 : 0); if (total == 0) return;
  d.drawFastHLine(0, y0 + h, 240, DIM);
  int w = 240; int n = total > w ? w : total;
  for (int i = 0; i < n; i++) {
    Cell c = (i < nCells) ? cells[i] : curCell;
    int hh = (int)((c.avg + 80) * h / 60.0f); if (hh < 1) hh = 1; if (hh > h) hh = h;
    int hp = (int)((c.peak + 80) * h / 60.0f); if (hp < 1) hp = 1; if (hp > h) hp = h;
    int bw = total <= w ? w / total : 1; if (bw > 6) bw = 6; if (bw < 1) bw = 1;
    int xx = i * bw;
    d.fillRect(xx, y0 + h - hh, bw, hh, (c.flags & 1) ? OR : FG);
    if (c.flags & 2) d.fillRect(xx, y0 + h - hp - 3, bw, 2, OR);
  }
}

static void drawSummary() {
  auto& d = M5Cardputer.Display; d.fillScreen(BG);
  bar("MORNING", nullptr);
  char b[24];
  snprintf(b, sizeof b, "%.0f", sum.peakDb); txt(b, 4, FG, 4, 26); txt("PEAK DBFS", 1, DIM, 4, 60);
  snprintf(b, sizeof b, "%d", sum.episodes); txt(b, 4, OR, 100, 26); txt("SNORE EP", 1, DIM, 100, 60);
  snprintf(b, sizeof b, "%d", sum.loud); txt(b, 4, FG, 170, 26); txt("LOUD", 1, DIM, 170, 60);
  snprintf(b, sizeof b, "%luH%02luM  SNORING %luMIN", (unsigned long)(sum.durationS / 3600), (unsigned long)(sum.durationS % 3600 / 60), (unsigned long)(sum.snoreS / 60));
  txt(b, 1, FG, 4, 72);
  drawChart(84, 36);
  foot(statusMsg.length() ? statusMsg.c_str() : "ENTER=BACK");
}

static void drawIdle() {
  auto& d = M5Cardputer.Display; d.fillScreen(BG);
  bar("SLEEP NOISE", sdOk ? "SD OK" : "NO SD");
  char b[32];
  txt("PRESS A TO START", 2, FG, 14, 34);
  snprintf(b, sizeof b, "LOG EVERY %dS", intervalS); txt(b, 2, OR, 14, 58);
  txt(timeValid() ? stamp(':').c_str() : "NO CLOCK: FILES NUMBERED", 1, DIM, 14, 84);
  if (statusMsg.length()) txt(statusMsg.c_str(), 1, OR, 14, 98);
  foot("I INTERVAL  L NIGHTS  W EXPORT  T TIME");
}

static void drawList() {
  auto& d = M5Cardputer.Display; d.fillScreen(BG); bar("NIGHTS", nullptr);
  if (nights.empty()) txt("NONE YET", 2, DIM, 14, 50);
  for (int i = 0; i < 5; i++) {
    int k = selNight - 2 + i; if (k < 0 || k >= (int)nights.size()) continue;
    String n = nights[k]; n.replace("night_", ""); n.replace(".csv", "");
    int y = 26 + i * 18;
    if (k == selNight) d.fillRect(0, y - 2, 240, 18, FG);
    d.setTextSize(2); d.setTextColor(k == selNight ? BG : FG, k == selNight ? FG : BG); d.setCursor(8, y); d.print(n);
  }
  foot(";. SELECT  ENTER OPEN  ` BACK");
}

static void drawExport() {
  auto& d = M5Cardputer.Display; d.fillScreen(BG); bar("EXPORT", "WIFI");
  txt("JOIN WIFI:", 1, DIM, 8, 28); txt(statusMsg.c_str(), 2, FG, 8, 40);
  txt("PASSWORD:", 1, DIM, 8, 62); txt(apPass.c_str(), 2, OR, 8, 74);
  txt("OPEN HTTP://192.168.4.1/", 1, FG, 8, 100);
  foot("ANY KEY = STOP");
}

static void drawNight() {
  auto& d = M5Cardputer.Display;
  bool awake = millis() < wakeUntil;
  d.setBrightness(awake ? 70 : 1);
  d.fillScreen(BG);
  if (awake) {
    bar("NIGHT", "REC");
    char b[40]; uint32_t s = (millis() - runStartMs) / 1000;
    snprintf(b, sizeof b, "%luH%02luM", (unsigned long)(s / 3600), (unsigned long)(s % 3600 / 60)); txt(b, 3, FG, 8, 30);
    snprintf(b, sizeof b, "%.0f DBFS", lastDb); txt(b, 2, FG, 8, 62);
    snprintf(b, sizeof b, "SNORE %d  LOUD %d", sum.episodes, sum.loud); txt(b, 2, OR, 8, 84);
    foot("HOLD A 2S = STOP");
  } else {   // nearly black: one dim dot-sized mark that moves every minute (no burn-in)
    int x = 10 + (millis() / 60000 * 37) % 200, y = 10 + (millis() / 60000 * 23) % 110;
    d.fillRect(x, y, 3, 3, d.color565(40, 18, 0));
  }
}

void setup() {
  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true);
  launcher::armReturn();   // under the launcher: next reset returns to it
  M5Cardputer.Display.setRotation(1);
  auto& d = M5Cardputer.Display;
  BG = BLACK; FG = d.color565(238, 234, 226); OR = d.color565(255, 140, 0); DIM = d.color565(120, 120, 116);
  prefs.begin("sleepnoise", false); intervalS = prefs.getInt("iv", 10); nightCounter = prefs.getUInt("ctr", 0);
  SPI.begin(40, 39, 14, 12); sdOk = SD.begin(12, SPI, 25000000);
  if (M5.Rtc.isEnabled()) {
    m5::rtc_datetime_t dt; if (M5.Rtc.getDateTime(&dt) && dt.date.year >= 2024) {
      struct tm tm = {}; tm.tm_year = dt.date.year - 1900; tm.tm_mon = dt.date.month - 1; tm.tm_mday = dt.date.date;
      tm.tm_hour = dt.time.hours; tm.tm_min = dt.time.minutes; tm.tm_sec = dt.time.seconds;
      struct timeval tv = {mktime(&tm), 0}; settimeofday(&tv, nullptr);
    }
  }
  d.setBrightness(80);
}

static uint32_t lastKeyMs = 0;
static void appLoop();
void loop() { appLoop(); launcher::poll(3000); vol::overlay(); }
static void appLoop() {
  vol::update();
  if (st == RUN && M5Cardputer.Mic.isEnabled()) {
    if (M5Cardputer.Mic.record(mb[mi], CH, SR)) {
      if (submitted >= 2) onChunk(mb[(mi + NB - 2) % NB]);
      mi = (mi + 1) % NB; submitted++;
    }
  }
  bool anyKey = false; char c = 0; bool enter = false;
  if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
    auto k = M5Cardputer.Keyboard.keysState(); anyKey = true; enter = k.enter;
    for (char ch : k.word) c = ch;
  }
  bool a = M5Cardputer.BtnA.wasPressed();
  switch (st) {
    case IDLE:
      if (a) startNight();
      else if (c == 'i') { intervalS = intervalS == 5 ? 10 : intervalS == 10 ? 30 : intervalS == 30 ? 60 : 5; prefs.putInt("iv", intervalS); }
      else if (c == 'l') { if (sdOk) { scanNights(); st = LIST; } else statusMsg = "NO SD CARD"; }
      else if (c == 'w') startExport();
      else if (c == 't' && sdOk) { drawIdle(); syncTime(); }
      break;
    case RUN:
      if (anyKey || a) wakeUntil = millis() + 8000;
      if (M5Cardputer.BtnA.pressedFor(2000)) stopNight();
      break;
    case SUMMARY:
      if (enter || a || c == '`') { st = IDLE; statusMsg = ""; }
      break;
    case LIST:
      if (c == ';' && selNight > 0) selNight--;
      else if (c == '.' && selNight + 1 < (int)nights.size()) selNight++;
      else if (enter && !nights.empty()) { loadNight("/sleep/" + nights[selNight]); st = SUMMARY; }
      else if (c == '`') st = IDLE;
      break;
    case EXPORT:
      server.handleClient();
      if (anyKey || a) stopExport();
      break;
  }
  if (vol::expired() || millis() - lastNightDraw > (st == RUN ? 1000 : 120)) {
    lastNightDraw = millis();
    switch (st) { case IDLE: drawIdle(); break; case RUN: drawNight(); break; case SUMMARY: drawSummary(); break; case LIST: drawList(); break; case EXPORT: drawExport(); break; }
  }
}
