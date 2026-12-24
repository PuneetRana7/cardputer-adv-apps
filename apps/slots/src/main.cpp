// slots: play-money slot machine for the M5Cardputer ADV. Rules/animation in slots_logic.h, drawing in slots_draw.h.
// No real money and no network: coins are only a counter saved in NVS (namespace "slots").
#include <M5Cardputer.h>
#include <shared_volume.h>
#include <launcher_return.h>
#include <Preferences.h>
#include "slots_draw.h"

using namespace sl;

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
static Machine mach;
static View V;
static uint32_t bootCount = 0;
static bool sound = true;

// tiny note queue so jingles do not block the animation
struct Note { uint16_t hz, ms; };
static Note queueN[16];
static int qh = 0, qt = 0;
static uint32_t noteEnd = 0;
static void beep(int hz, int ms) { if (sound) M5Cardputer.Speaker.tone(hz, ms); }
static void enqueue(uint16_t hz, uint16_t ms) { if (((qt + 1) & 15) != qh) { queueN[qt] = {hz, ms}; qt = (qt + 1) & 15; } }
static void pumpNotes(uint32_t now) {
  if (qh != qt && now >= noteEnd) { beep(queueN[qh].hz, queueN[qh].ms); noteEnd = now + queueN[qh].ms + 10; qh = (qh + 1) & 15; }
}

static void save() {
  Saved s = pack(mach, bootCount);
  prefs.putBytes("st", &s, sizeof s);
  prefs.putBool("snd", sound);
}

// Day number for the daily bonus. Uses the RTC when it holds a sane date, otherwise every power-on counts as a new day.
static uint32_t today() {
  if (M5.Rtc.isEnabled()) {
    auto d = M5.Rtc.getDate();
    if (d.year >= 2024) return (uint32_t)d.year * 372u + d.month * 31u + d.date;
  }
  return 1000u + bootCount;
}

void setup() {
  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true);
  launcher::armReturn();   // under the launcher: next reset returns to it
  M5Cardputer.Display.setRotation(1);
  vol::apply(140);
  cv.setColorDepth(16);
  cv.createSprite(gx::W, gx::H);
  prefs.begin("slots", false);
  Saved s;
  if (prefs.getBytesLength("st") == sizeof s) { prefs.getBytes("st", &s, sizeof s); unpack(s, mach, bootCount); }
  sound = prefs.getBool("snd", true);
  bootCount++;
  mach.rng.seed(micros() ^ esp_random());
  mach.clampBet();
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
  bool ok = M5Cardputer.BtnA.wasPressed();
  bool bUp = false, bDown = false;
  if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
    auto ks = M5Cardputer.Keyboard.keysState();
    if (ks.enter || ks.space) ok = true;
    for (char c : ks.word) {
      if (c == ';') bUp = true;
      if (c == '.') bDown = true;
      if (c == 'm') { sound = !sound; beep(660, 40); save(); }
      if (c == ' ') ok = true;
    }
  }
  if (bUp) { mach.betUp(); beep(800, 20); }
  if (bDown) { mach.betDown(); beep(600, 20); }
  if (ok) {
    if (mach.st == Machine::SPIN) mach.skip();
    else if (mach.coins == 0) { if (mach.tryBonus(today())) { enqueue(784, 80); enqueue(988, 80); enqueue(1319, 140); save(); } else beep(150, 200); }
    else if (mach.spin()) { beep(300, 40); save(); }   // the stake is already deducted: persist so a power cut cannot refund it
    else beep(150, 120);
  }
  mach.update(dt);
  if (mach.tickReel >= 0) beep(900 + 120 * mach.tickReel, 8);
  for (int i = 0; i < 3; i++) if (mach.evStop[i]) { mach.evStop[i] = false; beep(260 + 60 * i, 70); }
  if (mach.evWin) {
    mach.evWin = false;
    if (mach.evJackpot) { mach.evJackpot = false; static const uint16_t j[] = {523, 659, 784, 1047, 784, 1047, 1319, 1568}; for (uint16_t f : j) enqueue(f, 110); }
    else { enqueue(784, 70); enqueue(988, 70); enqueue(1175, 120); }
    save();
  }
  mach.evBonus = false;
  pumpNotes(now);

  V.t = now; V.sound = sound;
  V.noBonus = mach.coins == 0 && !bonusAvailable(mach.coins, today(), mach.lastBonusDay);
  drawMachine(gfx, mach, V);
  cv.pushSprite(0, 0);
  delay(1);
}
