// puzzles: 12 puzzle levels for the M5Cardputer ADV. Rules live in the pure headers, drawing in draw.h.
#include <M5Cardputer.h>
#include <shared_volume.h>
#include <launcher_return.h>
#include <Preferences.h>
#include "draw.h"

using namespace pz;

// Board orientation differs between revisions: flip with -DTILT_X_SIGN=-1 / -DTILT_Y_SIGN=-1.
#ifndef TILT_X_SIGN
#define TILT_X_SIGN 1
#endif
#ifndef TILT_Y_SIGN
#define TILT_Y_SIGN 1
#endif

static M5Canvas cv(&M5Cardputer.Display);
static Preferences prefs;
static Progress prog;
static View V;
static Rng rng;
static bool sound = true;
static int level = -1;  // -1 = menu
static uint32_t levelStart = 0;
static CheatMatcher cheat;

static Lights Lg; static Slide Sl; static Hanoi Hn; static Sokoban Sk; static CodeBreaker Mm;
static Echo Si; static Maze Mz; static Safe Sf; static Nonogram No; static Pipes Fl; static Mines Mn;

// echo timing
static uint32_t echoT0 = 0, echoLitUntil = 0, echoWrongAt = 0;
static int echoLastLit = -1;
// finale morse timeline
static const int MAXSEG = 40;
static uint32_t segStart[MAXSEG], segDur[MAXSEG];
static int nseg = 0;
static uint32_t morseCycle = 0, morseT0 = 0, morseLastT = 0;

struct In {
  bool up = false, down = false, left = false, right = false, ok = false, enter = false, btn = false,
       space = false, del = false, back = false, tab = false;
  char ch = 0;
};

static void beep(int hz, int ms) { if (sound) M5Cardputer.Speaker.tone(hz, ms); }

static void savePrefs() {
  Saved s = pack(prog);
  prefs.putBytes("prog", &s, sizeof s);
  prefs.putBool("snd", sound);
}

static In readInput() {
  In in;
  vol::update();
  if (M5Cardputer.BtnA.wasPressed()) in.btn = true;
  if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
    auto ks = M5Cardputer.Keyboard.keysState();
    in.enter = ks.enter; in.del = ks.del; in.tab = ks.tab; in.space = ks.space;
    for (char c : ks.word) {
      switch (c) {
        case ';': in.up = true; break;
        case '.': in.down = true; break;
        case ',': in.left = true; break;
        case '/': in.right = true; break;
        case '`': in.back = true; break;
        case ' ': in.space = true; break;
        default: break;
      }
      in.ch = c;
    }
  }
  in.ok = in.enter || in.btn || in.space;
  return in;
}

static void readTilt(float& roll, float& pitch) {
  float ax = 0, ay = 0, az = 0;
  M5.Imu.getAccel(&ax, &ay, &az);
  roll = TILT_X_SIGN * ax; pitch = TILT_Y_SIGN * ay;
  if (M5Cardputer.Keyboard.isKeyPressed(',')) roll -= 0.6f;
  if (M5Cardputer.Keyboard.isKeyPressed('/')) roll += 0.6f;
  if (M5Cardputer.Keyboard.isKeyPressed(';')) pitch -= 0.6f;
  if (M5Cardputer.Keyboard.isKeyPressed('.')) pitch += 0.6f;
}

static void melodyWin() {
  static const int f[4] = {523, 659, 784, 1047};
  for (int i = 0; i < 4; i++) { beep(f[i], 90); delay(100); }
}

static void win() {
  if (V.won) return;
  V.elapsed = millis() - levelStart;
  V.won = true;
  V.newBest = prog.complete(level, V.elapsed);
  savePrefs();
  melodyWin();
}

// ---- finale morse
static void buildMorse() {
  const uint32_t U = 150;
  uint32_t t = 800; nseg = 0;
  for (const char* w = FINALE_WORD; *w; w++) {
    for (const char* m = morseOf(*w); *m; m++) {
      uint32_t d = (*m == '.') ? U : 3 * U;
      if (nseg < MAXSEG) { segStart[nseg] = t; segDur[nseg] = d; nseg++; }
      t += d + U;
    }
    t += 2 * U;
  }
  morseCycle = t + 5 * U;
}

