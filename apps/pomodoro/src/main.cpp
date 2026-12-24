// pomodoro (Cardputer ADV): focus timer 25/5 with a long break after 4, a task name typed on the keyboard, statistics in NVS,
// CSV export to microSD, an optional IMU "stand up" check on breaks, and JSON events to the computer over BLE and USB serial.
#include <M5Cardputer.h>
#include <shared_volume.h>
#include <launcher_return.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <NimBLEDevice.h>
#include <SD.h>
#include <SPI.h>
#include <vector>
#include <math.h>
#include "config.h"
#include "pomo_logic.h"

#define SVC_UUID "5e2b0c60-4f1a-4a8d-8c3e-2b7d9e1f6a01"
#define RX_UUID  "5e2b0c61-4f1a-4a8d-8c3e-2b7d9e1f6a01"
#define TX_UUID  "5e2b0c62-4f1a-4a8d-8c3e-2b7d9e1f6a01"

// ---- state ----
static PmCfg cfg;
static PmTimer timer;
static PsStats stats;
static PmStand stand;
static char task[20] = "";
static bool cfgDirty = false, statsDirty = false;
static unsigned long saveAt = 0, lastTick = 0, lastDraw = 0, lastImu = 0, nagAt = 0;
static bool dirty = true, sdOk = false;
enum { V_TIMER = 0, V_STATS = 1, V_SET = 2 };
static int view = V_TIMER, setSel = 0;
static char typed[10] = ""; static const char* flashMsg = nullptr; static unsigned long flashUntil = 0;

// ---- clock: RTC if the board has one, else host sync, else a date typed in settings, else the last saved time ----
static bool clockKnown = false, clockConfirmed = false; static long long clockBase = 0; static unsigned long clockMs = 0;
static long long nowLocal() { return clockBase + (long long)((millis() - clockMs) / 1000); }
static int32_t today() { return clockKnown ? (int32_t)(nowLocal() / 86400) : 0; }
static int minuteOfDay() { return clockConfirmed ? (int)((nowLocal() % 86400) / 60) : -1; }
static void setClock(long long local, bool confirmed) { clockBase = local; clockMs = millis(); clockKnown = true; clockConfirmed = confirmed; }

// ---- BLE + serial JSON ----
static NimBLECharacteristic* txChar = nullptr;
static volatile bool bleConnected = false;
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static String bleRxBuf; static std::vector<String> bleLines;

