// Card Critter: a pet to raise. Play mini-games -> XP and coins -> level up -> shop upgrades -> harder -> rebirth.
// Rules are in economy.h / minigames.h, drawing in draw.h; this file does input, sound, NVS and the BLE/serial
// task events (a closed task is a treat for the pet).
#include <M5Cardputer.h>
#include <shared_volume.h>
#include <launcher_return.h>
#include <Preferences.h>
#include <NimBLEDevice.h>
#include <time.h>
#include "draw.h"

using namespace tg;

#define NUS_SVC "6e400001-b5a3-f393-e0a9-e50e24dcca9e"
#define NUS_RX  "6e400002-b5a3-f393-e0a9-e50e24dcca9e"
// Which accelerometer axis is "left/right" depends on the board revision; flip with -DTILT_SIGN=-1.
#ifndef TILT_SIGN
#define TILT_SIGN 1
#endif

enum Scr : uint8_t { S_HOME, S_SELECT, S_PLAY, S_RESULT, S_SHOP, S_EVOLVE, S_REBIRTH };

static M5Canvas cv(&M5Cardputer.Display);
static Preferences prefs;   // namespace "tama2" (the signer's keys live elsewhere and are never touched)
static State st;
static View V;
static Scr scr = S_HOME;
static Catch Ca; static Beat Be; static Guess Gu; static Stroke Sk;
static float tiltBase = 0;
static bool evoPending = false;
static unsigned long lastHostMs = 0, lastTick = 0, lastSave = 0, napEnd = 0;
static bool hostSeen = false;
static String serialBuf;
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static String bleBuf, bleLine;
static volatile bool bleHasLine = false;

static void beep(int hz, int ms) { if (st.sound) M5Cardputer.Speaker.tone(hz, ms); }
static void jingle(const int* hz, int n, int ms) { for (int i = 0; i < n; i++) { beep(hz[i], ms); delay(ms + 10); } }
static void toast(const char* s) { snprintf(V.msg, sizeof V.msg, "%s", s); V.msgUntil = millis() + 2000; }

// seconds since a fixed date from the RTC, 0 when the clock is not set
static uint32_t rtcNow() {
  if (!M5.Rtc.isEnabled()) return 0;
  auto d = M5.Rtc.getDateTime();
  if (d.date.year < 2024) return 0;
  struct tm t = {};
  t.tm_year = d.date.year - 1900; t.tm_mon = d.date.month - 1; t.tm_mday = d.date.date;
  t.tm_hour = d.time.hours; t.tm_min = d.time.minutes; t.tm_sec = d.time.seconds;
  return (uint32_t)mktime(&t);
}

static void save() {
  Saved v = pack(st);
  prefs.putBytes("s", &v, sizeof v);
  uint32_t n = rtcNow(); if (n) prefs.putUInt("seen", n);
}

static void checkEvolution(int stageBefore) {
  if (stageOf(st.level) != stageBefore) { V.evoFrom = stageBefore; evoPending = true; }
}

static void onEvent(EventType e) {
  if (e == EV_NONE) return;
  int sg = stageOf(st.level);
  applyEvent(st, e);
  hostSeen = true; lastHostMs = millis();
  if (e == EV_TASK_DONE) { toast("TASK DONE! treat +40 food"); static const int j[] = {880, 1175, 1568}; jingle(j, 3, 70); }
  else if (e == EV_OVERDUE) { toast("task late... pet is sad"); beep(300, 150); }
  else toast("agent blocked");
  checkEvolution(sg);
  if (evoPending && scr == S_HOME) { scr = S_EVOLVE; evoPending = false; }
  save();
}

class RxCb : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c) override {
    std::string v = c->getValue();
    portENTER_CRITICAL(&mux);
    for (char ch : v) {
      if (ch == '\n' || ch == '\r') { if (bleBuf.length()) { bleLine = bleBuf; bleBuf = ""; bleHasLine = true; } }
      else if (bleBuf.length() < 200) bleBuf += ch;
    }
    portEXIT_CRITICAL(&mux);
  }
};