static void startMorse() { morseT0 = millis(); morseLastT = 0; }

static void updateMorse(uint32_t now) {
  V.morseOn = false;
  if (V.finalePhase != 0) return;
  uint32_t t = (now - morseT0) % morseCycle;
  if (t < morseLastT) morseLastT = 0;  // wrapped
  for (int i = 0; i < nseg; i++) {
    if (segStart[i] > morseLastT && segStart[i] <= t) beep(650, segDur[i]);
    if (t >= segStart[i] && t < segStart[i] + segDur[i]) V.morseOn = true;
  }
  morseLastT = t;
}

static void startEchoShow(uint32_t now, uint32_t delayMs = 0) {
  V.echoPhase = 0; V.lit = -1; echoT0 = now + delayMs; echoLastLit = -1;
}

static void openLevel(int i) {
  level = i;
  rng.seed(micros() ^ esp_random());
  uint32_t now = millis();
  levelStart = now;
  V = View(); V.sound = sound;
  switch (i) {
    case 0: Lg.generate(rng); break;
    case 1: Sl.generate(rng); break;
    case 2: Hn.reset(4); V.cx = 0; break;
    case 3: Sk.load(SOKO_LEVEL, SOKO_ROWS); break;
    case 4: Mm.generate(rng); break;
    case 5: Si.start(rng); V.round = 1; startEchoShow(now, 600); break;
    case 6: Mz.generate(rng); break;
    case 7: Sf.generate(rng); break;
    case 8: No.load(NONO_HEART); break;
    case 9: Fl.load(PIPES_LEVEL); V.cx = 0; break;
    case 10: Mn.reset(rng.next()); break;
    case 11: buildMorse(); startMorse(); break;
  }
}

static void toMenu() { level = -1; V = View(); V.sel = 0; }

static void updateMenu(const In& in) {
  static int sel = 0;
  if (in.left && sel % 4 > 0) sel--;
  if (in.right && sel % 4 < 3) sel++;
  if (in.up && sel >= 4) sel -= 4;
  if (in.down && sel < 8) sel += 4;
  V.sel = sel;
  if (in.ch) {
    if (cheat.feed(in.ch)) { prog.cheat = true; beep(1047, 80); delay(90); beep(1319, 80); delay(90); beep(1568, 160); }
    if (in.ch == 'm') { sound = !sound; savePrefs(); beep(660, 40); }
  }
  if (in.ok) {
    if (prog.unlocked(sel)) { beep(880, 40); openLevel(sel); }
    else beep(200, 120);
  }
}

static void restartLevel() { openLevel(level); }