static void bleSend(const String& line) {
  if (!txChar || !bleConnected) return;
  String s = line + "\n";
  for (size_t i = 0; i < s.length(); i += 20) { txChar->setValue((const uint8_t*)s.c_str() + i, min((size_t)20, s.length() - i)); txChar->notify(); delay(15); }
}
static void reply(const String& out) { Serial.println(out); bleSend(out); }
class SrvCb : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer*) override { bleConnected = true; }
  void onDisconnect(NimBLEServer*) override { bleConnected = false; NimBLEDevice::startAdvertising(); }
};
class RxCb : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c) override {
    std::string v = c->getValue();
    portENTER_CRITICAL(&mux);
    for (char ch : v) {
      if (ch == '\n') { if (bleRxBuf.length()) bleLines.push_back(bleRxBuf); bleRxBuf = ""; }
      else if (bleRxBuf.length() < 512) bleRxBuf += ch;
    }
    portEXIT_CRITICAL(&mux);
  }
};
static void bleInit() {
  NimBLEDevice::init(PM_BLE_NAME);
  NimBLEServer* srv = NimBLEDevice::createServer(); srv->setCallbacks(new SrvCb());
  NimBLEService* svc = srv->createService(SVC_UUID);
  NimBLECharacteristic* rx = svc->createCharacteristic(RX_UUID, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
  rx->setCallbacks(new RxCb());
  txChar = svc->createCharacteristic(TX_UUID, NIMBLE_PROPERTY::NOTIFY);
  svc->start();
  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  adv->addServiceUUID(SVC_UUID); adv->setScanResponse(true); adv->start();
}

// ---- persistence ----
static void markDirty(bool c, bool s) { if (c) cfgDirty = true; if (s) statsDirty = true; saveAt = millis() + 1500; }
static void loadAll() {
  pm_cfg_default(cfg, PM_DEFAULT_WORK, PM_DEFAULT_SHORT, PM_DEFAULT_LONG, PM_DEFAULT_EVERY, PM_DEFAULT_VOLUME);
  ps_clear(stats);
  Preferences p; p.begin("pomodoro", true);
  if (p.getBytesLength("cfg") == sizeof cfg) p.getBytes("cfg", &cfg, sizeof cfg);
  if (p.getBytesLength("stats") == sizeof stats) p.getBytes("stats", &stats, sizeof stats);
  String t = p.getString("task", ""); snprintf(task, sizeof task, "%s", t.c_str());
  long long last = (long long)p.getULong64("lastts", 0);
  p.end();
  pm_cfg_fix(cfg);
  if (stats.nDays < 0 || stats.nDays > PS_DAYS || stats.nTasks < 0 || stats.nTasks > PS_TASKS) ps_clear(stats);
  if (M5.Rtc.isEnabled()) {
    auto dt = M5.Rtc.getDateTime();
    if (dt.date.year >= 2024) { setClock((long long)pm_days_from_civil(dt.date.year, dt.date.month, dt.date.date) * 86400 + dt.time.hours * 3600 + dt.time.minutes * 60 + dt.time.seconds, true); return; }
  }
  if (last > 0) setClock(last, false);
}
static void saveIfDue() {
  if ((!cfgDirty && !statsDirty) || millis() < saveAt) return;
  Preferences p; p.begin("pomodoro", false);
  if (cfgDirty) p.putBytes("cfg", &cfg, sizeof cfg);
  if (statsDirty) p.putBytes("stats", &stats, sizeof stats);
  p.putString("task", task);
  if (clockKnown) p.putULong64("lastts", (uint64_t)nowLocal());
  p.end(); cfgDirty = statsDirty = false;
}

// ---- sound: short soft note sequences, non-blocking ----
struct Note { uint16_t hz, ms; };
static const Note S_WORK_DONE[] = {{784, 120}, {1175, 240}};
static const Note S_BREAK_DONE[] = {{880, 100}, {660, 100}, {880, 220}};
static const Note S_TICK[] = {{1000, 40}};
static const Note S_NAG[] = {{660, 90}, {660, 90}};
static const Note* seq = nullptr; static int seqN = 0, seqI = 0; static unsigned long seqAt = 0;
#define PLAY(a) do { seq = a; seqN = sizeof(a) / sizeof(a[0]); seqI = 0; seqAt = 0; vol::apply(cfg.volume); } while (0)
static void soundTick() {
  if (!seq || millis() < seqAt) return;
  if (seqI >= seqN) { seq = nullptr; return; }
  if (cfg.volume) M5Cardputer.Speaker.tone(seq[seqI].hz, seq[seqI].ms);
  seqAt = millis() + seq[seqI].ms + 30; seqI++;
}

// ---- SD export ----
static bool sdWrite(const char* path, const char* data, bool append) {
  File f = SD.open(path, append ? FILE_APPEND : FILE_WRITE); if (!f) return false;
  f.print(data); f.close(); return true;
}
static bool exportCsv() {
  if (!sdOk) return false;
  SD.mkdir(PM_SD_DIR);
  static char buf[PS_DAYS * 36 + 80];
  ps_csv_days(stats, buf, sizeof buf);
  SD.remove(PM_SD_DIR "/days.csv");
  if (!sdWrite(PM_SD_DIR "/days.csv", buf, false)) return false;
  ps_csv_tasks(stats, buf, sizeof buf);
  SD.remove(PM_SD_DIR "/tasks.csv");
  return sdWrite(PM_SD_DIR "/tasks.csv", buf, false);
}
static void logEventSd(const char* t, int minutes) {
  if (!sdOk) return;
  SD.mkdir(PM_SD_DIR);
  bool fresh = !SD.exists(PM_SD_DIR "/log.csv");
  if (fresh) sdWrite(PM_SD_DIR "/log.csv", "date,time,task,minutes\n", true);
  char line[80]; ps_csv_event(line, sizeof line, today(), minuteOfDay(), t, minutes);
  sdWrite(PM_SD_DIR "/log.csv", line, true);
}

// ---- events ----
static void onPhaseEvent(PmEvent ev) {
  if (ev == PM_WORK_DONE) {
    ps_record(stats, today(), task, cfg.work); markDirty(false, true);
    char j[160]; pm_json_done(j, sizeof j, task, cfg.work, ps_count_on(stats, today()));
    reply(j); logEventSd(task, cfg.work);
    PLAY(S_WORK_DONE);
  } else if (ev == PM_BREAK_DONE) PLAY(S_BREAK_DONE);
  if (timer.phase != PM_WORK) { pm_stand_reset(stand); nagAt = millis() + 45000; }
  dirty = true;
}

static void handleLine(const String& line) {
  JsonDocument doc;
  if (deserializeJson(doc, line)) { reply("{\"error\":\"bad_json\"}"); return; }
  String cmd = doc["cmd"] | "";
  if (cmd == "time") {
    long long now = doc["now"] | 0LL; int tz = doc["tz"] | 0;
    if (now < 1700000000LL) { reply("{\"error\":\"bad_time\"}"); return; }
    setClock(now + (long long)tz * 60, true); markDirty(false, false); reply("{\"ok\":true}");
  } else if (cmd == "task") {
    snprintf(task, sizeof task, "%s", (const char*)(doc["name"] | "")); markDirty(false, false); dirty = true; reply("{\"ok\":true}");
  } else if (cmd == "stats") {
    char j[160]; pm_json_stats(j, sizeof j, stats, today(), ps_minutes_on(stats, today())); reply(j);
  } else reply("{\"error\":\"bad_cmd\"}");
  dirty = true;
}

// ---- UI: mono + orange ----
static uint16_t C_BG, C_FG, C_OR, C_DIM, C_RD;
static void bar(M5GFX& d, const char* l, const char* r) {
  d.fillRect(0, 0, 240, 16, C_FG); d.setTextSize(2); d.setTextColor(C_BG, C_FG);
  d.setCursor(4, 1); d.print(l); d.setCursor(236 - 12 * strlen(r), 1); d.print(r);
}
static const char* phaseName() { return timer.phase == PM_WORK ? "FOCUS" : (timer.phase == PM_SHORT ? "BREAK" : "LONG BREAK"); }

static void drawTimer(M5GFX& d) {
  char l[20], big[8];
  if (timer.phase == PM_WORK) snprintf(l, sizeof l, "FOCUS %d/%d", timer.sessions + 1, cfg.every); else snprintf(l, sizeof l, "%s", phaseName());
  bar(d, l, timer.running ? (bleConnected ? "BLE" : "RUN") : "PAUSE");
  pm_fmt(timer.remMs, big, sizeof big);
  bool work = timer.phase == PM_WORK;
  uint16_t plate = work ? C_FG : C_BG, ink = work ? C_BG : C_OR;
  d.fillRect(0, 19, 240, 60, plate);
  if (work) d.fillRect(6, 25, 12, 12, C_OR);
  d.setTextSize(7); d.setTextColor(ink, plate); d.setCursor((240 - 5 * 42) / 2, 24); d.print(big);
  int total = pm_total_ms(timer, cfg), done = total - timer.remMs; if (done < 0) done = 0;
  d.drawRect(0, 82, 240, 5, C_DIM); d.fillRect(0, 82, (int)(240L * done / total), 5, C_OR);
  if (!work && cfg.stand && timer.running) {   // stand-up prompt on breaks
    d.setTextSize(2); d.setTextColor(stand.stood ? C_DIM : C_OR, C_BG); d.setCursor(4, 92);
    d.print(stand.stood ? "STOOD UP  OK" : (((millis() / 600) & 1) ? "STAND UP!" : "         "));
  } else {
    d.setTextSize(2); d.setTextColor(C_FG, C_BG); d.setCursor(4, 92); d.print("> ");
    int n = strlen(task); d.print(task + (n > 17 ? n - 17 : 0)); if ((millis() / 500) & 1) d.print("_");
  }
  d.setTextSize(1); d.setTextColor(C_DIM, C_BG);
  d.setCursor(4, 115); d.printf("TODAY %d  WEEK %d  STREAK %dD%s", ps_count_on(stats, today()), ps_week(stats, today()), ps_streak(stats, today()), clockConfirmed ? "" : " ?");
  d.setCursor(4, 125); d.print("BTN START/PAUSE  HOLD RESET  TAB");
}

static void drawStats(M5GFX& d) {
  int32_t t = today(); int y, m, dd; pm_civil_from_days(t, &y, &m, &dd);
  char hd[16]; if (clockKnown) snprintf(hd, sizeof hd, "%04d-%02d-%02d", y, m, dd); else snprintf(hd, sizeof hd, "NO DATE");
  bar(d, "STATS", hd);
  d.setTextSize(2); d.setTextColor(C_FG, C_BG);
  d.setCursor(4, 22); d.printf("TODAY %d", ps_count_on(stats, t));
  d.setCursor(4, 40); d.printf("MIN %d", ps_minutes_on(stats, t));
  d.setCursor(4, 58); d.printf("WEEK %d", ps_week(stats, t));
  d.setCursor(4, 76); d.setTextColor(C_OR, C_BG); d.printf("STREAK %dD", ps_streak(stats, t));
  int mx = 1; for (int k = 0; k < 7; k++) mx = max(mx, ps_count_on(stats, t - 6 + k));
  const char* wd = "SMTWTFS";
  for (int k = 0; k < 7; k++) {   // last 7 days, today on the right
    int c = ps_count_on(stats, t - 6 + k), h = c * 40 / mx, x = 140 + k * 14;
    d.fillRect(x, 66 - h, 10, h, k == 6 ? C_OR : C_FG); d.drawFastHLine(x, 67, 10, C_DIM);
    d.setTextSize(1); d.setTextColor(C_DIM, C_BG); d.setCursor(x + 2, 71); d.print(wd[pm_weekday(t - 6 + k)]);
  }
  d.setTextSize(1); d.setTextColor(C_DIM, C_BG);
  for (int r = 0; r < 2; r++) {
    int i = ps_top_task(stats, r); if (i < 0) break;
    d.setCursor(4, 99 + r * 10); d.printf("%d %-19s %3d", r + 1, stats.tasks[i].name, stats.tasks[i].count);
  }
  d.setCursor(4, 125); d.print("TASKS BY SESSIONS  TAB");
}

static const char* SET_NAME[] = {"WORK MIN", "SHORT MIN", "LONG MIN", "LONG EVERY", "AUTO NEXT", "STAND CHECK", "VOLUME", "DATE", "TIME", "EXPORT SD"};
#define SET_N 10
static void setValue(int i, char* o, size_t n) {
  switch (i) {
    case 0: snprintf(o, n, "%d", cfg.work); break; case 1: snprintf(o, n, "%d", cfg.shortB); break; case 2: snprintf(o, n, "%d", cfg.longB); break;
    case 3: snprintf(o, n, "%d", cfg.every); break; case 4: snprintf(o, n, "%s", cfg.autoNext ? "ON" : "OFF"); break;
    case 5: snprintf(o, n, "%s", cfg.stand ? "ON" : "OFF"); break; case 6: snprintf(o, n, "%d/10", vol::level()); break;
    case 7: { if (typed[0] && setSel == 7) { snprintf(o, n, "%s", typed); break; } int y, m, d; pm_civil_from_days(today(), &y, &m, &d); if (clockKnown) snprintf(o, n, "%04d%02d%02d", y, m, d); else snprintf(o, n, "????????"); break; }
    case 8: { if (typed[0] && setSel == 8) { snprintf(o, n, "%s", typed); break; } int mo = minuteOfDay(); if (mo >= 0) snprintf(o, n, "%02d%02d", mo / 60, mo % 60); else snprintf(o, n, "????"); break; }
    default: snprintf(o, n, "%s", sdOk ? "ENTER" : "NO SD");
  }
}
static void setChange(int i, int dir) {
  switch (i) {
    case 0: cfg.work = pm_clamp(cfg.work + dir, 1, 120); break; case 1: cfg.shortB = pm_clamp(cfg.shortB + dir, 1, 60); break;
    case 2: cfg.longB = pm_clamp(cfg.longB + dir, 1, 90); break; case 3: cfg.every = pm_clamp(cfg.every + dir, 2, 12); break;
    case 4: cfg.autoNext = !cfg.autoNext; break; case 5: cfg.stand = !cfg.stand; break;
    case 6: vol::setLevel(vol::level() + dir); return;   // shared level, same as Fn + - / =
    default: return;
  }
  pm_apply_cfg(timer, cfg); markDirty(true, false);
}
static void applyTyped() {                       // DATE needs 8 digits, TIME needs 4
  int n = strlen(typed);
  if (setSel == 7 && n == 8) {
    int v = atoi(typed), y = v / 10000, m = (v / 100) % 100, d = v % 100;
    if (pm_date_ok(y, m, d)) { long long tod = clockKnown ? nowLocal() % 86400 : 12 * 3600; setClock((long long)pm_days_from_civil(y, m, d) * 86400 + tod, true); markDirty(false, false); }
    typed[0] = 0;
  } else if (setSel == 8 && n == 4) {
    int v = atoi(typed), h = v / 100, mi = v % 100;
    if (h < 24 && mi < 60) { long long day = clockKnown ? nowLocal() / 86400 : 0; setClock(day * 86400 + h * 3600 + mi * 60, true); markDirty(false, false); }
    typed[0] = 0;
  }
}
static void drawSettings(M5GFX& d) {
  bar(d, "SETTINGS", "TAB");
  int first = setSel < 3 ? 0 : (setSel > SET_N - 3 ? SET_N - 5 : setSel - 2);
  d.setTextSize(2);
  for (int r = 0; r < 5; r++) {
    int i = first + r, y = 22 + r * 21; char v[16]; setValue(i, v, sizeof v); bool sel = i == setSel;
    if (sel) d.fillRect(0, y - 2, 240, 20, C_OR);
    d.setTextColor(sel ? C_BG : C_FG, sel ? C_OR : C_BG);
    d.setCursor(6, y); d.print(SET_NAME[i]); d.setCursor(234 - 12 * strlen(v), y); d.print(v);
  }
  d.setTextSize(1); d.setTextColor(C_DIM, C_BG); d.setCursor(4, 127); d.print(";. ITEM  ,/ CHANGE  DIGITS=DATE/TIME");
}
static void draw() {
  auto& d = M5Cardputer.Display; d.fillScreen(C_BG);
  if (view == V_TIMER) drawTimer(d); else if (view == V_STATS) drawStats(d); else drawSettings(d);
  if (flashMsg && millis() < flashUntil) {
    d.fillRect(20, 50, 200, 34, C_OR); d.setTextSize(2); d.setTextColor(C_BG, C_OR);
    d.setCursor(120 - 6 * strlen(flashMsg), 59); d.print(flashMsg);
  }
}
static void flash(const char* m) { flashMsg = m; flashUntil = millis() + 1400; dirty = true; }

static void handleKeys() {
  if (M5Cardputer.BtnA.wasHold()) { pm_reset(timer, cfg); pm_stand_reset(stand); PLAY(S_TICK); flash("RESET"); }
  else if (M5Cardputer.BtnA.wasClicked() && view == V_TIMER) {
    pm_toggle(timer); PLAY(S_TICK); dirty = true;
    if (timer.running && timer.phase != PM_WORK) { pm_stand_reset(stand); nagAt = millis() + 45000; }
  }
  if (!(M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed())) return;
  auto ks = M5Cardputer.Keyboard.keysState(); dirty = true;
  if (ks.tab) { view = (view + 1) % 3; typed[0] = 0; return; }
  if (ks.opt) { pm_skip(timer, cfg); flash("SKIPPED"); return; }
  for (char c : ks.word) {
    if (view == V_TIMER) {
      int n = strlen(task);
      if (n < (int)sizeof task - 1 && c >= ' ' && c < 127) { task[n] = c; task[n + 1] = 0; markDirty(false, false); }
    } else if (view == V_SET) {
      if (c == ';') { setSel = (setSel + SET_N - 1) % SET_N; typed[0] = 0; }
      else if (c == '.') { setSel = (setSel + 1) % SET_N; typed[0] = 0; }
      else if (c == ',') setChange(setSel, -1);
      else if (c == '/') setChange(setSel, +1);
      else if (c >= '0' && c <= '9' && (setSel == 7 || setSel == 8)) { int n = strlen(typed); if (n < 8) { typed[n] = c; typed[n + 1] = 0; applyTyped(); } }
    }
  }
  if (ks.del) {
    if (view == V_TIMER) { int n = strlen(task); if (n) { task[n - 1] = 0; markDirty(false, false); } }
    else if (view == V_SET && typed[0]) typed[strlen(typed) - 1] = 0;
  }
  if (ks.enter) {
    if (view == V_SET && setSel == 9) flash(exportCsv() ? "SAVED TO SD" : "NO SD CARD");
    else if (view == V_SET && setSel >= 5 && setSel <= 6) setChange(setSel, 1);
    else if (view == V_TIMER) { PLAY(S_TICK); markDirty(false, false); }
  }
}

void setup() {
  auto c = M5.config();
  M5Cardputer.begin(c, true);
  launcher::armReturn();   // under the launcher: next reset returns to it
  M5Cardputer.Display.setRotation(1);
  M5Cardputer.Display.setBrightness(PM_BRIGHTNESS);
  M5Cardputer.BtnA.setHoldThresh(PM_LONG_PRESS_MS);
  auto& d = M5Cardputer.Display;
  C_BG = BLACK; C_FG = d.color565(238, 234, 226); C_OR = d.color565(255, 140, 0); C_DIM = d.color565(120, 120, 116); C_RD = d.color565(220, 40, 30);
  Serial.begin(115200);
  loadAll();
  cfg.volume = PM_DEFAULT_VOLUME;   // the volume row is the shared level now; this stays the base the level scales
  pm_reset(timer, cfg); pm_stand_reset(stand);
  vol::apply(cfg.volume);
  SPI.begin(40, 39, 14, 12); sdOk = SD.begin(12, SPI, 25000000);
  bleInit();
  lastTick = millis();
  draw();
}

static void appLoop();
void loop() { appLoop(); launcher::poll(); vol::overlay(); }
static void appLoop() {
  vol::update();
  static String rx;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n') { if (rx.length()) handleLine(rx); rx = ""; } else if (rx.length() < 512) rx += c;
  }
  while (true) {
    String l; portENTER_CRITICAL(&mux);
    if (!bleLines.empty()) { l = bleLines.front(); bleLines.erase(bleLines.begin()); }
    portEXIT_CRITICAL(&mux);
    if (!l.length()) break;
    handleLine(l);
  }
  handleKeys();
  unsigned long now = millis();
  PmEvent ev = pm_tick(timer, cfg, now - lastTick); lastTick = now;
  if (ev) onPhaseEvent(ev);

  if (cfg.stand && timer.running && timer.phase != PM_WORK && now - lastImu >= 66) {      // ~15 Hz
    lastImu = now; float ax, ay, az;
    if (M5.Imu.getAccel(&ax, &ay, &az)) {
      bool was = stand.stood; pm_stand_feed(stand, (int32_t)(sqrtf(ax * ax + ay * ay + az * az) * 1000.0f));
      if (stand.stood && !was) { ps_stand_done(stats, today()); markDirty(false, true); PLAY(S_TICK); }
    }
    if (!stand.stood && now >= nagAt) { nagAt = now + 45000; PLAY(S_NAG); }
  }
  soundTick(); saveIfDue();
  if (dirty || vol::expired() || now - lastDraw > 250) { dirty = false; lastDraw = now; draw(); }
}
