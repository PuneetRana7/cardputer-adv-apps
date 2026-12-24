// rhythm: a 4-lane rhythm game for the M5Stack Cardputer ADV. Notes fall to the hit line; hit A S D F in time with three own
// chiptune tracks. The tracks are synthesized in code (engine.h) on the audio sample clock; the note timing is measured on
// that same clock, not on frames. Logic and drawing live in app.h / logic.h / engine.h (host-tested); this file reads the
// keys, feeds the speaker from its own audio task, keeps the records in NVS (namespace "rhythm" only) and shows the canvas.
// G0 (BtnA) is never required: under the launcher BtnA held 1.5 s returns to it (launcher::poll); a short press = Enter.
#include <M5Cardputer.h>
#include <shared_volume.h>
#include <launcher_return.h>
#include <Preferences.h>
#include "app.h"

using namespace rh;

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

// Output latency between "samples rendered" and "sound in the air": two queued chunks + the DMA buffers. The user can
// fine tune it in the options (Sync offset).
#ifdef __EMSCRIPTEN__
static const double LATENCY = 0.045;
#else
static const double LATENCY = 0.040;
#endif
static const int SPK_CH = 0;

static Engine eng;
static AudioClock aclock;
static App app;
static M5Canvas cv(&M5Cardputer.Display);
static CanvasGfx gfx(cv);
static Preferences prefs;
static int16_t abuf[3][CHUNK];

static void save() {
  Saved s = app.pack();
  prefs.putBytes("st", &s, sizeof s);
}

// New presses only: a key counts when it was not in the previous scan. Lanes A S D F (either case).
static Input readInput() {
  Input in;
  auto& kb = M5Cardputer.Keyboard;
  static char prev[16]; static int nPrev = 0; static bool pTab = false, pEnter = false, pSpace = false;
  auto ks = kb.keysState();
  if (ks.fn) { return in; }   // Fn + key belongs to the shared volume
  for (char c : ks.word) {
    if (c >= 'A' && c <= 'Z') c += 32;
    bool was = false; for (int i = 0; i < nPrev; i++) if (prev[i] == c) was = true;
    if (was) continue;
    switch (c) {
      case 'a': in.lanes |= 1; break;
      case 's': in.lanes |= 2; break;
      case 'd': in.lanes |= 4; break;
      case 'f': in.lanes |= 8; break;
      case ';': in.up = true; break;
      case '.': in.down = true; break;
      case ',': in.left = true; break;
      case '/': in.right = true; break;
      case '`': in.back = true; break;
    }
  }
  nPrev = 0; for (char c : ks.word) { if (c >= 'A' && c <= 'Z') c += 32; if (nPrev < 16) prev[nPrev++] = c; }
  if (ks.tab && !pTab) in.menu = true;
  if ((ks.enter && !pEnter) || (ks.space && !pSpace)) in.ok = true;
  pTab = ks.tab; pEnter = ks.enter; pSpace = ks.space;
  if (M5Cardputer.BtnA.wasPressed()) in.ok = true;
  return in;
}

// Audio task: keeps two chunks queued; the sequencer clock is the number of samples rendered.
static void audioTask(void*) {
  int bi = 0;
  for (;;) {
    while (M5Cardputer.Speaker.isPlaying(SPK_CH) < 2) {
      eng.render(abuf[bi], CHUNK);
      M5Cardputer.Speaker.playRaw(abuf[bi], CHUNK, FS, false, 1, SPK_CH, false);
      bi = (bi + 1) % 3;
    }
    vTaskDelay(1);
  }
}

void setup() {
  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true);
  launcher::armReturn();   // under the launcher: next reset returns to it
  M5Cardputer.Display.setRotation(1);
  cv.setColorDepth(16);
  cv.createSprite(gx::W, gx::H);
  prefs.begin("rhythm", false);
  Saved s;
  bool have = prefs.getBytesLength("st") == sizeof s && prefs.getBytes("st", &s, sizeof s) == sizeof s;
  app.begin(have ? &s : nullptr);

  M5Cardputer.Speaker.end();
  auto sc = M5Cardputer.Speaker.config();
  sc.sample_rate = FS;
  sc.dma_buf_len = CHUNK;
  sc.dma_buf_count = 4;
  sc.task_priority = 4;
  M5Cardputer.Speaker.config(sc);
  M5Cardputer.Speaker.begin();
  vol::apply(200);
  xTaskCreatePinnedToCore(audioTask, "rhythm", 8192, nullptr, 3, nullptr, 0);
}

static void appLoop();
void loop() { appLoop(); launcher::poll(); vol::overlay(); }
static void appLoop() {
  static uint32_t lastDraw = 0;
  uint32_t now = millis();
  vol::update();
  Input in = readInput();
  // the audio clock stamps every press; NO_AUDIO while the engine has not started the requested track
  bool live = eng.playing && !eng.startReq;
  in.audioT = live ? aclock.now(eng.pos, now, LATENCY) : NO_AUDIO;
  app.update(in, now);
  if (app.cmdStart >= 0) { eng.startReq = app.cmdStart + 1; app.cmdStart = -1; }
  if (app.cmdStop) { eng.stopReq = true; app.cmdStop = false; }
  eng.paused = app.paused;
  eng.soundOn = app.set.sound != 0;
  if (app.sfx) { eng.sfxLane = app.sfxLane; eng.sfxReq = app.sfx; app.sfx = 0; }
  if (app.duck) { eng.duckReq = true; app.duck = false; }
  if (app.dirty) { app.dirty = false; save(); }
  if (now - lastDraw >= 33) {
    lastDraw = now;
    app.draw(gfx);
    cv.pushSprite(0, 0);
  }
  delay(2);
}
