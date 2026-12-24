// pager (Cardputer ADV): agents on your computer send alerts, the board plays a tune and shows them.
// Transports: BLE GATT (JSON lines, like the deadhand firmware) and Wi-Fi (HTTP POST /pager with a token).
// Message: {"from","title","body","priority":"low|normal|high|urgent","tune":"<name>"?,"now":<unix>?,"tz":<minutes>?}
#include <M5Cardputer.h>
#include <shared_volume.h>
#include <launcher_return.h>
#include <shared_settings.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WebServer.h>
#include <NimBLEDevice.h>
#include <vector>
#include "config.h"
#include "pager_logic.h"

#define SVC_UUID "7a1d0b50-3e2f-4d6a-9b8c-1f0e5a4c9d01"
#define RX_UUID  "7a1d0b51-3e2f-4d6a-9b8c-1f0e5a4c9d01"
#define TX_UUID  "7a1d0b52-3e2f-4d6a-9b8c-1f0e5a4c9d01"

// ---- state ----
static PgSettings cfg;
static PgLog logv;
static bool logDirty = false, cfgDirty = false;
static int view = 0, bodyScroll = 0;
static bool menuOn = false; static int menuSel = 0;
static bool dirty = true;
static unsigned long lastDraw = 0, flashUntil = 0, lastRepeat = 0, saveAt = 0;

static bool haveClock = false; static long long clockUnix = 0; static unsigned long clockMs = 0; static int clockTz = 0;
static int minuteOfDay() {
  if (!haveClock) return -1;
  long long t = clockUnix + (long long)((millis() - clockMs) / 1000) + (long long)clockTz * 60;
  return (int)((t / 60) % 1440 + 1440) % 1440;
}

// ---- BLE plumbing (same pattern as deadhand) ----
static NimBLECharacteristic* txChar = nullptr;
static volatile bool bleConnected = false;
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static String bleRxBuf;
static std::vector<String> bleLines;
static WebServer* http = nullptr;
static bool wifiUp = false;

