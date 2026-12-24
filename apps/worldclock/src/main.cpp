// Cardputer world clock: 4-6 cities with DST, day/night icon, difference from home, call planner.
#include <M5Cardputer.h>
#include <shared_volume.h>
#include <launcher_return.h>
#include <shared_settings.h>
#include <Preferences.h>
#include <WiFi.h>
#include <time.h>
#include <sys/time.h>
#include "tz_logic.h"
using namespace tz;
#ifdef __EMSCRIPTEN__
#define HAS_WIFI 0   // in the browser the clock comes from the computer: no Wi-Fi screens
#else
#define HAS_WIFI 1
#endif

static M5Canvas gfx(&M5Cardputer.Display);
static uint16_t BG, FG, OR, DIM;
static Preferences prefs;

struct CityRow { String name; String tzs; Tz tz; };
static CityRow rows[6]; static int nRows = 0, sel = 0, home = 0;
enum Mode { CLOCK, PLAN, TYPING, HELP };
enum Prompt { P_ADD, P_SSID, P_PASS, P_TIME };
static Mode mode = CLOCK; static Prompt prompt = P_ADD;
static String buf, ssid, pass, msg;
static int planMin = 0;
static unsigned long lastDraw = 0;

static bool timeValid() { return time(nullptr) > 1700000000; }

static bool addCity(const String& name, const String& tzs) {
  if (nRows >= 6) return false;
  Tz t = parse(tzs.c_str()); if (!t.ok) return false;
  rows[nRows++] = {name, tzs, t}; return true;
}
static void save() {
  String s; for (int i = 0; i < nRows; i++) s += rows[i].name + "|" + rows[i].tzs + "\n";
  prefs.putString("cities", s); prefs.putInt("home", home);
}
static void load() {
  nRows = 0; String s = prefs.getString("cities", "");
  int p = 0; while (p < (int)s.length()) {
    int e = s.indexOf('\n', p); if (e < 0) e = s.length();
    String l = s.substring(p, e); int b = l.indexOf('|'); if (b > 0) addCity(l.substring(0, b), l.substring(b + 1)); p = e + 1;
  }
  if (nRows == 0) { const char* d[] = {"NEW YORK", "LONDON", "BERLIN", "DELHI", "TOKYO", "SYDNEY"}; for (auto n : d) { int i = findCity(n); addCity(CITIES[i].name, CITIES[i].tz); } }
  home = prefs.getInt("home", 0); if (home >= nRows) home = 0;
  ssid = prefs.getString("ssid", ""); pass = prefs.getString("pass", "");
}

#if HAS_WIFI
// Wi-Fi: the launcher's network (Settings), else the one typed here earlier (old firmware / standalone)
static void syncTime() {
  String ws, wp; settings::wifiOr(ws, wp, ssid, pass);
  if (!ws.length()) { msg = "SET WIFI: LAUNCHER OR W"; return; }
  msg = "SYNCING..."; WiFi.mode(WIFI_STA); WiFi.begin(ws.c_str(), wp.c_str());
  unsigned long t0 = millis(); while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) delay(100);
  if (WiFi.status() == WL_CONNECTED) { configTime(0, 0, "pool.ntp.org", "time.google.com"); t0 = millis(); while (!timeValid() && millis() - t0 < 8000) delay(100); }
  WiFi.disconnect(true); WiFi.mode(WIFI_OFF);
  msg = timeValid() ? "TIME OK" : "SYNC FAILED";
  if (timeValid() && M5.Rtc.isEnabled()) { time_t t = time(nullptr); struct tm tm; gmtime_r(&t, &tm); M5.Rtc.setDateTime(&tm); }
}
#endif
static void setUtc(int64_t u) { struct timeval tv = {(time_t)u, 0}; settimeofday(&tv, nullptr); if (M5.Rtc.isEnabled()) { time_t t = u; struct tm tm; gmtime_r(&t, &tm); M5.Rtc.setDateTime(&tm); } }

// ---------- drawing ----------
static void txt(const char* s, int sz, uint16_t fg, int x, int y, uint16_t bg = 0) { gfx.setTextSize(sz); gfx.setTextColor(fg, bg); gfx.setCursor(x, y); gfx.print(s); }
static void bar(const char* l, const char* r) {
  gfx.fillRect(0, 0, 240, 20, FG); gfx.setTextSize(2); gfx.setTextColor(BG, FG); gfx.setCursor(4, 3); gfx.print(l);
  if (r) { gfx.setCursor(236 - 12 * strlen(r), 3); gfx.print(r); }
}
static void sun(int x, int y, uint16_t c) { gfx.fillCircle(x + 7, y + 7, 3, c); for (int i = 0; i < 8; i++) { float a = i * 0.7854f; gfx.drawLine(x + 7 + 5 * cosf(a), y + 7 + 5 * sinf(a), x + 7 + 7 * cosf(a), y + 7 + 7 * sinf(a), c); } }
static void moon(int x, int y, uint16_t c, uint16_t bg) { gfx.fillCircle(x + 7, y + 7, 6, c); gfx.fillCircle(x + 10, y + 5, 5, bg); }

