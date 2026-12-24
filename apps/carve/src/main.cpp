// CARVE for the Cardputer ADV: a snowboard run to a beat; marks arrive on the beat, steer onto them.
// Logic and drawing are in carve.h / render.h (host-tested). This file: keys, audio task (ADPCM from flash), NVS, display.
#include <M5Cardputer.h>
#include <shared_volume.h>
#include <launcher_return.h>
#include <Preferences.h>
#include "carve.h"
#include "render.h"
#include "track.h"

using namespace carve;

// Delay between "the first chunk is queued" and "it is heard" (speaker buffers), ms. The sync trim on the title screen ([ ]) adds to it.
#ifndef AUDIO_LATENCY_MS
#define AUDIO_LATENCY_MS 60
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

enum Mode { TITLE, PLAY, DONE };
static const int SPK_CH = 0, TICK_CH = 1, CHUNK = 512;
static M5Canvas cv(&M5Cardputer.Display);
static CanvasGfx gfx(cv);
static Preferences prefs;
static Game game;
static Saved saved = {0, 0, 1, 0};   // EN by default
static Mode mode = TITLE;
static bool newRecord = false;

// audio task <-> main loop
static volatile bool audioGo = false;       // main: play from the start
static volatile uint32_t audioStartMs = 0;  // task: millis() when the first chunk was queued (0 = not yet)
static int16_t abuf[3][CHUNK];

static void audioTask(void*) {
  TrackReader rd; int bi = 0; bool running = false;
  for (;;) {
    if (audioGo && !running) { rd.begin(TRACK, TRACK_SAMPLES); running = true; bi = 0; audioStartMs = 0; }
    if (!audioGo && running) { running = false; M5Cardputer.Speaker.stop(SPK_CH); }
    if (running && !rd.done()) {
      bool first = rd.pos == 0;
      while (M5Cardputer.Speaker.isPlaying(SPK_CH) < 2 && !rd.done()) {
        rd.read(abuf[bi], CHUNK);
        M5Cardputer.Speaker.playRaw(abuf[bi], CHUNK, TRACK_RATE, false, 1, SPK_CH, false);
        if (first) { audioStartMs = millis(); first = false; }
        bi = (bi + 1) % 3;
      }
    }
    vTaskDelay(1);
  }
}

static void load() {
  prefs.begin("carve", false);
  Saved s;
  s.pct = prefs.getUChar("pct", 0); s.score = prefs.getUInt("score", 0); s.lang = prefs.getUChar("lang", 1); s.syncMs = (int16_t)prefs.getShort("sync", 0);
  if (savedOk(s)) saved = s;
}
static void saveBest() { prefs.putUChar("pct", saved.pct); prefs.putUInt("score", saved.score); }
static void savePrefs() { prefs.putUChar("lang", saved.lang); prefs.putShort("sync", saved.syncMs); }

static void startRun() {
  game.reset();
  newRecord = false;
  audioGo = false; vTaskDelay(20);
  audioStartMs = 0;
  audioGo = true;
  mode = PLAY;
}
static void stopAudio() { audioGo = false; }

void setup() {
  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true);
  launcher::armReturn();   // under the launcher: next reset returns to it
  M5Cardputer.Display.setRotation(1);
  M5Cardputer.Display.setBrightness(110);
  cv.setColorDepth(16);
  cv.createSprite(gx::W, gx::H);
  load();
  vol::apply(220);
  xTaskCreatePinnedToCore(audioTask, "carve-audio", 6144, nullptr, 3, nullptr, 0);
}

static void appLoop();
void loop() { appLoop(); launcher::poll(); vol::overlay(); }   // G0 (BtnA) is never a game key: holding it returns to the launcher
static void appLoop() {
  static uint32_t lastDraw = 0, lastMs = 0;
  static bool pEnter = false, pSpace = false;
  static char prev[16]; static int nPrev = 0;
  vol::update();
  uint32_t now = millis();
  auto& kb = M5Cardputer.Keyboard;
  auto ks = kb.keysState();
  bool enter = ks.enter && !pEnter, space = ks.space && !pSpace;
  pEnter = ks.enter; pSpace = ks.space;
  // one-shot letters (edge): L language, [ ] sync, ` back
  char press = 0;
  for (char c : ks.word) { bool was = false; for (int i = 0; i < nPrev; i++) if (prev[i] == c) was = true; if (!was) press = c; }
  nPrev = 0; for (char c : ks.word) if (nPrev < 16) prev[nPrev++] = c;
  if (press >= 'A' && press <= 'Z') press += 32;
  bool go = enter || space;

  if (mode != PLAY && press == 'l') { saved.lang = saved.lang ? 0 : 1; savePrefs(); }

  if (mode == TITLE) {
    if (press == '[') { if (saved.syncMs > -300) saved.syncMs -= 10; savePrefs(); }
    if (press == ']') { if (saved.syncMs < 300) saved.syncMs += 10; savePrefs(); }
    if (go) startRun();
  } else if (mode == PLAY) {
    if (press == '`') { stopAudio(); mode = TITLE; }
    else if (audioStartMs != 0) {
      int left = kb.isKeyPressed(',') || kb.isKeyPressed('a'), right = kb.isKeyPressed('/') || kb.isKeyPressed('d');
      float dt = lastMs ? (now - lastMs) / 1000.0f : 0.016f; if (dt > 0.1f) dt = 0.1f;
      int64_t t = ((int64_t)(now - audioStartMs) - AUDIO_LATENCY_MS - saved.syncMs) * 1000;
      int before = game.perfect;
      game.update(t, dt, right - left);
      if (game.perfect != before) M5Cardputer.Speaker.tone(1760, 18, TICK_CH, false);
      if (game.finished()) {
        stopAudio();
        int pct = game.hitPercent();
        newRecord = isRecord(saved, pct, game.score);
        if (newRecord) { saved.pct = pct; saved.score = game.score; saveBest(); }
        mode = DONE;
      }
    }
  } else {
    if (go) startRun();
    else if (press == '`') mode = TITLE;
  }
  lastMs = now;

  if (now - lastDraw >= 25) {
    lastDraw = now;
    if (mode == TITLE) drawTitle(gfx, saved.lang, saved.pct, saved.score, saved.syncMs, now);
    else if (mode == PLAY) { if (audioStartMs != 0) drawPlay(gfx, game, saved.lang); else { game.tUs = 0; drawPlay(gfx, game, saved.lang); } }
    else drawDone(gfx, game, saved.lang, saved.pct, saved.score, newRecord);
    cv.pushSprite(0, 0);
  }
  delay(1);
}
