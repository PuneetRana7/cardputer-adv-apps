// casino: play-money arcade for the M5Cardputer ADV. Seven games share one wallet saved in NVS (namespace "casino").
// Rules and animation live in logic.h / app.h, drawing in draw.h (all host-tested); this file reads keys, plays sound and saves.
// No real money and no network. Fn+- / Fn+= are left to the shared volume control, so no key with Fn is handled here.
#include <M5Cardputer.h>
#include <Preferences.h>
#include <shared_volume.h>
#include <launcher_return.h>
#include "draw.h"

using namespace cs;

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

// All sound goes through this one function; the shared volume (Fn + "-" / "=") is applied by vol::apply() in setup().
static void playTone(int hz, int ms) { if (app.sound) M5Cardputer.Speaker.tone(hz, ms); }

// tiny note queue so jingles do not block the animation
struct Note { uint16_t hz, ms; };
static Note queueN[24];
static int qh = 0, qt = 0;
static uint32_t noteEnd = 0;
static void enqueue(uint16_t hz, uint16_t ms) { if (((qt + 1) % 24) != qh) { queueN[qt] = {hz, ms}; qt = (qt + 1) % 24; } }
static void pumpNotes(uint32_t now) {
  if (qh != qt && now >= noteEnd) { playTone(queueN[qh].hz, queueN[qh].ms); noteEnd = now + queueN[qh].ms + 10; qh = (qh + 1) % 24; }
}
static void playEvents(uint32_t e) {
  if (!e) return;
  if (e & EV_UI) playTone(700, 20);
  if (e & EV_START) playTone(300, 40);
  if (e & EV_TICK) playTone(900, 8);
  if (e & EV_CARD) playTone(520, 25);
  if (e & EV_STOP) playTone(300, 60);
  if (e & EV_ERR) playTone(150, 120);
  if (e & EV_LOSE) { enqueue(300, 90); enqueue(220, 140); }
  if (e & EV_WIN) { enqueue(784, 70); enqueue(988, 70); enqueue(1175, 120); }
  if (e & EV_BIG) { static const uint16_t j[] = {523, 659, 784, 1047, 784, 1047, 1319, 1568}; for (uint16_t f : j) enqueue(f, 110); }
  if (e & EV_BONUS) { enqueue(784, 80); enqueue(988, 80); enqueue(1319, 140); }
}

static void save() {
  Saved s = pack(app);
  prefs.putBytes("st", &s, sizeof s);
  app.dirty = false;
}

// Day number for the bonus. Uses the RTC when it holds a sane date, otherwise every power-on counts as a new day.
static uint32_t todayNumber() {
  if (M5.Rtc.isEnabled()) {
    auto d = M5.Rtc.getDate();
    if (d.year >= 2024) return (uint32_t)d.year * 372u + d.month * 31u + d.date;
  }
  return 1000u + app.bootCount;
}

void setup() {
  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true);
  launcher::armReturn();   // under the launcher: next reset returns to it
  M5Cardputer.Display.setRotation(1);
  vol::apply(140);
  cv.setColorDepth(16);
  cv.createSprite(gx::W, gx::H);
  prefs.begin("casino", false);
  Saved s;
  if (prefs.getBytesLength("st") == sizeof s) { prefs.getBytes("st", &s, sizeof s); unpack(s, app); }
  app.bootCount++;
  app.begin(micros() ^ esp_random());
  app.today = todayNumber();
  app.w.clampBet();
  save();
}

static void appLoop();
void loop() { appLoop(); launcher::poll(); vol::overlay(); }
static void appLoop() {
  static uint32_t lastUs = micros();
  uint32_t nowUs = micros();
  float dt = (nowUs - lastUs) / 1e6f;
  lastUs = nowUs;
  if (dt > 0.05f) dt = 0.05f;
  uint32_t now = millis();

  vol::update();
  if (M5Cardputer.BtnA.wasPressed()) app.key('\n');
  if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
    auto ks = M5Cardputer.Keyboard.keysState();
    if (!ks.fn) {   // Fn combinations belong to the shared volume control
      if (ks.enter) app.key('\n');
      if (ks.del) app.key('\b');
      for (char c : ks.word) {
        if (c >= 'A' && c <= 'Z') c = c - 'A' + 'a';
        app.key(c);
      }
    }
  }
  app.update(dt);
  playEvents(app.takeEvents());
  pumpNotes(now);
  if (app.dirty) save();
  app.today = todayNumber();

  gx::Gfx& g = gfx;
  drawApp(g, app, now);
  cv.pushSprite(0, 0);
  delay(1);
}