static void drawClock() {
  gfx.fillScreen(BG);
  int64_t now = (int64_t)time(nullptr) + planMin * 60;
  bool plan = mode == PLAN;
  char r[24];
  if (plan) { int a = planMin < 0 ? -planMin : planMin; snprintf(r, sizeof r, "PLAN %c%d:%02d", planMin < 0 ? '-' : '+', a / 60, a % 60); bar("CALL PLANNER", nullptr); txt(r, 1, BG, 150, 6, FG); }
  else { int64_t hl = now + offsetAt(rows[home].tz, now); int y, m, d; cv::civilFromDays((int32_t)cv::floorDiv(hl, 86400), &y, &m, &d);
         static const char* MN[] = {"JAN","FEB","MAR","APR","MAY","JUN","JUL","AUG","SEP","OCT","NOV","DEC"}; snprintf(r, sizeof r, "%d %s", d, MN[m - 1]); bar("WORLD", timeValid() ? r : "NO TIME"); }
  int homeOff = offsetAt(rows[home].tz, now); int64_t homeLocal = now + homeOff; int32_t homeDay = (int32_t)cv::floorDiv(homeLocal, 86400);
  for (int i = 0; i < nRows; i++) {
    int y0 = 22 + i * 18; bool dst; int off = offsetAt(rows[i].tz, now, &dst);
    int64_t loc = now + off; int sod = (int)(loc - cv::floorDiv(loc, 86400) * 86400); int hh = sod / 3600, mm = sod % 3600 / 60;
    bool on = i == sel; uint16_t bg = on ? FG : BG, ink = on ? BG : FG;
    if (on) gfx.fillRect(0, y0 - 1, 240, 18, FG);
    if (isDay(hh)) sun(2, y0, on ? BG : OR); else moon(2, y0, on ? BG : DIM, bg);
    String n = rows[i].name; if (n.length() > 8) n = n.substring(0, 8);
    txt(n.c_str(), 2, ink, 20, y0, bg);
    char t[8]; snprintf(t, sizeof t, "%02d:%02d", hh, mm);
    uint16_t tc = ink; if (plan && !on) tc = (hh >= 9 && hh < 19) ? OR : ((hh < 7 || hh >= 22) ? DIM : FG); else if (plan && on) tc = BG;
    txt(t, 2, tc, 120, y0, bg);
    char df[12]; fmtDiff(off - homeOff, df, sizeof df); if (i == home) snprintf(df, sizeof df, "HOME");
    txt(df, 1, on ? BG : DIM, 186, y0, bg);
    int dd = (int)(cv::floorDiv(loc, 86400) - homeDay);
    if (dd) txt(dd > 0 ? "+1D" : "-1D", 1, on ? BG : OR, 186, y0 + 8, bg); else if (dst) txt("DST", 1, on ? BG : DIM, 186, y0 + 8, bg);
  }
  if (msg.length()) txt(msg.c_str(), 1, OR, 4, 128);
}

static void drawInput() {
  gfx.fillScreen(BG);
  const char* title = prompt == P_ADD ? "ADD CITY" : "SET HOME TIME";
#if HAS_WIFI
  if (prompt == P_SSID) title = "WIFI NAME"; else if (prompt == P_PASS) title = "WIFI PASSWORD";
#endif
  bar(title, nullptr);
  const char* hint = prompt == P_ADD ? "TYPE A CITY, OR NAME=TZ" : prompt == P_TIME ? "YYYY-MM-DD HH:MM" : "ENTER = OK";
  txt(hint, 1, DIM, 8, 28);
  gfx.fillRect(8, 44, 224, 26, FG); String t = buf; if (t.length() > 17) t = t.substring(t.length() - 17);
  txt((t + "_").c_str(), 2, BG, 12, 50, FG);
  if (prompt == P_ADD) {
    String m = "";
    int eq = buf.indexOf('='); if (eq > 0) m = parse(buf.substring(eq + 1).c_str()).ok ? "CUSTOM TZ OK" : "BAD TZ STRING";
    else { int i = findCity(buf.c_str()); if (i >= 0) m = String(CITIES[i].name) + "  " + CITIES[i].tz; else if (buf.length()) m = "NO MATCH"; }
    txt(m.c_str(), 1, OR, 8, 84);
    txt("E.G. LAGOS=WAT-1  OR  X=CET-1CEST,M3.5.0,M10.5.0/3", 1, DIM, 8, 100);
  }
  txt("ENTER OK   ` CANCEL", 1, DIM, 4, 125);
}

static void drawHelp() {
  gfx.fillScreen(BG); bar("KEYS", nullptr);
  const char* l[] = {";. SELECT   A ADD   X REMOVE", "O SET HOME   P CALL PLANNER", HAS_WIFI ? "T SYNC TIME (WIFI)   W WIFI" : "", "M SET TIME BY HAND", "PLANNER: ,/ 30 MIN   ;. 1 HOUR", "         ENTER = BACK TO NOW"};
  for (int i = 0; i < 6; i++) txt(l[i], 1, i < 2 ? FG : DIM, 6, 28 + i * 14);
  txt("TAB = BACK", 1, OR, 6, 118);
}

