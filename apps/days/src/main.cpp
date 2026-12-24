// Cardputer "days": how long without ... / how long until ... Several counters, date drums with IMU and inertia,
// milestone celebrations. Clock: RTC, NTP over Wi-Fi (optional) or typed by hand. Everything stored in NVS.
#include <M5Cardputer.h>
#include <shared_volume.h>
#include <launcher_return.h>
#include <shared_settings.h>
#include <Preferences.h>
#include <WiFi.h>
#include <time.h>
#include <sys/time.h>
#include "days_logic.h"
#include "tz_logic.h"
using namespace dl;
#ifdef __EMSCRIPTEN__
#define HAS_WIFI 0   // in the browser the clock comes from the computer: no Wi-Fi screens
#else
#define HAS_WIFI 1
#endif

static M5Canvas gfx(&M5Cardputer.Display);
static uint16_t BG, FG, OR, DIM;
static Preferences prefs;

static const int MAXC = 8;
static Counter cs[MAXC]; static int nc = 0, sel = 0;
static tz::Tz homeTz; static String tzStr = "UTC0", ssid, pass, msg;
static unsigned long msgUntil = 0;

enum State { LIST, VIEW, TYPING, PICK_ICON, PICK_MODE, DRUM, CONFIRM_RESET, CONFIRM_DEL, CELEB };
enum Prompt { P_NAME, P_SSID, P_PASS, P_TIME, P_TZ };
static State st = LIST; static Prompt prompt = P_NAME;
static String buf;
static Counter draft;                       // counter being created
static int iconSel = 0;
static Drum drums[3]; static int drumSel = 0; static bool tiltInvert = false;
static unsigned long lastFrame = 0, lastTick = 0, celebStart = 0; static int celebIdx = 0, celebVal = 0;
static int64_t drumToday = 0;
struct Dot { float x, y, vy; uint8_t c; }; static Dot dots[36];

static const uint8_t ICONS[6][8] = {
  {0xFF, 0x81, 0x81, 0x42, 0x24, 0x18, 0x18, 0x3C},   // glass
  {0xFF, 0x81, 0xBD, 0xA5, 0xA5, 0xBD, 0x81, 0xFF},   // cube
  {0x00, 0x04, 0x08, 0xFA, 0xFA, 0x00, 0x00, 0x00},   // cigarette
  {0x66, 0xFF, 0xFF, 0xFF, 0x7E, 0x3C, 0x18, 0x00},   // heart
  {0x18, 0x18, 0xFF, 0x7E, 0x3C, 0x7E, 0x66, 0x00},   // star
  {0xF0, 0xFC, 0xFC, 0xF0, 0x80, 0x80, 0x80, 0x80},   // flag
};
static const char* PRESETS[] = {"NO ALCOHOL", "NO SUGAR", "NO SMOKING"};
static const uint8_t PRESET_ICON[] = {0, 1, 2};

static bool timeValid() { return time(nullptr) > 1700000000; }
static int64_t naiveNow() { int64_t u = time(nullptr); return u + tz::offsetAt(homeTz, u); }
static void say(const char* m, int ms = 4000) { msg = m; msgUntil = millis() + ms; }

static void saveAll() {
  prefs.putInt("n", nc);
  for (int i = 0; i < MAXC; i++) { char k[4], b[96]; snprintf(k, sizeof k, "c%d", i); if (i < nc) formatCounter(cs[i], b, sizeof b); else b[0] = 0; prefs.putString(k, b); }
}
static void loadAll() {
  nc = 0;
  for (int i = 0; i < MAXC; i++) { char k[4]; snprintf(k, sizeof k, "c%d", i); String s = prefs.getString(k, ""); Counter c; if (s.length() && parseCounter(s.c_str(), &c)) cs[nc++] = c; }
  tzStr = prefs.getString("tz", "UTC0"); homeTz = tz::parse(tzStr.c_str()); if (!homeTz.ok) { tzStr = "UTC0"; homeTz = tz::parse("UTC0"); }
  ssid = prefs.getString("ssid", ""); pass = prefs.getString("pass", ""); tiltInvert = prefs.getBool("inv", false);
}

