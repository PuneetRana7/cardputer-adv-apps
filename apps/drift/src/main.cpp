// drift: top-down drift game for the M5Stack Cardputer ADV. A/D (or , /) steer, W (or ;) gas, S (or .) brake and reverse,
// Space handbrake, Tab menu. Score = slip angle x speed x time, chained into a multiplier; a hit on the barrier loses the drift.
// Logic and drawing live in app.h / logic.h (host-tested); this file reads keys, plays sound, keeps the records in NVS
// (namespace "drift" only) and shows the canvas. G0 (BtnA) is never required: under the launcher BtnA held 1.5 s returns to it.
#include <M5Cardputer.h>
#include <shared_volume.h>
#include <launcher_return.h>
#include <Preferences.h>
#include "app.h"

using namespace dr;

struct CanvasGfx : gx::Gfx {
  M5Canvas& c;
  explicit CanvasGfx(M5Canvas& cv) : c(cv) {}
  void clear(uint16_t col) override { c.fillSprite(col); }
  void fillRect(int x, int y, int w, int h, uint16_t col) override { c.fillRect(x, y, w, h, col); }
  void drawRect(int x, int y, int w, int h, uint16_t col) override { c.drawRect(x, y, w, h, col); }
  void line(int x0, int y0, int x1, int y1, uint16_t col) override { c.drawLine(x0, y0, x1, y1, col); }
  void fillCircle(int x, int y, int r, uint16_t col) override { c.fillCircle(x, y, r, col); }
  void drawCircle(int x, int y, int r, uint16_t col) override { c.drawCircle(x, y, r, col); }
  void fillTri(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t col) override { c.fillTriangle(x0, y0, x1, y1, x2, y2, col); }
  void text(int x, int y, int size, uint16_t fg, uint16_t bg, const char* s) override {
    c.setTextSize(size);
    if (bg == gx::NOBG) c.setTextColor(fg); else c.setTextColor(fg, bg);
    c.setCursor(x, y); c.print(s);
  }
};

static M5Canvas cv(&M5Cardputer.Display);
static CanvasGfx gfx(cv);
static Preferences prefs;
static App app;

static uint32_t hwRandom() { return esp_random(); }
static void playTone(int hz, int ms) { M5Cardputer.Speaker.tone(hz, ms); }   // volume: shared (Fn + "-" / "=")

static void save() {
  Saved s = app.pack();
  prefs.putBytes("st", &s, sizeof s);
}

// Held keys steer the car; edges drive the menus. Arrows are Fn + ; . , / on the device, the same four keys as W A S D here.
static Input readInput() {
  Input in;
  auto& kb = M5Cardputer.Keyboard;
  static bool pOk = false, pTab = false, pU = false, pD = false, pL = false, pR = false;
  bool l = kb.isKeyPressed('a') || kb.isKeyPressed(','), r = kb.isKeyPressed('d') || kb.isKeyPressed('/');
  bool u = kb.isKeyPressed('w') || kb.isKeyPressed(';'), d = kb.isKeyPressed('s') || kb.isKeyPressed('.');
  auto ks = kb.keysState();
  bool space = kb.isKeyPressed(' ') || ks.space;
  in.steer = (r ? 1.0f : 0.0f) - (l ? 1.0f : 0.0f);
  in.gas = u; in.brake = d; in.hand = space;
  bool ok = ks.enter || space, tab = ks.tab;
  in.ok = ok && !pOk; in.menu = tab && !pTab; in.up = u && !pU; in.down = d && !pD; in.left = l && !pL; in.right = r && !pR;
  pOk = ok; pTab = tab; pU = u; pD = d; pL = l; pR = r;
  return in;
}

void setup() {
  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true);
  launcher::armReturn();   // under the launcher: next reset returns to it
  M5Cardputer.Display.setRotation(1);
  vol::apply(140);
  cv.setColorDepth(16);
  cv.createSprite(gx::W, gx::H);
  prefs.begin("drift", false);
  Saved s;
  bool have = prefs.getBytesLength("st") == sizeof s && prefs.getBytes("st", &s, sizeof s) == sizeof s;
  app.begin(hwRandom, have ? &s : nullptr);
}

static void appLoop();
void loop() { appLoop(); launcher::poll(); vol::overlay(); }
static void appLoop() {
  static uint32_t lastDraw = 0;
  uint32_t now = millis();
  vol::update();
  Input in = readInput();
  app.update(in, now);
  int hz, ms;
  while (app.takeTone(now, hz, ms)) playTone(hz, ms);
  if (app.dirty) { app.dirty = false; save(); }
  if (now - lastDraw >= 33) {
    lastDraw = now;
    app.draw(gfx);
    cv.pushSprite(0, 0);
  }
  delay(2);
}