static void updateLevel(const In& in, uint32_t now, float dt) {
  if (in.back) { toMenu(); return; }
  if (V.won) { if (in.ok) toMenu(); return; }
  V.elapsed = now - levelStart;
  V.t = now - levelStart;
  switch (level) {
    case 0:
      if (in.left && V.cx > 0) V.cx--; if (in.right && V.cx < 4) V.cx++;
      if (in.up && V.cy > 0) V.cy--; if (in.down && V.cy < 4) V.cy++;
      if (in.ch == 'r') { restartLevel(); break; }
      if (in.ok) { beep(500, 25); if (Lg.play(V.cx, V.cy)) win(); }
      break;
    case 1: {
      Dir d; bool any = true;
      if (in.up) d = UP; else if (in.down) d = DOWN; else if (in.left) d = LEFT; else if (in.right) d = RIGHT; else any = false;
      if (in.ch == 'r') { restartLevel(); break; }
      if (any && Sl.slideTile(d)) { beep(700, 15); if (Sl.solved()) win(); }
      break;
    }
    case 2: {
      if (in.left && V.cx > 0) V.cx--; if (in.right && V.cx < 2) V.cx++;
      bool act = in.ok;
      if (in.ch >= '1' && in.ch <= '3') { V.cx = in.ch - '1'; act = true; }
      if (act) {
        if (V.held < 0) { if (Hn.cnt[V.cx]) { V.held = V.cx; beep(600, 25); } else beep(200, 80); }
        else if (V.held == V.cx) { V.held = -1; beep(400, 25); }
        else if (Hn.move(V.held, V.cx)) { V.held = -1; beep(800, 30); if (Hn.solved()) win(); }
        else beep(200, 100);
      }
      break;
    }
    case 3: {
      Dir d; bool any = true;
      if (in.up) d = UP; else if (in.down) d = DOWN; else if (in.left) d = LEFT; else if (in.right) d = RIGHT; else any = false;
      if (in.ch == 'u') Sk.undo();
      if (in.ch == 'r') { Sk.load(SOKO_LEVEL, SOKO_ROWS); break; }
      if (any && Sk.move(d)) { beep(500, 10); if (Sk.solved()) win(); }
      break;
    }
    case 4: {
      if (in.ch == 'r') { restartLevel(); break; }
      if (Mm.won || Mm.lost()) break;
      if (in.ch >= '1' && in.ch <= '6' && V.blen < 4) { V.buf[V.blen++] = in.ch; V.buf[V.blen] = 0; beep(900, 15); }
      if (in.del && V.blen > 0) V.buf[--V.blen] = 0;
      if (in.ok && V.blen == 4) {
        uint8_t g[4]; for (int i = 0; i < 4; i++) g[i] = V.buf[i] - '0';
        Mm.submit(g); V.blen = 0; V.buf[0] = 0;
        if (Mm.won) win(); else if (Mm.lost()) { V.lost = true; beep(150, 400); }
      }
      break;
    }
    case 5: {
      if (V.echoPhase == 0) {
        int32_t e = (int32_t)(now - echoT0) - 600;
        if (e >= 0) {
          int idx = e / 650, within = e % 650;
          if (idx >= Si.len) { V.echoPhase = 1; V.lit = -1; Si.retry(); break; }
          V.lit = within < 450 ? Si.seq[idx] : -1;
          if (V.lit >= 0 && V.lit != echoLastLit) beep(Echo::freq(V.lit), 400);
          echoLastLit = V.lit >= 0 ? V.lit : -1;
          if (V.lit < 0) echoLastLit = -1;
        }
      } else if (V.echoPhase == 1) {
        if (V.lit >= 0 && now > echoLitUntil) V.lit = -1;
        int b = in.up ? 0 : in.left ? 1 : in.right ? 2 : in.down ? 3 : -1;
        if (b >= 0) {
          V.lit = b; echoLitUntil = now + 200; beep(Echo::freq(b), 200);
          Echo::Result r = Si.input(b);
          if (r == Echo::WRONG) { V.echoPhase = 2; echoWrongAt = now; beep(110, 500); }
          else if (r == Echo::ROUND_DONE) { V.round = Si.len; startEchoShow(now, 700); }
          else if (r == Echo::WIN) { V.round = Echo::ROUNDS; win(); }
        }
      } else if (now - echoWrongAt > 1000) { startEchoShow(now, 300); }
      break;
    }
    case 6: {
      float roll, pitch; readTilt(roll, pitch);
      Mz.step(roll, pitch, dt);
      if (Mz.reachedGoal()) win();
      break;
    }
    case 7: {
      float roll, pitch; readTilt(roll, pitch);
      float t = fabsf(roll) < 0.1f ? 0.f : (roll > 0 ? roll - 0.1f : roll + 0.1f);
      int ticks = Sf.rotate(t * 70.f * dt);
      if (ticks) {
        int w = Sf.whole(), c = Sf.code[Sf.stage];
        int dist = abs(w - c); if (dist > 50) dist = 100 - dist;
        if (dist == 0) { beep(2600, 25); }              // the click
        else beep(900 + (dist < 25 ? (25 - dist) * 25 : 0), 6);
      }
      if (in.ok) {
        if (Sf.press()) { beep(1500, 60); delay(70); beep(2000, 80); if (Sf.open) win(); }
        else beep(120, 300);
      }
      break;
    }
    case 8: {
      if (in.left && V.cx > 0) V.cx--; if (in.right && V.cx < 7) V.cx++;
      if (in.up && V.cy > 0) V.cy--; if (in.down && V.cy < 7) V.cy++;
      if (in.ok) { No.toggleFill(V.cx, V.cy); beep(600, 12); }
      if (in.ch == 'x') No.toggleMark(V.cx, V.cy);
      if (in.ok && No.solved()) win();
      break;
    }
    case 9: {
      Dir d; bool any = true;
      if (in.up) d = UP; else if (in.down) d = DOWN; else if (in.left) d = LEFT; else if (in.right) d = RIGHT; else any = false;
      if (any) Fl.move(d);
      if (in.ok) { Fl.press(); beep(500, 15); }
      if (in.ch == 'r') Fl.reset();
      V.cx = Fl.cursor % 6; V.cy = Fl.cursor / 6;
      if (Fl.solved()) win();
      break;
    }
    case 10: {
      if (in.ch == 'r') { restartLevel(); break; }
      if (Mn.dead) break;
      if (in.left && V.cx > 0) V.cx--; if (in.right && V.cx < 7) V.cx++;
      if (in.up && V.cy > 0) V.cy--; if (in.down && V.cy < 7) V.cy++;
      if (in.ch == 'f') { Mn.toggleFlag(V.cx, V.cy); beep(400, 15); }
      if (in.ok) {
        Mn.reveal(V.cx, V.cy);
        if (Mn.dead) beep(100, 500); else { beep(800, 10); if (Mn.won()) win(); }
      }
      break;
    }
    case 11: {
      if (in.tab || in.ch == '?') V.chart = !V.chart;
      updateMorse(now);
      if (V.chart) break;
      if (V.finalePhase == 0) {
        if (in.btn) startMorse();
        if (in.ch >= 'a' && in.ch <= 'z' && V.blen < 8) { V.buf[V.blen++] = in.ch; V.buf[V.blen] = 0; }
        if (in.del && V.blen > 0) V.buf[--V.blen] = 0;
        if (in.enter) {
          if (wordMatches(V.buf)) { V.finalePhase = 1; V.blen = 0; V.buf[0] = 0; beep(1047, 80); }
          else { V.blen = 0; V.buf[0] = 0; beep(150, 250); }
        }
      } else {
        if (((in.ch >= '0' && in.ch <= '9') || in.space) && V.blen < 18) { V.buf[V.blen++] = in.space ? ' ' : in.ch; V.buf[V.blen] = 0; }
        if (in.del && V.blen > 0) V.buf[--V.blen] = 0;
        if (in.enter) {
          if (codeMatches(V.buf)) win();
          else { V.blen = 0; V.buf[0] = 0; beep(150, 250); }
        }
      }
      break;
    }
  }
}