static void setUtc(int64_t u) { struct timeval tv = {(time_t)u, 0}; settimeofday(&tv, nullptr); if (M5.Rtc.isEnabled()) { time_t t = u; struct tm tm; gmtime_r(&t, &tm); M5.Rtc.setDateTime(&tm); } }
#if HAS_WIFI
// Wi-Fi: the launcher's network (Settings), else the one typed here earlier (old firmware / standalone)
static void syncTime() {
  String ws, wp; settings::wifiOr(ws, wp, ssid, pass);
  if (!ws.length()) { say("SET WIFI: LAUNCHER OR W"); return; }
  WiFi.mode(WIFI_STA); WiFi.begin(ws.c_str(), wp.c_str());
  unsigned long t0 = millis(); while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) delay(100);
  if (WiFi.status() == WL_CONNECTED) { configTime(0, 0, "pool.ntp.org", "time.google.com"); t0 = millis(); while (!timeValid() && millis() - t0 < 8000) delay(100); }
  WiFi.disconnect(true); WiFi.mode(WIFI_OFF);
  if (timeValid()) { setUtc(time(nullptr)); say("TIME OK"); } else say("SYNC FAILED");
}
#endif

// ---------- drawing ----------
static void txt(const char* s, int sz, uint16_t fg, int x, int y, uint16_t bg = 0) { gfx.setTextSize(sz); gfx.setTextColor(fg, bg); gfx.setCursor(x, y); gfx.print(s); }
static void ctr(const char* s, int sz, uint16_t fg, int y, int x0 = 0, int w = 240) { txt(s, sz, fg, x0 + (w - 6 * sz * (int)strlen(s)) / 2, y); }
static void bar(const char* l, const char* r) {
  gfx.fillRect(0, 0, 240, 20, FG); gfx.setTextSize(2); gfx.setTextColor(BG, FG); gfx.setCursor(4, 3); gfx.print(l);
  if (r) { gfx.setCursor(236 - 12 * strlen(r), 3); gfx.print(r); }
}
static void foot(const char* s) { txt(s, 1, DIM, 4, 125); }
static void icon(int id, int x, int y, int u, uint16_t c) { for (int r = 0; r < 8; r++) for (int b = 0; b < 8; b++) if (ICONS[id][r] & (0x80 >> b)) gfx.fillRect(x + b * u, y + r * u, u, u, c); }

static int daysOf(const Counter& c) { int64_t e = elapsed(c, naiveNow()); return e < 0 ? -(int)((-e) / 86400) : (int)(e / 86400); }

static void drawList() {
  gfx.fillScreen(BG); bar("DAYS", nullptr);
  if (nc == 0) { ctr("PRESS N TO ADD", 2, FG, 40); ctr("A COUNTER", 2, FG, 60); }
  int first = sel > 3 ? sel - 3 : 0;
  for (int i = 0; i < 4; i++) {
    int k = first + i; if (k >= nc) break;
    int y = 24 + i * 24; bool on = k == sel; uint16_t bg = on ? FG : BG;
    if (on) gfx.fillRect(0, y - 2, 240, 22, FG);
    icon(cs[k].icon, 4, y, 2, on ? BG : OR);
    txt(cs[k].name, 2, on ? BG : FG, 26, y + 2, bg);
    char v[12]; int d = daysOf(cs[k]); if (!timeValid()) snprintf(v, sizeof v, "--"); else if (cs[k].mode == 0) snprintf(v, sizeof v, "%dD", d); else snprintf(v, sizeof v, d >= 0 ? "T-%dD" : "+%dD", d >= 0 ? d : -d);
    if (strlen(cs[k].name) <= 10) txt(v, 2, on ? BG : OR, 236 - 12 * strlen(v), y + 2, bg);
  }
  if (!timeValid()) txt(HAS_WIFI ? "NO CLOCK: T = WIFI TIME, M = BY HAND" : "NO CLOCK: M = SET BY HAND", 1, OR, 4, 114);
  else if (msg.length() && millis() < msgUntil) txt(msg.c_str(), 1, OR, 4, 114);
  foot(HAS_WIFI ? "N NEW  ENT OPEN  X DEL  T TIME  W Z M" : "N NEW  ENT OPEN  X DEL  Z ZONE  M TIME");
}

