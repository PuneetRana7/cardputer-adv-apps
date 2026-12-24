// cruise: a driving game at sunset for the M5Stack Cardputer ADV. Hold Space for gas, S to brake, < > (or A / D) to steer,
// optionally steer by tilting the board (T). Tab opens the menu.
// Logic and drawing live in app.h / logic.h (host-tested); this file reads keys, plays sound, keeps the record in NVS
// (namespace "cruise" only) and shows the canvas. G0 (BtnA) is only a start button: under the launcher BtnA held 1.5 s
// returns to it (launcher::poll).
#include <M5Cardputer.h>
#include <shared_volume.h>
#include <launcher_return.h>
#include <Preferences.h>
#include "app.h"

using namespace cr;

// Which accelerometer axis is "roll" depends on the board revision; flip with -DTILT_SIGN=-1.
#ifndef TILT_SIGN
#define TILT_SIGN 1
#endif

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

static void save() {
  Saved s = app.pack();
  prefs.putBytes("st", &s, sizeof s);
}

static float tiltBase = 0;
static float readTilt() {
  float ax = 0, ay = 0, az = 0;
  M5.Imu.getAccel(&ax, &ay, &az);
  float v = TILT_SIGN * ax;
  if (app.calibrate) { app.calibrate = false; tiltBase = v; }
  float d = v - tiltBase;
  const float dead = 0.05f, full = 0.40f;   // g
  if (d > -dead && d < dead) return 0;
  d = d > 0 ? d - dead : d + dead;
  float r = d / (full - dead);
  return r > 1 ? 1 : r < -1 ? -1 : r;
}

static Input readInput() {
  Input in;
  auto& kb = M5Cardputer.Keyboard;
  auto ks = kb.keysState();
  bool g = false, b = false, l = false, r = false, t = false, up = false, dn = false;
  for (char c : ks.word) {
    if (c == 'w' || c == ';') g = true;
    if (c == 's' || c == '.') b = true;
    if (c == 'a' || c == ',') l = true;
    if (c == 'd' || c == '/') r = true;
    if (c == 't') t = true;
    if (c == ';') up = true;
    if (c == '.') dn = true;
  }
  if (ks.space) g = true;
  in.gas = g; in.brake = b; in.left = l; in.right = r;
  static bool pOk = false, pMenu = false, pT = false, pUp = false, pDn = false;
  bool ok = ks.enter || ks.space || M5Cardputer.BtnA.isPressed();
  in.ok = ok && !pOk; in.menu = ks.tab && !pMenu; in.tiltKey = t && !pT; in.up = up && !pUp; in.down = dn && !pDn;
  pOk = ok; pMenu = ks.tab; pT = t; pUp = up; pDn = dn;
  if (app.set.tilt) in.tilt = readTilt();
  else if (app.calibrate) readTilt();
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
  prefs.begin("cruise", false);
  Saved s;
  bool have = prefs.getBytesLength("st") == sizeof s && prefs.getBytes("st", &s, sizeof s) == sizeof s;
  app.begin(hwRandom, have ? &s : nullptr);
}

static void appLoop();
void loop() { appLoop(); launcher::poll(); vol::overlay(); }
static void appLoop() {
  static uint32_t lastDraw = 0, lastEngine = 0, lastSave = 0;
  uint32_t now = millis();
  vol::update();
  Input in = readInput();
  app.update(in, now);
  int hz, ms;
  while (app.takeTone(now, hz, ms)) M5Cardputer.Speaker.tone(hz, ms, 1, true);       // events: channel 1
  if (app.engineHz > 0) {                                                            // engine: channel 0, refreshed every 60 ms
    if (now - lastEngine >= 60) { lastEngine = now; M5Cardputer.Speaker.tone(app.engineHz, 90, 0, true); }
  }
  if (app.dirty && now - lastSave > 1500) { app.dirty = false; lastSave = now; save(); }
  if (now - lastDraw >= 33) {
    lastDraw = now;
    app.draw(gfx);
    cv.pushSprite(0, 0);
  }
  delay(2);
}
