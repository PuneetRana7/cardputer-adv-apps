// Cardputer ADV: Drones & Noise. White / pink / brown noise, a 4-layer drone with a resonant filter and slow LFOs,
// presets and a sleep timer that fades out. Plays through the built-in speaker. Settings in NVS (namespace "drone").
// The sound engine (engine.h) and the screens (app.h) have no hardware code and are tested on the host.
#include <M5Cardputer.h>
#include <shared_volume.h>
#include <launcher_return.h>
#include <Preferences.h>
#include "app.h"

using namespace dn;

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

static const int SPK_CH = 0;
static Engine eng;
static App app(eng);
static M5Canvas cv(&M5Cardputer.Display);
static CanvasGfx gfx(cv);
static Preferences prefs;
static int16_t abuf[3][CHUNK];

static void loadAll() {
  prefs.begin("drone", false);
  Saved s; bool have = prefs.getBytesLength("cfg") == sizeof s && prefs.getBytes("cfg", &s, sizeof s) == sizeof s;
  app.restore(have ? &s : nullptr);
}
static void saveAll() { Saved s = app.pack(); prefs.putBytes("cfg", &s, sizeof s); }

static Input readInput() {
  Input in;
  auto& kb = M5Cardputer.Keyboard;
  static char prev[16]; static int nPrev = 0; static bool pTab = false, pEnter = false, pSpace = false, pDel = false;
  auto ks = kb.keysState();
  if (M5Cardputer.BtnA.wasPressed()) { in.space = true; in.any = true; }   // the side button: play / stop
  if (ks.fn) return in;   // Fn + key belongs to the shared volume
  for (char c : ks.word) {
    if (c >= 'A' && c <= 'Z') c += 32;
    bool was = false; for (int i = 0; i < nPrev; i++) if (prev[i] == c) was = true;
    if (was) continue;
    in.any = true;
    switch (c) {
      case ';': in.up = true; break;
      case '.': in.down = true; break;
      case ',': in.left = true; break;
      case '/': in.right = true; break;
      case '`': in.back = true; break;
      default: in.ch = c; break;
    }
  }
  nPrev = 0; for (char c : ks.word) { if (c >= 'A' && c <= 'Z') c += 32; if (nPrev < 16) prev[nPrev++] = c; }
  if (ks.tab && !pTab) in.tab = in.any = true;
  if (ks.enter && !pEnter) in.ok = in.any = true;
  if (ks.space && !pSpace) in.space = in.any = true;
  if (ks.del && !pDel) in.del = in.any = true;
  pTab = ks.tab; pEnter = ks.enter; pSpace = ks.space; pDel = ks.del;
  return in;
}

// audio: its own task keeps two chunks queued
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

  xTaskCreatePinnedToCore(audioTask, "drone", 8192, nullptr, 3, nullptr, 0);
}

static void appLoop();
void loop() { appLoop(); launcher::poll(); vol::overlay(); }
static void appLoop() {
  static uint32_t lastDraw = 0, lastChange = 0;
  static bool pending = false, dim = false;
  uint32_t now = millis();
  vol::update();
  Input in = readInput();
  app.update(in, now);
  if (app.dirty) { app.dirty = false; pending = true; lastChange = now; }
  if (pending && now - lastChange > 1500) { saveAll(); pending = false; }
  bool d = app.wantDim(now);
  if (d != dim) { dim = d; M5Cardputer.Display.setBrightness(dim ? 8 : 110); }
  if (now - lastDraw >= 40) {
    lastDraw = now;
    app.draw(gfx);
    cv.pushSprite(0, 0);
  }
  delay(1);
}