static void bleSend(const String& line) {
  if (!txChar || !bleConnected) return;
  String s = line + "\n";
  for (size_t i = 0; i < s.length(); i += 20) {
    txChar->setValue((const uint8_t*)s.c_str() + i, min((size_t)20, s.length() - i));
    txChar->notify(); delay(15);
  }
}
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
      else if (bleRxBuf.length() < 1024) bleRxBuf += ch;
    }
    portEXIT_CRITICAL(&mux);
  }
};
static void bleInit() {
  NimBLEDevice::init(PG_BLE_NAME);
  NimBLEServer* srv = NimBLEDevice::createServer();
  srv->setCallbacks(new SrvCb());
  NimBLEService* svc = srv->createService(SVC_UUID);
  NimBLECharacteristic* rx = svc->createCharacteristic(RX_UUID, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
  rx->setCallbacks(new RxCb());
  txChar = svc->createCharacteristic(TX_UUID, NIMBLE_PROPERTY::NOTIFY);
  svc->start();
  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  adv->addServiceUUID(SVC_UUID); adv->setScanResponse(true); adv->start();
}

// ---- persistence ----
static void loadAll() {
  Preferences p; p.begin("pager", true);
  pg_settings_default(cfg, PG_VOLUME);
  if (p.getBytesLength("cfg") == sizeof cfg) p.getBytes("cfg", &cfg, sizeof cfg);
  pg_log_clear(logv);
  if (p.getBytesLength("log") == sizeof logv) p.getBytes("log", &logv, sizeof logv);
  p.end();
  if (logv.n < 0 || logv.n > PG_LOG_N) pg_log_clear(logv);
  for (int i = 0; i < 4; i++) if (cfg.prioTune[i] >= PG_TUNE_N) cfg.prioTune[i] = 0;
}
static void saveIfDue() {
  if ((!logDirty && !cfgDirty) || millis() < saveAt) return;
  Preferences p; p.begin("pager", false);
  if (cfgDirty) p.putBytes("cfg", &cfg, sizeof cfg);
  if (logDirty) p.putBytes("log", &logv, sizeof logv);
  p.end();
  cfgDirty = logDirty = false;
}
static void markDirty(bool l, bool c) { if (l) logDirty = true; if (c) cfgDirty = true; saveAt = millis() + 1500; }

// ---- melody player (non-blocking) ----
static PgNote notes[PG_MAX_NOTES]; static int nN = 0, nI = 0; static bool playing = false; static unsigned long nextAt = 0;
static void playTune(int idx) {
  if (idx < 0 || idx >= PG_TUNE_N) return;
  vol::apply(cfg.volume);
  nN = pg_rtttl_parse(PG_TUNES[idx].rtttl, notes, PG_MAX_NOTES); nI = 0; nextAt = 0; playing = nN > 0;
}
static void playerTick() {
  if (!playing || millis() < nextAt) return;
  if (nI >= nN) { playing = false; return; }
  PgNote& n = notes[nI++];
  if (n.hz) M5Cardputer.Speaker.tone(n.hz, n.ms * 85 / 100);
  nextAt = millis() + n.ms;
}

// ---- incoming messages ----
static String ingest(const String& body) {
  JsonDocument doc;
  if (deserializeJson(doc, body)) return "{\"ok\":false,\"error\":\"bad_json\"}";
  const char* title = doc["title"] | "";
  const char* text = doc["body"] | "";
  if (!title[0] && !text[0]) return "{\"ok\":false,\"error\":\"empty\"}";
  int prio = pg_prio_parse(doc["priority"] | "normal");
  if (prio < 0) return "{\"ok\":false,\"error\":\"bad_priority\"}";
  if (doc["now"].is<long long>() && doc["now"].as<long long>() > 1700000000LL) {
    haveClock = true; clockUnix = doc["now"].as<long long>(); clockMs = millis(); clockTz = doc["tz"] | 0;
  }
  PgMsg m; memset(&m, 0, sizeof m);
  pg_sanitize(m.from, sizeof m.from, doc["from"] | "agent");
  pg_sanitize(m.title, sizeof m.title, title);
  pg_sanitize(m.body, sizeof m.body, text);
  m.prio = (uint8_t)prio; m.ts = haveClock ? (uint32_t)(clockUnix + (millis() - clockMs) / 1000) : 0;
  pg_log_push(logv, m);
  view = 0; bodyScroll = 0; menuOn = false; markDirty(true, false);
  int tune = pg_pick_tune(cfg, prio, m.from, pg_tune_by_name(doc["tune"] | ""));
  if (pg_should_sound(cfg, prio, minuteOfDay())) playTune(tune);
  if (cfg.flash) flashUntil = millis() + 1400;
  lastRepeat = millis(); dirty = true;
  return "{\"ok\":true,\"unread\":" + String(pg_log_unread(logv)) + "}";
}

static void httpPager() {
  if (http->method() != HTTP_POST) { http->send(405, "application/json", "{\"ok\":false,\"error\":\"post_only\"}"); return; }
  if (http->header("X-Token") != String(PG_HTTP_TOKEN)) { http->send(401, "application/json", "{\"ok\":false,\"error\":\"bad_token\"}"); return; }
  String r = ingest(http->arg("plain"));
  http->send(r.indexOf("\"ok\":true") > 0 ? 200 : 400, "application/json", r);
}
// Wi-Fi: the launcher's network (Settings), else PG_WIFI_SSID from config.h. HTTP stays off until the token is set.
static void wifiInit() {
  if (!PG_HTTP_TOKEN[0] || String(PG_HTTP_TOKEN) == "change-me") return;   // HTTP off until configured
  String ssid, pass; if (!settings::wifiOr(ssid, pass, PG_WIFI_SSID, PG_WIFI_PASS)) return;
  WiFi.mode(WIFI_STA); WiFi.begin(ssid.c_str(), pass.c_str());
  http = new WebServer(PG_HTTP_PORT);
  const char* keys[] = {"X-Token"}; http->collectHeaders(keys, 1);
  http->on("/pager", httpPager);
  http->begin();
}

// ---- UI ----
static uint16_t C_BG, C_FG, C_OR, C_DIM, C_RD;
static const char* MENU_NAME[] = {"VOLUME", "LOW", "NORMAL", "HIGH", "URGENT", "QUIET HRS", "QUIET FROM", "QUIET TO", "SCREEN FLASH"};
#define MENU_N 9

static void menuValue(int i, char* o, size_t n) {
  switch (i) {
    case 0: snprintf(o, n, "%d/10", vol::level()); break;
    case 1: case 2: case 3: case 4: snprintf(o, n, "%s", PG_TUNES[cfg.prioTune[i - 1]].name); break;
    case 5: snprintf(o, n, "%s", cfg.quietOn ? "ON" : "OFF"); break;
    case 6: snprintf(o, n, "%02d:00", cfg.quietFrom); break;
    case 7: snprintf(o, n, "%02d:00", cfg.quietTo); break;
    default: snprintf(o, n, "%s", cfg.flash ? "ON" : "OFF");
  }
}
static void menuChange(int i, int dir) {
  switch (i) {
    case 0: vol::setLevel(vol::level() + dir); break;   // shared level, same as Fn + - / =
    case 1: case 2: case 3: case 4: cfg.prioTune[i - 1] = (cfg.prioTune[i - 1] + PG_TUNE_N + dir) % PG_TUNE_N; playTune(cfg.prioTune[i - 1]); break;
    case 5: cfg.quietOn = !cfg.quietOn; break;
    case 6: cfg.quietFrom = (cfg.quietFrom + 24 + dir) % 24; break;
    case 7: cfg.quietTo = (cfg.quietTo + 24 + dir) % 24; break;
    default: cfg.flash = !cfg.flash;
  }
  markDirty(false, true);
}

static uint16_t prioColor(int p) { return p >= PG_URGENT ? C_RD : (p == PG_HIGH ? C_OR : (p == PG_LOW ? C_DIM : C_FG)); }

static void drawBar(M5GFX& d, const char* l, const char* r) {
  d.fillRect(0, 0, 240, 16, C_FG); d.setTextSize(2); d.setTextColor(C_BG, C_FG);
  d.setCursor(4, 1); d.print(l);
  d.setCursor(236 - 12 * strlen(r), 1); d.print(r);
}

static void drawMenu(M5GFX& d) {
  drawBar(d, "SETTINGS", "M=BACK");
  int first = menuSel < 3 ? 0 : (menuSel > MENU_N - 3 ? MENU_N - 5 : menuSel - 2);
  d.setTextSize(2);
  for (int r = 0; r < 5; r++) {
    int i = first + r; int y = 22 + r * 21;
    char v[16]; menuValue(i, v, sizeof v);
    bool sel = i == menuSel;
    if (sel) d.fillRect(0, y - 2, 240, 20, C_OR);
    d.setTextColor(sel ? C_BG : C_FG, sel ? C_OR : C_BG);
    d.setCursor(6, y); d.print(MENU_NAME[i]);
    d.setCursor(234 - 12 * strlen(v), y); d.print(v);
  }
  d.setTextSize(1); d.setTextColor(C_DIM, C_BG);
  d.setCursor(4, 127); d.print(";/. ITEM  ,// CHANGE  ENTER=LISTEN");
}

static void drawMsg(M5GFX& d) {
  char hdr[16]; int unread = pg_log_unread(logv);
  if (logv.n == 0) {
    drawBar(d, "PAGER", bleConnected ? "BLE" : "--");
    d.setTextSize(3); d.setTextColor(C_FG, C_BG); d.setCursor(24, 40); d.print("NO MESSAGES");
    d.setTextSize(1); d.setTextColor(C_DIM, C_BG);
    d.setCursor(4, 84); d.printf("BLE  %s", PG_BLE_NAME);
    d.setCursor(4, 96); if (wifiUp) d.printf("HTTP %s:%d/pager", WiFi.localIP().toString().c_str(), PG_HTTP_PORT); else d.print("HTTP off (see config.h)");
    d.setCursor(4, 127); d.print("M=SETTINGS");
    return;
  }
  if (view >= logv.n) view = logv.n - 1;
  PgMsg& m = logv.m[view];
  snprintf(hdr, sizeof hdr, "%d/%d", view + 1, logv.n);
  char left[16]; snprintf(left, sizeof left, "%s%s", PG_PRIO_NAME[m.prio], m.read ? "" : " *");
  drawBar(d, left, hdr);
  d.setTextSize(2); d.setTextColor(prioColor(m.prio), C_BG);
  d.setCursor(4, 21); d.print(m.from);
  // title: up to 2 lines of 19 chars
  int st[6], ln[6]; int n = pg_wrap(m.title, 19, st, ln, 2);
  d.setTextColor(C_FG, C_BG);
  for (int i = 0; i < n; i++) { char t[24]; snprintf(t, sizeof t, "%.*s", ln[i], m.title + st[i]); d.setCursor(4, 40 + i * 18); d.print(t); }
  // body: 3 lines of 39 chars, scrollable
  d.setTextSize(1); d.setTextColor(C_DIM, C_BG);
  int bs[16], bl[16]; int bn = pg_wrap(m.body, 39, bs, bl, 16);
  if (bodyScroll > bn - 3) bodyScroll = bn > 3 ? bn - 3 : 0;
  for (int i = 0; i < 3 && bodyScroll + i < bn; i++) {
    char t[44]; snprintf(t, sizeof t, "%.*s", bl[bodyScroll + i], m.body + bs[bodyScroll + i]);
    d.setCursor(4, 79 + i * 10); d.print(t);
  }
  if (bn > 3) { d.setCursor(228, 79); d.print(bodyScroll > 0 ? "^" : " "); d.setCursor(228, 99); d.print(bodyScroll + 3 < bn ? "v" : " "); }
  d.fillRect(0, 112, 240, 1, C_DIM);
  d.setTextColor(C_OR, C_BG); d.setCursor(4, 116); d.printf("BTN=READ  %d UNREAD", unread);
  d.setTextColor(C_DIM, C_BG); d.setCursor(4, 127); d.print("</> MSG  ;. SCROLL  P T M");
}

static void draw() {
  auto& d = M5Cardputer.Display;
  d.fillScreen(C_BG);
  if (menuOn) drawMenu(d); else drawMsg(d);
  if (millis() < flashUntil && ((flashUntil - millis()) / 200) & 1) d.fillRect(0, 0, 240, 135, C_FG);   // vibration substitute
}

static void handleKeys() {
  if (M5Cardputer.BtnA.wasPressed() && !menuOn && logv.n > 0) {
    logv.m[view].read = 1; markDirty(true, false); dirty = true;
    int next = pg_log_oldest_unread(logv); if (next >= 0) view = next;
  }
  if (!(M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed())) return;
  auto ks = M5Cardputer.Keyboard.keysState();
  dirty = true;
  for (char c : ks.word) {
    if (c == 'm' || c == 'M' || c == '`') { menuOn = !menuOn; continue; }
    if (menuOn) {
      if (c == ';') menuSel = (menuSel + MENU_N - 1) % MENU_N;
      else if (c == '.') menuSel = (menuSel + 1) % MENU_N;
      else if (c == ',') menuChange(menuSel, -1);
      else if (c == '/') menuChange(menuSel, +1);
    } else if (logv.n > 0) {
      if (c == ',' && view > 0) { view--; bodyScroll = 0; }
      else if (c == '/' && view < logv.n - 1) { view++; bodyScroll = 0; }
      else if (c == ';' && bodyScroll > 0) bodyScroll--;
      else if (c == '.') bodyScroll++;
      else if (c == 'p' || c == 'P') playTune(pg_pick_tune(cfg, logv.m[view].prio, logv.m[view].from, -1));
      else if (c == 't' || c == 'T') {                      // cycle this sender's tune; after the last one: back to the priority default
        int i = pg_sender_find(cfg, logv.m[view].from);
        int cur = i >= 0 ? cfg.senders[i].tune : -1;
        int nxt = cur + 1 >= PG_TUNE_N ? -1 : cur + 1;
        if (pg_sender_set(cfg, logv.m[view].from, nxt)) { markDirty(false, true); if (nxt >= 0) playTune(nxt); }
      }
    }
  }
  if (ks.enter) { if (menuOn) playTune(menuSel >= 1 && menuSel <= 4 ? cfg.prioTune[menuSel - 1] : 0); else if (logv.n > 0) playTune(pg_pick_tune(cfg, logv.m[view].prio, logv.m[view].from, -1)); }
}

void setup() {
  auto c = M5.config();
  M5Cardputer.begin(c, true);
  launcher::armReturn();   // under the launcher: next reset returns to it
  M5Cardputer.Display.setRotation(1);
  M5Cardputer.Display.setBrightness(PG_BRIGHTNESS);
  auto& d = M5Cardputer.Display;
  C_BG = BLACK; C_FG = d.color565(238, 234, 226); C_OR = d.color565(255, 140, 0); C_DIM = d.color565(130, 130, 124); C_RD = d.color565(230, 50, 40);
  Serial.begin(115200);
  loadAll();
  cfg.volume = PG_VOLUME;   // the volume row is the shared level now; this stays the base the level scales
  vol::apply(cfg.volume);
  bleInit();
  wifiInit();
  draw();
}

static void appLoop();
void loop() { appLoop(); launcher::poll(); vol::overlay(); }
static void appLoop() {
  vol::update();
  static String rx;
  while (Serial.available()) {            // same JSON line over USB serial, handy for testing
    char c = Serial.read();
    if (c == '\n') { if (rx.length()) { Serial.println(ingest(rx)); } rx = ""; }
    else if (rx.length() < 1024) rx += c;
  }
  while (true) {
    String l;
    portENTER_CRITICAL(&mux);
    if (!bleLines.empty()) { l = bleLines.front(); bleLines.erase(bleLines.begin()); }
    portEXIT_CRITICAL(&mux);
    if (!l.length()) break;
    bleSend(ingest(l));
  }
  if (http) { http->handleClient(); bool up = WiFi.status() == WL_CONNECTED; if (up != wifiUp) { wifiUp = up; dirty = true; } }

  handleKeys();
  playerTick();
  int un = pg_log_oldest_unread(logv);
  if (un >= 0 && pg_repeat_due(logv.m[un].prio, true, (int)((millis() - lastRepeat) / 1000), PG_URGENT_REPEAT_S) && !playing
      && pg_should_sound(cfg, logv.m[un].prio, minuteOfDay())) {
    lastRepeat = millis(); playTune(pg_pick_tune(cfg, logv.m[un].prio, logv.m[un].from, -1));
    if (cfg.flash) flashUntil = millis() + 1000;
  }
  saveIfDue();
  if (dirty || vol::expired() || millis() < flashUntil || millis() - lastDraw > 1000) { dirty = false; lastDraw = millis(); draw(); }
}