static void drawView() {
  Counter& c = cs[sel]; int64_t e = elapsed(c, naiveNow()); bool until = c.mode == 1, passed = until && e <= 0;
  gfx.fillScreen(BG);
  char nm[24]; snprintf(nm, sizeof nm, "%.13s", c.name); bar(nm, until ? "UNTIL" : "SINCE");
  icon(c.icon, 212, 26, 3, OR);
  Span s = split(until && e < 0 ? -e : e); if (!timeValid()) s = split(0);
  char b[24]; snprintf(b, sizeof b, "%d", s.days); int w = 36 * strlen(b);
  txt(b, 6, passed ? OR : FG, 8, 26);
  txt(passed ? (e == 0 ? "TODAY" : "DAYS AGO") : (until ? "DAYS LEFT" : "DAYS"), 2, DIM, 8 + w + 8, 52);
  snprintf(b, sizeof b, "%02d:%02d:%02d", s.h, s.m, s.s); ctr(b, 4, FG, 76);
  char l[48];
  if (!until && timeValid()) {
    int d = s.days; int nx = nextMilestone(d); Ymd a = {c.y, c.mo, c.d}, nowd; int y, m, dd; cv::civilFromDays((int32_t)cv::floorDiv(naiveNow(), 86400), &nowd.y, &nowd.m, &nowd.d);
    ymdDiff(a, nowd, &y, &m, &dd); snprintf(l, sizeof l, "%dY %dM %dD   NEXT %dD IN %dD", y, m, dd, nx, nx - d);
    txt(l, 1, DIM, 4, 112);
    if (c.best > 0) { snprintf(l, sizeof l, "BEST %luD", (unsigned long)c.best); txt(l, 1, OR, 190, 112); }
  }
  foot("HOLD A START OVER  ,/ OTHER  ` BACK");
}

static void drawTyping() {
  gfx.fillScreen(BG);
  const char* t[] = {"NAME THE COUNTER", HAS_WIFI ? "WIFI NAME" : "", HAS_WIFI ? "WIFI PASSWORD" : "", "SET LOCAL TIME", "YOUR TIME ZONE"};
  bar(t[prompt], nullptr);
  const char* h[] = {"E.G. NO SUGAR  (TAB = IDEAS)", "ENTER = OK", "ENTER = OK", "YYYY-MM-DD HH:MM", "A CITY (BERLIN) OR TZ STRING"};
  txt(h[prompt], 1, DIM, 8, 28);
  gfx.fillRect(8, 44, 224, 26, FG); String s = buf; if (s.length() > 17) s = s.substring(s.length() - 17);
  txt((s + "_").c_str(), 2, BG, 12, 50, FG);
  if (prompt == P_TZ) { int i = tz::findCity(buf.c_str()); if (i >= 0) txt((String(tz::CITIES[i].name) + " " + tz::CITIES[i].tz).c_str(), 1, OR, 8, 84); else if (tz::parse(buf.c_str()).ok) txt("TZ STRING OK", 1, OR, 8, 84); }
  txt("ENTER OK   ` CANCEL", 1, DIM, 4, 125);
}