void setup() {
  auto cfg = M5.config(); M5Cardputer.begin(cfg, true); M5Cardputer.Display.setRotation(1); launcher::armReturn();
  auto& d = M5Cardputer.Display; BG = BLACK; FG = d.color565(238, 234, 226); OR = d.color565(255, 140, 0); DIM = d.color565(120, 120, 116);
  gfx.createSprite(240, 135); gfx.setTextFont(&fonts::Font0);
  prefs.begin("worldclock", false); load();
  if (M5.Rtc.isEnabled()) { m5::rtc_datetime_t dt; if (M5.Rtc.getDateTime(&dt) && dt.date.year >= 2024) setUtc(cv::naive(dt.date.year, dt.date.month, dt.date.date, dt.time.hours, dt.time.minutes, dt.time.seconds)); }
  if (!timeValid()) msg = HAS_WIFI ? "NO TIME: PRESS T OR M" : "NO TIME: PRESS M";
}

static void submit() {
  if (prompt == P_ADD) {
    int eq = buf.indexOf('=');
    if (eq > 0) { String n = buf.substring(0, eq); n.toUpperCase(); if (addCity(n, buf.substring(eq + 1))) save(); }
    else { int i = findCity(buf.c_str()); if (i >= 0 && addCity(CITIES[i].name, CITIES[i].tz)) save(); }
    mode = CLOCK;
  }
#if HAS_WIFI
  else if (prompt == P_SSID) { ssid = buf; buf = ""; prompt = P_PASS; }
  else if (prompt == P_PASS) { pass = buf; settings::setWifi(ssid, pass); msg = "WIFI SAVED FOR ALL APPS"; mode = CLOCK; }   // the shared network
#endif
  else if (prompt == P_TIME) {
    int y, mo, d, h, mi;
    if (sscanf(buf.c_str(), "%d-%d-%d %d:%d", &y, &mo, &d, &h, &mi) == 5 && mo >= 1 && mo <= 12 && d >= 1 && d <= cv::daysInMonth(y, mo) && h < 24 && mi < 60) {
      setUtc(localToUtc(rows[home].tz, cv::naive(y, mo, d, h, mi, 0))); msg = "TIME SET";
    } else msg = "BAD DATE";
    mode = CLOCK;
  }
}

static void appLoop();
void loop() { appLoop(); launcher::poll(); vol::overlay(); }
static void appLoop() {
  vol::update();
  if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
    auto k = M5Cardputer.Keyboard.keysState(); char c = 0; for (char ch : k.word) c = ch;
    msg = (mode == TYPING) ? msg : "";
    if (mode == TYPING) {
      if (k.enter) submit(); else if (k.del) { if (buf.length()) buf.remove(buf.length() - 1); }
      else if (c == '`') mode = CLOCK; else for (char ch : k.word) if (buf.length() < 60) buf += (prompt == P_ADD ? (char)toupper(ch) : ch);
      if (prompt == P_ADD && !k.word.empty()) {}  // city names are matched case-insensitively
    } else if (mode == HELP) { if (k.tab) mode = CLOCK; }
    else if (k.tab) mode = HELP;
    else if (mode == PLAN) {
      if (c == ',') planMin -= 30; else if (c == '/') planMin += 30; else if (c == ';') planMin += 60; else if (c == '.') planMin -= 60;
      else if (k.enter) { planMin = 0; mode = CLOCK; } else if (c == 'p') mode = CLOCK;
      if (c == ';' || c == '.') {} 
    } else {
      if (c == ';' && sel > 0) sel--; else if (c == '.' && sel + 1 < nRows) sel++;
      else if (c == 'a') { if (nRows < 6) { buf = ""; prompt = P_ADD; mode = TYPING; } else msg = "MAX 6 CITIES"; }
      else if (c == 'x' && nRows > 1) { for (int i = sel; i < nRows - 1; i++) rows[i] = rows[i + 1]; nRows--; if (home == sel) home = 0; else if (home > sel) home--; if (sel >= nRows) sel = nRows - 1; save(); }
      else if (c == 'o') { home = sel; save(); }
      else if (c == 'p') { planMin = 0; mode = PLAN; }
#if HAS_WIFI
      else if (c == 't') { drawClock(); gfx.pushSprite(0, 0); syncTime(); }
      else if (c == 'w') { String wp; settings::wifiOr(buf, wp, ssid, pass); prompt = P_SSID; mode = TYPING; }
#endif
      else if (c == 'm') { buf = ""; prompt = P_TIME; mode = TYPING; }
    }
    lastDraw = 0;
  }
  if (vol::expired() || millis() - lastDraw > 500) {
    lastDraw = millis();
    if (mode == TYPING) drawInput(); else if (mode == HELP) drawHelp(); else drawClock();
    gfx.pushSprite(0, 0);
  }
}