static void bleInit() {
  NimBLEDevice::init("cardputer-agent-pet");
  NimBLEServer* s = NimBLEDevice::createServer();
  NimBLEService* svc = s->createService(NUS_SVC);
  NimBLECharacteristic* rx = svc->createCharacteristic(NUS_RX, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
  rx->setCallbacks(new RxCb());
  svc->start();
  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  adv->addServiceUUID(NUS_SVC);
  adv->start();
  s->advertiseOnDisconnect(true);
}

static void pollHost() {
  while (Serial.available()) {
    char ch = Serial.read();
    if (ch == '\n' || ch == '\r') { if (serialBuf.length()) { onEvent(parseEvent(serialBuf.c_str())); serialBuf = ""; } }
    else if (serialBuf.length() < 200) serialBuf += ch;
  }
  if (bleHasLine) {
    String l;
    portENTER_CRITICAL(&mux); l = bleLine; bleHasLine = false; portEXIT_CRITICAL(&mux);
    onEvent(parseEvent(l.c_str()));
  }
}

// ---- game flow ---------------------------------------------------------------------------------
static float readTilt() {
  float ax = 0, ay = 0, az = 0;
  M5.Imu.getAccel(&ax, &ay, &az);
  float d = (TILT_SIGN * ax - tiltBase) / 0.35f;
  if (d > -0.1f && d < 0.1f) return 0;
  return d > 1 ? 1 : d < -1 ? -1 : d;
}

static void startGame(int g) {
  if (!(st.unlocked & (1 << g))) { toast("locked: buy it in the shop (S)"); beep(150, 120); return; }
  V.game = g;
  uint32_t seed = micros() ^ esp_random();
  switch (g) {
    case G_CATCH: { float ax = 0, ay = 0, az = 0; M5.Imu.getAccel(&ax, &ay, &az); tiltBase = TILT_SIGN * ax; Ca.reset(seed, st.level, st.up[U_BASKET]); break; }
    case G_BEAT: Be.reset(seed, st.level); break;
    case G_GUESS: Gu.reset(seed, st.level); break;
    case G_PET: Sk.reset(seed, st.level); break;
  }
  scr = S_PLAY;
  beep(880, 60);
}

static bool gameOver() {
  switch (V.game) { case G_CATCH: return Ca.over; case G_BEAT: return Be.over; case G_GUESS: return Gu.over(); default: return Sk.over; }
}
static int gamePerf() {
  switch (V.game) { case G_CATCH: return Ca.perf(); case G_BEAT: return Be.perf(); case G_GUESS: return Gu.perf(); default: return Sk.perf(); }
}

static void finishGame() {
  int sg = stageOf(st.level);
  V.rw = reward(st, V.game, gamePerf());
  checkEvolution(sg);
  scr = S_RESULT;
  if (V.rw.levels > 0) { static const int j[] = {784, 988, 1175, 1568}; jingle(j, 4, 80); }
  else if (V.rw.perf >= 50) { static const int j[] = {880, 1175}; jingle(j, 2, 70); }
  else beep(300, 200);
  save();
}

static void stepGame(float dt, const In& in) {
  switch (V.game) {
    case G_CATCH:
      Ca.step(dt, in);
      if (Ca.ev == 1) beep(1300, 25); else if (Ca.ev == 2) beep(150, 120);
      break;
    case G_BEAT: {
      Be.step(dt);
      if (in.act) { int gr = Be.tap(); if (gr == 3) beep(1568, 60); else if (gr == 2) beep(1047, 60); else beep(130, 50); }
      break;
    }
    case G_GUESS: {
      Guess::Ph before = Gu.ph;
      Gu.step(dt, in);
      if (before == Guess::PICK && Gu.ph == Guess::RESULT) beep(Gu.lastOk ? 1568 : 180, Gu.lastOk ? 120 : 250);
      break;
    }
    default:
      Sk.step(dt, in);
      if (in.act) beep(Sk.tickle ? 160 : 700 + (int)Sk.meter * 6, 25);
  }
  if (gameOver()) finishGame();
}

// ---- keys --------------------------------------------------------------------------------------------
static void goHome() { scr = S_HOME; V.nap = false; }

static void shopKey(char c) {
  if (c == ';') { V.sel = (V.sel + NSHOP - 1) % NSHOP; beep(700, 15); }
  else if (c == '.') { V.sel = (V.sel + 1) % NSHOP; beep(700, 15); }
  else if (c == '\n') {
    Buy b = buy(st, V.sel);
    switch (b) {
      case B_OK: toast("BOUGHT!"); beep(1200, 50); break;
      case B_POOR: toast("not enough coins - play more"); beep(150, 150); break;
      case B_LOCKED: { char m[32]; snprintf(m, sizeof m, "needs pet level %d", SHOP[V.sel].minLevel); toast(m); beep(150, 150); break; }
      case B_MAXED: toast("already maxed"); beep(150, 100); break;
      case B_EQUIPPED: toast("worn"); beep(900, 40); break;
      case B_UNEQUIPPED: toast("taken off"); beep(600, 40); break;
    }
    save();
  } else if (c == '`') goHome();
}

static void homeKey(char c) {
  if (c == '\n') { scr = S_SELECT; V.sel = 0; }
  else if (c == 's') { scr = S_SHOP; V.sel = 0; }
  else if (c == 'f') {
    if (eat(st) >= 0) { V.feedFx = 1; beep(900, 40); toast("yum!"); save(); }
    else { toast("no food - buy some in shop (S)"); beep(150, 120); }
  } else if (c == 't') {
    if (play(st) >= 0) { toast("wheee!"); beep(1100, 40); save(); }
    else { toast("no toys - buy one in shop (S)"); beep(150, 120); }
  } else if (c == 'z') { V.nap = true; toast("zzz... any key wakes it"); }
  else if (c == 'p') { if (canRebirth(st)) scr = S_REBIRTH; else toast("rebirth at level 20"); }
  else if (c == 'm') { st.sound = !st.sound; beep(660, 40); toast(st.sound ? "sound on" : "sound off"); save(); }
}

static void onKey(char c) {
  if (c == 'm' && scr != S_PLAY) { homeKey('m'); return; }
  switch (scr) {
    case S_HOME:
      if (V.nap) { V.nap = false; return; }
      homeKey(c); break;
    case S_SELECT:
      if (c == '`') goHome();
      else if (c >= '1' && c <= '4') startGame(c - '1');
      else if (c == '\n') startGame(V.sel);
      else if (c == ',') V.sel = V.sel ^ 1;
      else if (c == '/') V.sel = V.sel ^ 1;
      else if (c == ';' || c == '.') V.sel = (V.sel + 2) % NGAMES;
      break;
    case S_PLAY:
      if (c == '`') goHome();
      break;
    case S_RESULT:
      if (c == '\n' || c == '`') {
        if (evoPending) { scr = S_EVOLVE; evoPending = false; }
        else if (c == '\n') startGame(V.game);
        else goHome();
      }
      break;
    case S_EVOLVE: if (c == '\n' || c == '`') goHome(); break;
    case S_SHOP: shopKey(c); break;
    case S_REBIRTH:
      if (c == 'y') { rebirth(st); save(); goHome(); toast("REBORN! star earned"); static const int j[] = {523, 659, 784, 1047}; jingle(j, 4, 90); }
      else if (c == '`') goHome();
      break;
  }
}

void setup() {
  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true);
  launcher::armReturn();   // under the launcher: next reset returns to it
  M5Cardputer.Display.setRotation(1);
  vol::apply(120);
  Serial.begin(115200);
  setPalette([](int r, int g, int b) { return (uint16_t)M5Cardputer.Display.color565(r, g, b); });
  cv.setColorDepth(16);
  cv.createSprite(W, H);
  prefs.begin("tama2", false);
  Saved v;
  if (prefs.getBytesLength("s") == sizeof v) { prefs.getBytes("s", &v, sizeof v); if (!unpack(v, st)) st = State(); }
  // time spent switched off counts, but gently
  uint32_t seen = prefs.getUInt("seen", 0), now = rtcNow();
  if (seen && now > seen) { uint32_t away = now - seen; if (away > 7 * 86400u) away = 7 * 86400u; tick(st, (float)away, true); }
  bleInit();
  lastTick = millis();
}

