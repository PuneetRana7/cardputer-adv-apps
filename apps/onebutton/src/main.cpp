// onebutton: 8 games controlled by a single button (BtnA, Space as a duplicate).
// Rules live in the pure headers, drawing in draw.h.
#include <M5Cardputer.h>
#include <shared_volume.h>
#include <launcher_return.h>
#include <Preferences.h>
#include "draw.h"

using namespace ob;

static M5Canvas cv(&M5Cardputer.Display);
static Preferences prefs;
static Records rec;
static Btn btn;
static View V;
static Rng seedRng;
static bool sound = true;
static int cur = -1;           // -1 = menu
static bool ended = false;     // game-over already processed
static uint32_t overAt = 0;
static bool waitRelease = false;

static Flap Fl; static Stack St; static Copter Co; static Timing Ti; static Hook Hk;
static Rhythm Rh; static Lander La; static Duel Du;
static uint32_t lastScore = 0;
static uint32_t nextThrustTone = 0;
static bool prevGo = false;

static void beep(int hz, int ms) { if (sound) M5Cardputer.Speaker.tone(hz, ms); }

static void save() {
  Saved s = pack(rec);
  prefs.putBytes("rec", &s, sizeof s);
  prefs.putBool("snd", sound);
}

static bool buttonDown() {
  // Level-based read once per frame (M5Cardputer.update() is called in loop()).
  if (M5Cardputer.BtnA.isPressed()) return true;
  auto ks = M5Cardputer.Keyboard.keysState();
  return ks.space || M5Cardputer.Keyboard.isKeyPressed(' ');
}

static void startGame(int i) {
  cur = i; ended = false; lastScore = 0; prevGo = false;
  V.hi = rec.hi[i]; V.newRecord = false;
  uint32_t seed = micros() ^ esp_random();
  switch (i) {
    case 0: Fl.reset(seed); break;
    case 1: St.reset(); break;
    case 2: Co.reset(seed); break;
    case 3: Ti.reset(seed); break;
    case 4: Hk.reset(seed); break;
    case 5: Rh.reset(); break;
    case 6: La.reset(); break;
    case 7: Du.reset(seed); break;
  }
}

static uint32_t scoreOf() {
  switch (cur) {
    case 0: return Fl.score; case 1: return St.score; case 2: return Co.score; case 3: return Ti.score;
    case 4: return Hk.score; case 5: return Rh.score; case 6: return La.score; default: return Du.wins;
  }
}
static bool isOver() {
  switch (cur) {
    case 0: return Fl.over; case 1: return St.over; case 2: return Co.over; case 3: return Ti.over;
    case 4: return Hk.over(); case 5: return Rh.over; case 6: return La.over(); default: return Du.over;
  }
}

static void toMenu() { cur = -1; V.sel = cur < 0 ? V.sel : 0; }

static void updateGame(float dt, bool held, bool pressed, uint32_t now) {
  switch (cur) {
    case 0:
      if (pressed && !Fl.over) beep(900, 20);
      Fl.step(dt, pressed && !Fl.over);
      break;
    case 1:
      St.step(dt);
      if (pressed && !St.over) { bool ok = St.drop(); beep(ok ? 500 + 25 * (int)St.score : 140, ok ? 40 : 300); }
      break;
    case 2: Co.step(dt, held); break;
    case 3:
      Ti.step(dt);
      if (pressed && !Ti.over) { bool ok = Ti.stop(); beep(ok ? 1100 : 150, ok ? 60 : 250); }
      break;
    case 4: {
      Hook::Phase before = Hk.phase;
      Hk.step(dt, held);
      if (before == Hook::CHARGE && Hk.phase == Hook::FLY) beep(500, 60);
      if (before == Hook::FLY && Hk.phase == Hook::RESULT) beep(Hk.lastCatch ? 1500 : 200, Hk.lastCatch ? 150 : 200);
      break;
    }
    case 5:
      Rh.step(dt);
      if (pressed && !Rh.over) {
        int gr = Rh.tap();
        if (gr) beep(Rh.lastFreq, 160); else beep(120, 60);
      }
      break;
    case 6:
      if (La.state == Lander::LANDED) break;  // handled in loop()
      La.step(dt, held);
      if (La.thrusting && now >= nextThrustTone) { beep(110, 50); nextThrustTone = now + 60; }
      if (La.state == Lander::LANDED) { beep(1047, 80); }
      break;
    case 7: {
      Du.step(dt);
      bool go = Du.phase == Duel::GO;
      if (go && !prevGo) beep(1800, 400);
      prevGo = go;
      if (pressed) {
        Duel::Phase before = Du.phase;
        if (before == Duel::RESULT) { if (!Du.over && Du.t > 0.5f) Du.next(); }
        else Du.press();
      }
      break;
    }
  }
}

