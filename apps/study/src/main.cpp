// Study (Учёба): music ear/rhythm/staff training, English and Spanish flashcards with spaced repetition, Spanish verb drills.
// M5Stack Cardputer ADV. All logic is in app.h and friends (host-tested); this file feeds keys and time, plays tones,
// keeps progress in NVS (namespace "study" only) and shows the canvas.
#include <M5Cardputer.h>
#include <shared_volume.h>
#include <launcher_return.h>
#include <Preferences.h>
#include "app.h"

using namespace st;

static App app;
static M5Canvas cv(&M5Cardputer.Display);
static Preferences prefs;
static uint32_t bootNo = 0;
static uint16_t packed[MAX_CARDS];

static bool rtcDay(int& day) {
  if (!M5.Rtc.isEnabled()) return false;
  m5::rtc_datetime_t dt;
  if (!M5.Rtc.getDateTime(&dt) || dt.date.year < 2025) return false;
  day = dayNumber(dt.date.year, dt.date.month, dt.date.date);
  return true;
}

static void saveSmall() {
  prefs.putBytes("set", &app.set, sizeof app.set);
  prefs.putBytes("prof", &app.pf, sizeof app.pf);
}
static void saveDecks() {
  for (int i = 0; i < 2; i++) {
    app.deck[i].pack(packed);
    prefs.putBytes(i == 0 ? "d0" : "d1", packed, app.deck[i].n * 2);
  }
}
static void load() {
  prefs.begin("study", false);
  Settings s;
  if (prefs.getBytes("set", &s, sizeof s) == sizeof s && s.ver == 1) app.set = s;
  Profile p;
  if (prefs.getBytes("prof", &p, sizeof p) == sizeof p) app.pf = p;
  for (int i = 0; i < 2; i++) {
    size_t n = app.deck[i].n * 2;
    if (prefs.getBytes(i == 0 ? "d0" : "d1", packed, n) == n) app.deck[i].unpack(packed);
  }
  bootNo = prefs.getUInt("boot", 0) + 1;
  prefs.putUInt("boot", bootNo);
}

static Input readInput(uint32_t now) {
  Input in; in.now = now;
  auto& kb = M5Cardputer.Keyboard;
  if (M5Cardputer.BtnA.wasPressed()) { in.ok = true; in.press = true; }
  if (kb.isChange() && kb.isPressed()) {
    in.press = true;
    auto ks = kb.keysState();
    if (ks.enter) { in.enter = true; }
    if (ks.del) in.del = true;
    if (ks.space) { in.ch = ' '; }
    for (char c : ks.word) {
      switch (c) {
        case ';': in.up = true; break;
        case '.': in.down = true; break;
        case ',': in.left = true; break;
        case '/': in.right = true; break;
        case '`': in.back = true; break;
        default: break;
      }
      if (c >= 'A' && c <= 'Z') c = c + 32;
      if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '=') in.ch = c;
    }
  }
  return in;
}

static const uint8_t STUDY_VOL = 170;

void setup() {
  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true);
  launcher::armReturn();   // under the launcher: next reset returns to it
  M5Cardputer.Display.setRotation(1);
  M5Cardputer.Display.setBrightness(110);
  setPalette([](int r, int g, int b) { return (uint16_t)M5Cardputer.Display.color565(r, g, b); });
  cv.setColorDepth(16);
  cv.createSprite(240, 135);
  load();
  int day = 0;
  bool known = rtcDay(day);
  if (!known) day = (int)bootNo;   // no real date: every power-up counts as a new day
  app.begin(micros() ^ esp_random(), day, known);
  app.set.vol = STUDY_VOL;   // own volume is replaced by the shared level; this is the base it scales
  vol::apply(STUDY_VOL);
}

static uint32_t drawAt = 0, changeAt = 0, rtcAt = 0;
static bool smallDirty = false;
static void appLoop();
void loop() { appLoop(); launcher::poll(); vol::overlay(); }
static void appLoop() {
  vol::update();
  uint32_t now = millis();
  Input in = readInput(now);
  app.update(in);
  int hz, ms;
  if (app.takeTone(hz, ms)) M5Cardputer.Speaker.tone(hz, ms);
  // the study '-' / '=' keys move the shared level now; the app's own volume stays at its base
  if (app.set.vol != STUDY_VOL) { vol::setLevel(vol::level() + (app.set.vol > STUDY_VOL ? 1 : -1)); app.set.vol = STUDY_VOL; }
  if (app.dateChosen) {
    app.dateChosen = false;
    if (M5.Rtc.isEnabled()) { m5::rtc_date_t d; d.year = app.setDateY; d.month = app.setDateM; d.date = app.setDateD; M5.Rtc.setDate(d); }
  }
  if (now - rtcAt > 30000) {       // follow midnight
    rtcAt = now; int day;
    if (app.dateKnown && rtcDay(day)) app.today = day;
  }
  if (app.dirty) { app.dirty = false; smallDirty = true; changeAt = now; }
  if (app.deckDirty && changeAt == 0) changeAt = now;
  // progress goes to NVS 1.5 s after the last change; the big card tables only when no session is running (fewer flash writes)
  if ((smallDirty || app.deckDirty) && now - changeAt > 1500) {
    if (smallDirty) { saveSmall(); smallDirty = false; }
    if (app.deckDirty && app.scr != App::QUIZ) { saveDecks(); app.deckDirty = false; }
    changeAt = now;
  }
  if (now - drawAt >= 33) {
    drawAt = now;
    app.draw(cv);
    cv.pushSprite(0, 0);
  }
  delay(2);
}
