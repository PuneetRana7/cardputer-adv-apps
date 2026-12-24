// frogfarm: a merge game for the M5Stack Cardputer ADV. Frogs sit on a 5x4 board, two equal ones merge into the next level
// and the frogs earn coins on their own, also while the device is off (half rate, up to 8 h).
// Logic and drawing live in app.h / logic.h (host-tested); this file reads keys, plays sound, keeps the farm in NVS
// (namespace "frogfarm" only) and shows the canvas. Under the launcher BtnA held 1.5 s returns to it (launcher::poll).
#include <M5Cardputer.h>
#include <shared_volume.h>
#include <launcher_return.h>
#include <Preferences.h>
#include <time.h>
#include "app.h"

using namespace ff;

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

// Wall clock for the offline income: the system time if it is set, else the RTC; 0 = unknown (no offline income).
static int64_t wallClock() {
  time_t t = time(nullptr);
  if (t > 1700000000) return (int64_t)t;
  if (M5.Rtc.isEnabled()) {
    m5::rtc_datetime_t d;
    if (M5.Rtc.getDateTime(&d) && d.date.year >= 2024) {
      // days since 1970-01-01 (civil calendar, no timegm in newlib)
      int y = d.date.year, m = d.date.month;
      y -= m <= 2;
      int era = y / 400, yoe = y - era * 400, doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d.date.date - 1;
      int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
      int64_t days = (int64_t)era * 146097 + doe - 719468;
      return days * 86400 + d.time.hours * 3600 + d.time.minutes * 60 + d.time.seconds;
    }
  }
  return 0;
}

static void save() {
  Saved s = app.pack();
  prefs.putBytes("st", &s, sizeof s);
}

static Input readInput() {
  Input in;
  auto& kb = M5Cardputer.Keyboard;
  if (M5Cardputer.BtnA.wasReleased()) in.ok = true;   // short press; the 1.5 s hold leaves for the launcher
  if (kb.isChange() && kb.isPressed()) {
    auto ks = kb.keysState();
    if (ks.enter || ks.space) in.ok = true;
    if (ks.del) in.back = true;
    if (ks.tab) in.menu = true;
    for (char c : ks.word) {
      if (c >= 'A' && c <= 'Z') c = c + 32;
      switch (c) {
        case ';': case 'w': in.up = true; break;
        case '.': case 's': in.down = true; break;
        case ',': case 'a': in.left = true; break;
        case '/': case 'd': in.right = true; break;
        case '`': in.back = true; break;
        case 'b': in.buy = true; break;
        default: break;
      }
    }
  }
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
  prefs.begin("frogfarm", false);
  Saved s;
  bool have = prefs.getBytesLength("st") == sizeof s && prefs.getBytes("st", &s, sizeof s) == sizeof s;
  app.begin(hwRandom, have ? &s : nullptr, wallClock());
}

static void appLoop();
void loop() { appLoop(); launcher::poll(); vol::overlay(); }
static void appLoop() {
  static uint32_t lastDraw = 0, lastClock = 0;
  uint32_t now = millis();
  vol::update();
  if (now - lastClock >= 1000) { lastClock = now; int64_t u = wallClock(); if (u) app.unixNow = u; }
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
