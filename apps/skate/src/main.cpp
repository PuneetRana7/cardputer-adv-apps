// skate: street tricks on a skateboard for the M5Stack Cardputer ADV. Side view, the street scrolls by.
// Space (or BtnA) = ollie; in the air the arrow keys (; . , /) = tricks, two at once = a combo trick; Space in the air = grab.
// On a rail Left/Right keep the balance. Tab opens the menu. WASD also work as arrows.
// Logic and drawing live in app.h / logic.h (host-tested); this file reads keys, plays sound, keeps the best score in NVS
// (namespace "skate" only) and shows the canvas. G0 (BtnA) is never required: under the launcher BtnA held 1.5 s returns to
// it (launcher::poll), a short press is just one more jump.
#include <M5Cardputer.h>
#include <shared_volume.h>
#include <launcher_return.h>
#include <Preferences.h>
#include "app.h"

using namespace sk;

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

// Keys are read as a held-mask every scan; only new presses (held now, not held before) act, so a held arrow tricks once.
static Input readInput() {
  Input in;
  auto& kb = M5Cardputer.Keyboard;
  static int prevMask = 0;   // bits: 0-3 arrows U D L R, 4 space, 5 enter, 6 tab
  static bool btnWas = false;
  if (M5Cardputer.BtnA.wasPressed()) { in.jump = true; in.ok = true; btnWas = true; }
  int mask = 0;
  if (kb.isPressed()) {
    auto ks = kb.keysState();
    if (ks.space) mask |= 16;
    if (ks.enter) mask |= 32;
    if (ks.tab) mask |= 64;
    for (char c : ks.word) {
      if (c == ';' || c == 'w') mask |= 1;
      else if (c == '.' || c == 's') mask |= 2;
      else if (c == ',' || c == 'a') mask |= 4;
      else if (c == '/' || c == 'd') mask |= 8;
    }
  }
  int fresh = mask & ~prevMask;
  in.dirs = (uint8_t)(fresh & 15);
  if (fresh & 16) { in.jump = true; in.ok = true; }
  if (fresh & 32) in.ok = true;
  if (fresh & 64) in.menu = true;
  in.jumpHeld = (mask & 16) != 0;
  prevMask = mask;
  (void)btnWas;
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
  prefs.begin("skate", false);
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