static void drawPickIcon() {
  gfx.fillScreen(BG); bar("PICK AN ICON", nullptr);
  for (int i = 0; i < 6; i++) { int x = 12 + i * 37; if (i == iconSel) gfx.drawRect(x - 3, 42, 34, 34, OR); icon(i, x, 45, 3, i == iconSel ? OR : FG); }
  ctr(draft.name, 2, FG, 92); foot(",/ MOVE   ENTER OK");
}
static void drawPickMode() {
  gfx.fillScreen(BG); bar("WHAT TO COUNT?", nullptr);
  gfx.fillRect(10, 34, 105, 50, draft.mode == 0 ? FG : BG); if (draft.mode != 0) gfx.drawRect(10, 34, 105, 50, DIM);
  gfx.fillRect(125, 34, 105, 50, draft.mode == 1 ? FG : BG); if (draft.mode != 1) gfx.drawRect(125, 34, 105, 50, DIM);
  txt("SINCE", 2, draft.mode == 0 ? BG : FG, 28, 44, draft.mode == 0 ? FG : BG); txt("A DATE", 2, draft.mode == 0 ? BG : FG, 22, 62, draft.mode == 0 ? FG : BG);
  txt("UNTIL", 2, draft.mode == 1 ? BG : FG, 143, 44, draft.mode == 1 ? FG : BG); txt("A DATE", 2, draft.mode == 1 ? BG : FG, 137, 62, draft.mode == 1 ? FG : BG);
  txt(draft.mode == 0 ? "HOW LONG WITHOUT..." : "COUNTDOWN TO A DAY", 1, DIM, 8, 96); foot(",/ SWITCH   ENTER OK");
}

