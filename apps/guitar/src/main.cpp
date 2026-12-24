// Guitar toolbox for the Cardputer ADV: metronome (sample-accurate clicks), chord-change trainer, chord book, scale map.
// Settings and trainer records live in NVS namespace "guitar". All logic is in theory.h / metro.h / app.h (host-tested).
#include <M5Cardputer.h>
#include <shared_volume.h>
#include <launcher_return.h>
#include <Preferences.h>
#include "app.h"

using namespace gt;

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

static const int SPK_CH = 0, SFX_CH = 1;
static Metro metro;
static App app(metro);
static M5Canvas cv(&M5Cardputer.Display);
static CanvasGfx gfx(cv);
static Preferences prefs;
static int16_t abuf[3][CHUNK];

static void loadAll() {
  prefs.begin("guitar", false);
  Saved s; bool haveS = prefs.getBytesLength("cfg") == sizeof s && prefs.getBytes("cfg", &s, sizeof s) == sizeof s;
  static Records r; bool haveR = prefs.getBytesLength("rec") == sizeof r && prefs.getBytes("rec", &r, sizeof r) == sizeof r;
  app.restore(haveS ? &s : nullptr, haveR ? &r : nullptr);
}
static void saveAll() {
  Saved s = app.pack();
  prefs.putBytes("cfg", &s, sizeof s);
  if (app.recDirty) { prefs.putBytes("rec", &app.rec, sizeof app.rec); app.recDirty = false; }
}

static Input readInput() {
  Input in;
  auto& kb = M5Cardputer.Keyboard;
  static char prev[16]; static int nPrev = 0; static bool pTab = false, pEnter = false, pSpace = false, pDel = false;
  auto ks = kb.keysState();
  if (ks.fn) return in;   // Fn + key belongs to the shared volume
  for (char c : ks.word) {
    if (c >= 'A' && c <= 'Z') c += 32;
    bool was = false; for (int i = 0; i < nPrev; i++) if (prev[i] == c) was = true;
    if (!was) {
      in.any = true;
      switch (c) {
        case ';': in.up = true; break; case '.': in.down = true; break; case ',': in.left = true; break; case '/': in.right = true; break;
        case '`': in.back = true; in.any = false; break;
        default: in.ch = c;
      }
    }
    if (!in.held && (c == ',' || c == '/' || c == ';' || c == '.')) in.held = c;
  }
  nPrev = 0; for (char c : ks.word) { if (c >= 'A' && c <= 'Z') c += 32; if (nPrev < 16) prev[nPrev++] = c; }
  if (ks.tab && !pTab) { in.tab = true; in.any = true; }
  if (ks.enter && !pEnter) { in.ok = true; in.any = true; }
  if (ks.space && !pSpace) { in.space = true; in.any = true; }
  if (ks.del && !pDel) { in.del = true; in.any = true; }
  pTab = ks.tab; pEnter = ks.enter; pSpace = ks.space; pDel = ks.del;
  if (M5Cardputer.BtnA.wasPressed()) { in.space = true; in.any = true; }
  return in;
}

// metronome audio: its own task, keeps two chunks queued
static void audioTask(void*) {
  int bi = 0;
  for (;;) {
    if (!metro.running) { vTaskDelay(5); continue; }
    while (metro.running && M5Cardputer.Speaker.isPlaying(SPK_CH) < 2) {
      metro.render(abuf[bi], CHUNK);
      M5Cardputer.Speaker.playRaw(abuf[bi], CHUNK, FS, false, 1, SPK_CH, false);
      bi = (bi + 1) % 3;
    }
    vTaskDelay(1);
  }
}

static void playSfx(Sfx s) {
  auto& sp = M5Cardputer.Speaker;
  switch (s) {
    case SFX_COUNT: sp.tone(1400, 25, SFX_CH, true); break;
    case SFX_GO: sp.tone(880, 120, SFX_CH, true); break;
    case SFX_DONE: sp.tone(660, 150, SFX_CH, true); sp.tone(440, 300, SFX_CH, false); break;
    case SFX_RECORD: sp.tone(660, 120, SFX_CH, true); sp.tone(880, 120, SFX_CH, false); sp.tone(1320, 300, SFX_CH, false); break;
    case SFX_ERR: sp.tone(220, 150, SFX_CH, true); break;
    default: break;
  }
}

void setup() {
  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true);
  launcher::armReturn();   // under the launcher: next reset returns to it
  M5Cardputer.Display.setRotation(1);
  M5Cardputer.Display.setBrightness(110);
  cv.setColorDepth(16);
  cv.createSprite(gx::W, gx::H);
  loadAll();

  M5Cardputer.Speaker.end();
  auto sc = M5Cardputer.Speaker.config();
  sc.sample_rate = FS;
  sc.dma_buf_len = CHUNK;
  sc.dma_buf_count = 4;
  sc.task_priority = 4;
  M5Cardputer.Speaker.config(sc);
  M5Cardputer.Speaker.begin();
  vol::apply(255);

  xTaskCreatePinnedToCore(audioTask, "metro", 8192, nullptr, 3, nullptr, 0);
}

void loop() {
  static uint32_t lastDraw = 0, lastChange = 0;
  static bool pending = false;
  uint32_t now = millis();
  vol::update();
  Input in = readInput();
  app.update(in, now);
  if (app.sfx != SFX_NONE) { playSfx(app.sfx); app.sfx = SFX_NONE; }
  if (app.dirty || app.recDirty) { pending = true; app.dirty = false; lastChange = now; }
  if (pending && now - lastChange > 1500) { saveAll(); pending = false; }
  if (now - lastDraw >= 33) {
    lastDraw = now;
    app.draw(gfx);
    cv.pushSprite(0, 0);
  }
  launcher::poll();
  vol::overlay();
  delay(2);
}