static void render() {
  if (level < 0) { drawMenu(cv, prog, V); return; }
  switch (level) {
    case 0: drawLights(cv, Lg, V); break;
    case 1: drawSlide(cv, Sl, V); break;
    case 2: drawHanoi(cv, Hn, V); break;
    case 3: drawSoko(cv, Sk, V); break;
    case 4: drawCode(cv, Mm, V); break;
    case 5: drawEcho(cv, Si, V); break;
    case 6: drawMaze(cv, Mz, V); break;
    case 7: drawSafe(cv, Sf, V); break;
    case 8: drawNono(cv, No, V); break;
    case 9: drawPipes(cv, Fl, V); break;
    case 10: drawMines(cv, Mn, V); break;
    case 11: drawFinale(cv, V); break;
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
  cv.createSprite(240, 135);
  prefs.begin("puzzles", false);
  Saved s;
  if (prefs.getBytesLength("prog") == sizeof s) { prefs.getBytes("prog", &s, sizeof s); unpack(s, prog); }
  sound = prefs.getBool("snd", true);
  toMenu();
}

static void appLoop();
void loop() { appLoop(); launcher::poll(); vol::overlay(); }
static void appLoop() {
  static uint32_t last = millis();
  uint32_t now = millis();
  float dt = (now - last) / 1000.f;
  last = now;
  In in = readInput();
  if (level < 0) updateMenu(in); else updateLevel(in, now, dt);
  render();
  cv.pushSprite(0, 0);
  delay(level == 6 || level == 7 ? 8 : 20);
}