static void drawDrum() {
  gfx.fillScreen(BG); bar(draft.mode == 0 ? "SINCE WHEN?" : "UNTIL WHEN?", nullptr);
  gfx.setClipRect(0, 21, 240, 100);
  static const char* MN[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
  const int cx[3] = {50, 120, 190};
  for (int k = 0; k < 3; k++) {
    Drum& d = drums[k]; int base = (int)lroundf(d.pos);
    for (int r = -3; r <= 3; r++) {
      int idx = base + r; float y = 72 + (idx - d.pos) * 24; int v = idx;
      if (d.wrap) { int n = d.hi - d.lo + 1; v = d.lo + (((idx - d.lo) % n) + n) % n; } else if (idx < d.lo || idx > d.hi) continue;
      char t[8]; if (k == 1) snprintf(t, sizeof t, "%s", MN[v - 1]); else snprintf(t, sizeof t, k == 0 ? "%02d" : "%d", v);
      float dist = fabsf(idx - d.pos); uint16_t c = dist < 0.5f ? (k == drumSel ? OR : FG) : DIM;
      txt(t, 2, c, cx[k] - 6 * (int)strlen(t), (int)y - 8, BG);
    }
  }
  gfx.clearClipRect();
  gfx.drawFastHLine(8, 58, 224, DIM); gfx.drawFastHLine(8, 86, 224, DIM);
  gfx.drawRect(cx[drumSel] - 38, 56, 76, 32, OR);
  foot(",/ DRUM ;. SPIN TILT ENT OK I FLIP");
}

static void drawConfirm() {
  gfx.fillScreen(BG);
  if (st == CONFIRM_RESET) {
    bar("START OVER?", nullptr); ctr("THAT'S OK. IT HAPPENS.", 1, FG, 32);
    char b[40]; snprintf(b, sizeof b, "YOUR BEST STAYS: %d DAYS", (int)(cs[sel].best > (uint32_t)daysOf(cs[sel]) ? cs[sel].best : daysOf(cs[sel]))); ctr(b, 1, OR, 50);
    ctr("EVERY NEW DAY COUNTS AGAIN.", 1, DIM, 66); foot("ENTER = NEW START    ` = KEEP GOING");
  } else { bar("DELETE?", nullptr); ctr(cs[sel].name, 2, FG, 40); foot("Y = DELETE    ANY OTHER KEY = KEEP"); }
}

static void drawCeleb() {
  gfx.fillScreen(BG);
  for (auto& d : dots) { gfx.fillRect((int)d.x, (int)d.y, 4, 4, d.c == 0 ? OR : (d.c == 1 ? FG : DIM)); }
  char b[24]; if (celebVal == 0) snprintf(b, sizeof b, "TODAY!"); else if (celebVal % 365 == 0) snprintf(b, sizeof b, celebVal == 365 ? "1 YEAR!" : "%d YEARS!", celebVal / 365); else snprintf(b, sizeof b, "%d DAYS!", celebVal);
  if (celebVal % 365 == 0 && celebVal > 365) snprintf(b, sizeof b, "%d YEARS!", celebVal / 365);
  int sz = 6; while (sz > 2 && (int)strlen(b) * 6 * sz > 236) sz--;
  gfx.fillRect(0, 44, 240, 8 * sz + 12, BG); ctr(b, sz, OR, 50);
  ctr(cs[celebIdx].name, 2, FG, 50 + 8 * sz + 12); ctr("NICE ONE.", 1, DIM, 110);
}

static void startCeleb(int i, int v) {
  celebIdx = i; celebVal = v; celebStart = millis(); st = CELEB;
  for (auto& d : dots) { d.x = random(0, 240); d.y = random(-120, 0); d.vy = 40 + random(0, 80); d.c = random(0, 3); }
  const int n[] = {523, 659, 784, 1047, 784, 1047}; for (int f : n) { M5Cardputer.Speaker.tone(f, 90); delay(110); }
}

static void startDrum() {
  int64_t n = naiveNow(); int y, m, d; cv::civilFromDays((int32_t)cv::floorDiv(n, 86400), &y, &m, &d); drumToday = n;
  drums[0].setup(1, 31, false, d); drums[1].setup(1, 12, true, m);
  if (draft.mode == 0) drums[2].setup(1970, y, false, y); else drums[2].setup(y, 2100, false, y);
  drumSel = 0; st = DRUM;
}
static void finishDrum() {
  int y = drums[2].value(), m = drums[1].value(), d = dayClamp(y, m, drums[0].value());
  int64_t n = naiveNow(); int ty, tm_, td; cv::civilFromDays((int32_t)cv::floorDiv(n, 86400), &ty, &tm_, &td);
  draft.y = y; draft.mo = m; draft.d = d; draft.hh = draft.mi = 0;
  if (draft.mode == 0 && draft.when() > n) { y = ty; m = tm_; d = td; draft.y = y; draft.mo = m; draft.d = d; }   // a 'since' date cannot be in the future
  if (y == ty && m == tm_ && d == td) { int sod = (int)(n - cv::floorDiv(n, 86400) * 86400); draft.hh = sod / 3600; draft.mi = sod % 3600 / 60; }
  int days = (int)(elapsed(draft, n) / 86400); draft.cel = draft.mode == 0 ? milestoneCrossed(0, days < 0 ? 0 : days) : (elapsed(draft, n) <= 0 ? 1 : 0); draft.best = 0;
  if (nc < MAXC) { cs[nc++] = draft; sel = nc - 1; saveAll(); }
  st = LIST;
}

void setup() {
  auto cfg = M5.config(); M5Cardputer.begin(cfg, true); M5Cardputer.Display.setRotation(1); launcher::armReturn();
  auto& d = M5Cardputer.Display; BG = BLACK; FG = d.color565(238, 234, 226); OR = d.color565(255, 140, 0); DIM = d.color565(120, 120, 116);
  gfx.createSprite(240, 135); vol::apply(180);
  prefs.begin("days", false); loadAll();
  if (M5.Rtc.isEnabled()) { m5::rtc_datetime_t dt; if (M5.Rtc.getDateTime(&dt) && dt.date.year >= 2024) setUtc(cv::naive(dt.date.year, dt.date.month, dt.date.date, dt.time.hours, dt.time.minutes, dt.time.seconds)); }
}

static void submitText() {
  if (prompt == P_NAME) {
    if (!buf.length()) return;
    memset(&draft, 0, sizeof draft); cleanName(buf.c_str(), draft.name); iconSel = draft.icon; st = PICK_ICON;
    for (int i = 0; i < 3; i++) if (buf == PRESETS[i]) iconSel = PRESET_ICON[i];
  }
#if HAS_WIFI
  else if (prompt == P_SSID) { ssid = buf; buf = ""; prompt = P_PASS; }
  else if (prompt == P_PASS) { pass = buf; settings::setWifi(ssid, pass); say("WIFI SAVED FOR ALL APPS"); st = LIST; }   // the shared network
#endif
  else if (prompt == P_TZ) {
    int i = tz::findCity(buf.c_str()); String s = i >= 0 ? String(tz::CITIES[i].tz) : buf; tz::Tz t = tz::parse(s.c_str());
    if (t.ok) { homeTz = t; tzStr = s; prefs.putString("tz", tzStr); say("TIME ZONE SET"); } else say("BAD TIME ZONE"); st = LIST;
  } else if (prompt == P_TIME) {
    int y, mo, d, h, mi;
    if (sscanf(buf.c_str(), "%d-%d-%d %d:%d", &y, &mo, &d, &h, &mi) == 5 && mo >= 1 && mo <= 12 && y >= 2024 && d >= 1 && d <= cv::daysInMonth(y, mo) && h < 24 && mi < 60) { setUtc(tz::localToUtc(homeTz, cv::naive(y, mo, d, h, mi, 0))); say("TIME SET"); } else say("BAD DATE");
    st = LIST;
  }
}

static void appLoop();
void loop() { appLoop(); launcher::poll(3000); vol::overlay(); }
static void appLoop() {
  vol::update();
  unsigned long now = millis();
  char c = 0; bool enter = false, del = false, tab = false, anyKey = false, typed = false;
  if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) { auto k = M5Cardputer.Keyboard.keysState(); enter = k.enter; del = k.del; tab = k.tab; anyKey = true; for (char ch : k.word) c = ch; if (st == TYPING) { typed = true; if (enter) submitText(); else if (del) { if (buf.length()) buf.remove(buf.length() - 1); } else if (c == '`') st = LIST; else if (tab && prompt == P_NAME) { static int pi = 0; buf = PRESETS[pi]; pi = (pi + 1) % 3; } else for (char ch : k.word) if (buf.length() < 40) buf += (prompt == P_NAME || prompt == P_TZ) ? (char)toupper(ch) : ch; anyKey = false; } }
  bool a = M5Cardputer.BtnA.wasPressed();
  if (typed) { enter = del = tab = false; c = 0; }

  switch (st) {
    case LIST:
      if (c == ';' && sel > 0) sel--; else if (c == '.' && sel + 1 < nc) sel++;
      else if (enter && nc) st = VIEW;
      else if (c == 'n') { if (nc < MAXC) { buf = ""; prompt = P_NAME; st = TYPING; } else say("MAX 8 COUNTERS"); }
      else if (c == 'x' && nc) st = CONFIRM_DEL;
#if HAS_WIFI
      else if (c == 't') { drawList(); gfx.pushSprite(0, 0); say("SYNCING...", 20000); drawList(); gfx.pushSprite(0, 0); syncTime(); }
      else if (c == 'w') { String wp; settings::wifiOr(buf, wp, ssid, pass); prompt = P_SSID; st = TYPING; }
#endif
      else if (c == 'z') { buf = ""; prompt = P_TZ; st = TYPING; }
      else if (c == 'm') { buf = ""; prompt = P_TIME; st = TYPING; }
      break;
    case VIEW:
      if (c == '`' || del) st = LIST; else if (c == ',' && sel > 0) sel--; else if (c == '/' && sel + 1 < nc) sel++;
      if (M5Cardputer.BtnA.pressedFor(1500)) { st = CONFIRM_RESET; M5Cardputer.Speaker.tone(440, 120); }
      break;
    case PICK_ICON:
      if (c == ',' && iconSel > 0) iconSel--; else if (c == '/' && iconSel < 5) iconSel++; else if (enter || a) { draft.icon = iconSel; draft.mode = 0; st = PICK_MODE; } else if (c == '`') st = LIST;
      break;
    case PICK_MODE:
      if (c == ',' || c == '/') draft.mode ^= 1; else if (enter || a) { if (timeValid()) startDrum(); else { say(HAS_WIFI ? "SET THE CLOCK FIRST (T OR M)" : "SET THE CLOCK FIRST (M)"); st = LIST; } } else if (c == '`') st = LIST;
      break;
    case DRUM: {
      if (c == ',' && drumSel > 0) drumSel--; else if (c == '/' && drumSel < 2) drumSel++;
      else if (c == ';') drums[drumSel].kick(-7); else if (c == '.') drums[drumSel].kick(7);
      else if (c == 'i') { tiltInvert = !tiltInvert; prefs.putBool("inv", tiltInvert); }
      else if (enter || a) finishDrum(); else if (c == '`') st = LIST;
      break;
    }
    case CONFIRM_RESET:
      if (enter) { Counter& k = cs[sel]; uint32_t cur = daysOf(k); if (cur > k.best) k.best = cur; int64_t n = naiveNow(); int y, m, d; cv::civilFromDays((int32_t)cv::floorDiv(n, 86400), &y, &m, &d); int sod = (int)(n - cv::floorDiv(n, 86400) * 86400);
        k.y = y; k.mo = m; k.d = d; k.hh = sod / 3600; k.mi = sod % 3600 / 60; k.cel = 0; saveAll(); say("NEW START. YOU'VE GOT THIS."); st = VIEW; M5Cardputer.Speaker.tone(660, 120); }
      else if (c == '`' || del) st = VIEW;
      break;
    case CONFIRM_DEL:
      if (c == 'y') { for (int i = sel; i < nc - 1; i++) cs[i] = cs[i + 1]; nc--; if (sel >= nc) sel = nc ? nc - 1 : 0; saveAll(); st = LIST; } else if (anyKey) st = LIST;
      break;
    case CELEB:
      if (anyKey || a || now - celebStart > 6000) st = VIEW;
      break;
    default: break;
  }
  if (st == CONFIRM_RESET || st == CONFIRM_DEL) { /* keys handled above */ }

  // milestones, once per second
  if (now - lastTick >= 1000 && timeValid()) {
    lastTick = now;
    for (int i = 0; i < nc && st != CELEB && st != TYPING && st != DRUM; i++) {
      int64_t e = elapsed(cs[i], naiveNow());
      if (cs[i].mode == 0) { int d = e < 0 ? 0 : (int)(e / 86400); int m = milestoneCrossed(cs[i].cel, d); if (m) { cs[i].cel = m; saveAll(); sel = i; startCeleb(i, m); } }
      else if (e <= 0 && cs[i].cel == 0) { cs[i].cel = 1; saveAll(); sel = i; startCeleb(i, 0); }
    }
  }

  // frame
  int period = (st == DRUM || st == CELEB) ? 30 : 250;
  if (vol::expired() || now - lastFrame >= (unsigned long)period || anyKey || typed || enter || c) {
    float dt = lastFrame ? (now - lastFrame) / 1000.0f : 0.03f; if (dt > 0.1f) dt = 0.1f; lastFrame = now;
    if (st == DRUM) {
      float ax = 0, ay = 0, az = 0; M5.Imu.update(); M5.Imu.getAccel(&ax, &ay, &az);
      float drive = tiltVel(tiltInvert ? -ax : ax);
      int ym = drums[2].value(), mm = drums[1].value(); int dim = cv::daysInMonth(ym, mm); drums[0].hi = dim; if (drums[0].pos > dim) { drums[0].pos = (float)dim; drums[0].vel = 0; }
      int clicks = 0; for (int k = 0; k < 3; k++) clicks += drums[k].step(dt, k == drumSel ? drive : 0);
      if (clicks) M5Cardputer.Speaker.tone(2600, 5);
    }
    if (st == CELEB) for (auto& d : dots) { d.y += d.vy * dt; if (d.y > 135) { d.y = -4; d.x = random(0, 240); } }
    switch (st) {
      case LIST: drawList(); break; case VIEW: drawView(); break; case TYPING: drawTyping(); break; case PICK_ICON: drawPickIcon(); break;
      case PICK_MODE: drawPickMode(); break; case DRUM: drawDrum(); break; case CONFIRM_RESET: case CONFIRM_DEL: drawConfirm(); break; case CELEB: drawCeleb(); break;
    }
    if (st == VIEW && msg.length() && millis() < msgUntil) txt(msg.c_str(), 1, OR, 4, 100);
    gfx.pushSprite(0, 0);
  }
}