void setup() {
  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true);
  launcher::armReturn();   // under the launcher: next reset returns to it
  M5Cardputer.Display.setRotation(1);
  vol::apply(140);
  setPalette([](int r, int g, int b) { return (uint16_t)M5Cardputer.Display.color565(r, g, b); });
  cv.setColorDepth(16);
  cv.createSprite(W, H);
  prefs.begin("onebutton", false);
  Saved s;
  if (prefs.getBytesLength("rec") == sizeof s) { prefs.getBytes("rec", &s, sizeof s); unpack(s, rec); }
  sound = prefs.getBool("snd", true);
  V.sound = sound;
}

static void appLoop();
void loop() { appLoop(); launcher::poll(); vol::overlay(); }
static void appLoop() {
  static uint32_t lastUs = micros();
  uint32_t nowUs = micros();
  float dt = (nowUs - lastUs) / 1e6f;
  lastUs = nowUs;
  uint32_t now = millis();

  vol::update();                       // exactly once per frame
  bool down = buttonDown();
  btn.update(down, now);
  if (waitRelease) { if (!btn.held) waitRelease = false; btn.pressed = btn.shortRelease = btn.longFired = false; }
  bool held = btn.held && !waitRelease;
  V.t = now; V.held = held; V.sound = sound;

  if (cur < 0) {
    if (btn.shortRelease) { V.sel = (V.sel + 1) % GAMES; beep(700, 20); }
    if (btn.longFired) { beep(1000, 60); startGame(V.sel); waitRelease = true; }
    drawMenu(cv, rec, V);
  } else {
    bool over = isOver();
    if (!over) {
      if (cur == 6 && La.state == Lander::LANDED) {
        if (btn.shortRelease) { La.nextLevel(); beep(800, 40); }
        if (btn.longFired) { rec.submit(6, La.score); save(); toMenu(); waitRelease = true; }
      } else updateGame(dt, held, btn.pressed, now);
      uint32_t sc = scoreOf();
      if (sc > lastScore && cur != 7 && cur != 5 && cur != 3 && cur != 4 && cur != 1) beep(1300, 30);
      lastScore = sc;
      over = isOver();
      if (over && !ended) {
        ended = true; overAt = now;
        V.newRecord = rec.submit(cur, scoreOf());
        if (cur == 7 && Du.bestThisRun) rec.submitReaction(Du.bestThisRun);
        V.hi = rec.hi[cur];
        save();
        beep(150, 350);
      }
    } else if (now - overAt > 400) {
      if (btn.shortRelease) startGame(cur);
      if (btn.longFired) { toMenu(); waitRelease = true; }
    }
    switch (cur) {
      case 0: drawFlap(cv, Fl, V); break;
      case 1: drawStack(cv, St, V); break;
      case 2: drawCopter(cv, Co, V); break;
      case 3: drawTiming(cv, Ti, V); break;
      case 4: drawHook(cv, Hk, V); break;
      case 5: drawRhythm(cv, Rh, V); break;
      case 6: drawLander(cv, La, V); break;
      case 7: drawDuel(cv, Du, V, rec.bestReact); break;
    }
  }
  cv.pushSprite(0, 0);
  delay(1);
}