static void appLoop();
void loop() { appLoop(); launcher::poll(); vol::overlay(); }
static void appLoop() {
  static uint32_t lastUs = micros();
  uint32_t nowUs = micros();
  float dt = (nowUs - lastUs) / 1e6f; if (dt > 0.1f) dt = 0.1f;
  lastUs = nowUs;
  unsigned long now = millis();
  vol::update();            // exactly once per frame
  pollHost();
  V.t = now;
  if (V.feedFx > 0) V.feedFx -= dt * 2;

  if (now - lastTick >= 1000) {
    uint32_t sec = (now - lastTick) / 1000;
    lastTick += sec * 1000;
    tick(st, (float)sec);
    if (V.nap) { nap(st, (float)sec); if (st.energy >= 100) V.nap = false; }
  }
  if (now - lastSave > 60000) { lastSave = now; save(); }

  In in;
  bool edge = false;
  if (M5Cardputer.BtnA.wasPressed()) { onKey('\n'); in.act = true; edge = true; }
  if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
    auto ks = M5Cardputer.Keyboard.keysState();
    if (ks.enter) { onKey('\n'); in.act = true; }
    if (ks.del) onKey('`');
    if (ks.space) in.act = true;
    for (char c : ks.word) {
      onKey(c);
      if (c == ',' || c == '/') in.act = true;
      if (c == '1' || c == ',') in.pick = 1; else if (c == '2' || c == '.') in.pick = 2; else if (c == '3' || c == '/') in.pick = 3;
    }
    edge = true;
  }
  (void)edge;
  // The key that started a game must not count as its first action.
  static Scr prev = S_HOME;
  if (scr == S_PLAY && prev != S_PLAY) { in.act = false; in.pick = 0; }
  prev = scr;

  if (scr == S_PLAY) {
    in.left = M5Cardputer.Keyboard.isKeyPressed(',') || M5Cardputer.Keyboard.isKeyPressed('a');
    in.right = M5Cardputer.Keyboard.isKeyPressed('/') || M5Cardputer.Keyboard.isKeyPressed('d');
    if (V.game == G_CATCH) in.tilt = readTilt();
    stepGame(dt, in);
  }

  switch (scr) {
    case S_HOME: drawHome(cv, st, V); break;
    case S_SELECT: drawSelect(cv, st, V); break;
    case S_PLAY:
      switch (V.game) {
        case G_CATCH: drawCatch(cv, Ca, st, V); break;
        case G_BEAT: drawBeat(cv, Be, st, V); break;
        case G_GUESS: drawGuess(cv, Gu, st, V); break;
        default: drawStroke(cv, Sk, st, V); break;
      }
      break;
    case S_RESULT: drawResult(cv, st, V); break;
    case S_SHOP: drawShop(cv, st, V); break;
    case S_EVOLVE: drawEvolve(cv, st, V); break;
    case S_REBIRTH: drawRebirth(cv, st, V); break;
  }
  if (scr == S_HOME && hostSeen && now - lastHostMs < 120000) txt(cv, "LINK", 206, 18, cDIM, cBG);
  cv.pushSprite(0, 0);
  delay(1);
}
