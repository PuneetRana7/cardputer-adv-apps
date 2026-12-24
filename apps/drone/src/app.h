// UI of Drones & Noise: input, saved settings, RU/EN texts and three pages (mix, drone layers, motion).
// No hardware here: the same code runs on the board, in the host tests and in the screenshot tool.
#pragma once
#include <stdio.h>
#include "engine.h"
#include "text.h"

namespace dn {

namespace col {
using gx::rgb;
constexpr uint16_t BG = 0, FG = rgb(238, 234, 226), OR = rgb(255, 140, 0), DIM = rgb(110, 110, 106), DK = rgb(40, 40, 38),
                   SEA = rgb(70, 160, 210), PINK = rgb(235, 130, 170), BROWN = rgb(176, 120, 70), WHITE = rgb(238, 234, 226);
}

struct Input {
  char ch = 0;                        // one new character key this frame (lower case)
  bool tab = false, ok = false, space = false, del = false, back = false;
  bool up = false, down = false, left = false, right = false;   // ; . , /
  bool any = false;                   // any key or button went down (wakes the screen)
};

struct Saved {
  uint8_t magic, ver;
  Params p;
  uint8_t preset, vol, lang;
};
constexpr uint8_t SAVED_MAGIC = 0xD7, SAVED_VER = 1;

struct Txt { const char* ru; const char* en; };
enum Page { MIX = 0, DRONE, MOTION, NPAGES };
constexpr int MIX_ROWS = 6, DRONE_ROWS = 1 + NLAYERS, DRONE_COLS = 4, MOTION_ROWS = 8;

inline const char* waveName(int w, int lang) {
  static const Txt n[NWAVES] = {{"синус", "sine"}, {"треуг.", "triangle"}, {"пила", "saw"}};
  return lang ? n[w].en : n[w].ru;
}

struct App {
  Engine& e;
  int page = MIX, row = 0, colSel = 0, lang = 1;   // 0 RU, 1 EN (English by default, as the other apps)
  bool dirty = false;
  uint32_t lastKey = 0;
  explicit App(Engine& en) : e(en) {}

  // ---------- storage ----------
  Saved pack() const {
    Saved s; memset(&s, 0, sizeof s);
    s.magic = SAVED_MAGIC; s.ver = SAVED_VER; s.p = e.p; s.preset = (uint8_t)e.presetId; s.vol = (uint8_t)e.vol; s.lang = (uint8_t)lang;
    return s;
  }
  static bool valid(const Saved& s) {
    return s.magic == SAVED_MAGIC && s.ver == SAVED_VER && validParams(s.p) && s.preset < NPRESETS && s.vol <= 10 && s.lang <= 1;
  }
  bool restore(const Saved* s) {   // false (defaults kept) when absent or damaged
    if (!s || !valid(*s)) return false;
    e.p = s->p; e.presetId = s->preset; e.vol = s->vol; lang = s->lang;
    return true;
  }

  // ---------- editing ----------
  static int clamp(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
  int rows() const { return page == MIX ? MIX_ROWS : page == DRONE ? DRONE_ROWS : MOTION_ROWS; }
  void change(int d) {
    Params& p = e.p;
    if (page == MIX) {
      switch (row) {
        case 0: p.white = (uint8_t)clamp(p.white + d, 0, 10); break;
        case 1: p.pink = (uint8_t)clamp(p.pink + d, 0, 10); break;
        case 2: p.brown = (uint8_t)clamp(p.brown + d, 0, 10); break;
        case 3: p.drone = (uint8_t)clamp(p.drone + d, 0, 10); break;
        case 4: e.setVol(e.vol + d); break;
        case 5: e.setTimer(e.timerIdx + d); return;   // the timer is not a saved setting
      }
    } else if (page == DRONE) {
      if (row == 0) p.root = (uint8_t)((p.root + d + 12) % 12);
      else {
        Layer& l = p.L[row - 1];
        switch (colSel) {
          case 0: l.semi = (int8_t)clamp(l.semi + d, 0, 12); break;
          case 1: l.oct = (int8_t)clamp(l.oct + d, -2, 1); break;
          case 2: l.det = (uint8_t)clamp(l.det + 2 * d, 0, 40); break;
          case 3: l.lvl = (uint8_t)clamp(l.lvl + d, 0, 10); if (l.lvl && !p.drone) p.drone = 6; break;
        }
      }
    } else {
      switch (row) {
        case 0: p.cut = (uint8_t)clamp(p.cut + d, 0, CUT_MAX); break;
        case 1: p.reso = (uint8_t)clamp(p.reso + d, 0, 10); break;
        case 2: p.lfoRate = (uint8_t)clamp(p.lfoRate + d, 0, 10); break;
        case 3: p.lfoDepth = (uint8_t)clamp(p.lfoDepth + d, 0, 10); break;
        case 4: p.swRate = (uint8_t)clamp(p.swRate + d, 0, 10); break;
        case 5: p.swDepth = (uint8_t)clamp(p.swDepth + d, 0, 10); break;
        case 6: p.wave = (uint8_t)((p.wave + d + NWAVES) % NWAVES); break;
        case 7: lang = lang ? 0 : 1; break;
      }
    }
    dirty = true;
  }

  void update(const Input& in, uint32_t now) {
    if (in.any) lastKey = now;
    if (e.slept && in.any) { e.slept = false; return; }   // first key after the timer only clears "good night"
    if (in.space) e.toggle();
    if (in.ok) {   // Enter: the timer row cycles the timer, a layer row picks the next column, motion rows step up, else play / stop
      if (page == MIX && row == 5) e.cycleTimer();
      else if (page == DRONE && row > 0) colSel = (colSel + 1) % DRONE_COLS;
      else if (page == MOTION) change(+1);
      else e.toggle();
    }
    if (in.del) e.setPlaying(false);
    if (in.tab) { page = (page + 1) % NPAGES; row = 0; colSel = 0; }
    if (in.back) { if (page != MIX) { page = MIX; row = 0; colSel = 0; } else { lang = lang ? 0 : 1; dirty = true; } }
    if (in.up) row = (row + rows() - 1) % rows();
    if (in.down) row = (row + 1) % rows();
    if (in.left) change(-1);
    if (in.right) change(+1);
    char c = in.ch;
    if (c >= '1' && c <= '0' + NPRESETS) { e.setPreset(c - '1'); e.setPlaying(true); dirty = true; }
    else if (c == 't') e.cycleTimer();
    else if (c == 'l') { lang = lang ? 0 : 1; dirty = true; }
    else if (c == '-') { e.setVol(e.vol - 1); dirty = true; }
    else if (c == '=') { e.setVol(e.vol + 1); dirty = true; }
  }
  // dim the backlight while the sleep timer runs and nobody touched a key for 20 s
  bool wantDim(uint32_t now) const { return e.playing && e.timerIdx && now - lastKey > 20000; }

  // ---------- drawing ----------
  const char* T(const Txt& t) const { return lang ? t.en : t.ru; }
  void bar(gx::Gfx& g, int x, int y, int v, int n, bool sel, uint16_t on) const {
    for (int k = 0; k < n; k++) g.fillRect(x + k * 7, y, 6, 7, k < v ? (sel ? col::OR : on) : col::DK);
  }
  void rowBg(gx::Gfx& g, int y, int h, bool sel) const { if (sel) g.fillRect(0, y - 2, 240, h, col::DK); }

  void header(gx::Gfx& g) const {
    const Preset& pr = preset(e.presetId);
    dt(g, 4, 2, 2, col::FG, gx::NOBG, lang ? pr.en : pr.ru);
    char b[24];
    if (e.timerIdx) {
      uint32_t s = e.timerSecondsLeft();
      snprintf(b, sizeof b, "%s %u:%02u", lang ? "SLEEP" : "СОН", (unsigned)(s / 60), (unsigned)(s % 60));
      rt(g, 236, 2, 1, col::OR, gx::NOBG, b);
    } else rt(g, 236, 2, 1, col::DIM, gx::NOBG, lang ? "TIMER OFF" : "ТАЙМЕР ВЫКЛ");
    if (e.playing) { g.fillTri(190, 11, 190, 17, 195, 14, col::OR); rt(g, 236, 11, 1, col::OR, gx::NOBG, lang ? "PLAY" : "ИГРАЕТ"); }
    else { g.fillRect(190, 11, 5, 6, col::DIM); rt(g, 236, 11, 1, col::DIM, gx::NOBG, lang ? "STOP" : "СТОП"); }
    static const Txt tabs[NPAGES] = {{"МИКС", "MIX"}, {"ДРОН", "DRONE"}, {"ДВИЖЕНИЕ", "MOTION"}};
    int x = 4;
    for (int i = 0; i < NPAGES; i++) {
      const char* s = T(tabs[i]); int w = tw(s, 1) + 8;
      if (i == page) { g.fillRect(x, 20, w, 11, col::OR); dt(g, x + 4, 22, 1, col::BG, gx::NOBG, s); }
      else { g.drawRect(x, 20, w, 11, col::DK); dt(g, x + 4, 22, 1, col::DIM, gx::NOBG, s); }
      x += w + 4;
    }
    // level meter on the tab row
    int m = (int)(e.peak * 60.0f); if (m > 60) m = 60;
    g.drawRect(174, 21, 62, 9, col::DK);
    if (m > 0) g.fillRect(175, 22, m, 7, m > 54 ? col::OR : col::FG);
  }

  void hints(gx::Gfx& g, const Txt& a, const Txt& b) const {
    g.hline(0, 108, 240, col::DK);
    dt(g, 4, 112, 1, col::DIM, gx::NOBG, T(a));
    dt(g, 4, 124, 1, col::DIM, gx::NOBG, T(b));
  }

  void drawMix(gx::Gfx& g) const {
    static const Txt lab[MIX_ROWS] = {{"БЕЛЫЙ", "WHITE"}, {"РОЗОВЫЙ", "PINK"}, {"КОРИЧН.", "BROWN"}, {"ДРОН", "DRONE"}, {"ГРОМК.", "VOLUME"}, {"ТАЙМЕР", "TIMER"}};
    const uint16_t tint[5] = {col::WHITE, col::PINK, col::BROWN, col::SEA, col::FG};
    const int vals[5] = {e.p.white, e.p.pink, e.p.brown, e.p.drone, e.vol};
    for (int i = 0; i < MIX_ROWS; i++) {
      int y = 37 + i * 12; bool sel = i == row;
      if (sel) g.fillRect(0, y - 2, 170, 11, col::DK);
      dt(g, 4, y, 1, sel ? col::OR : col::FG, gx::NOBG, T(lab[i]));
      if (i < 5) bar(g, 70, y, vals[i], 10, sel, tint[i]);
      else {
        char b[16];
        if (e.timerIdx) snprintf(b, sizeof b, "%d %s", timerMinutes(e.timerIdx), lang ? "MIN" : "МИН");
        else snprintf(b, sizeof b, "%s", lang ? "OFF" : "ВЫКЛ");
        dt(g, 70, y, 1, e.timerIdx ? col::OR : col::DIM, gx::NOBG, b);
        dt(g, 112, y, 1, col::DIM, gx::NOBG, "15/30/60");
      }
    }
    // scope of the last 16 ms
    g.drawRect(176, 35, 60, 70, col::DK);
    int py = 70;
    for (int k = 0; k < 58; k++) {
      float v = e.scope[(e.scopeW + k) % SCOPE_N] * 1.6f;
      if (v > 1) v = 1; if (v < -1) v = -1;
      int y = 70 - (int)(v * 32.0f);
      if (k) g.line(176 + k, py, 177 + k, y, e.playing ? col::OR : col::DIM);
      py = y;
    }
    hints(g, {"Пробел старт  1-6 пресет  T таймер", "Space play  1-6 preset  T timer"},
             {"; . выбор  , / менять  Tab страница", "; . pick  , / change  Tab page"});
  }

  void drawDrone(gx::Gfx& g) const {
    const Params& p = e.p;
    bool sel0 = row == 0;
    rowBg(g, 37, 11, sel0);
    dt(g, 4, 37, 1, sel0 ? col::OR : col::FG, gx::NOBG, lang ? "ROOT" : "ТОНИКА");
    dt(g, 52, 37, 1, sel0 ? col::OR : col::FG, gx::NOBG, noteName(p.root));
    char b[24];
    snprintf(b, sizeof b, "%s %d", lang ? "LAYERS" : "СЛОИ", e.layersOn());
    rt(g, 236, 37, 1, p.drone ? col::SEA : col::DIM, gx::NOBG, b);
    static const Txt head[DRONE_COLS] = {{"НОТА", "NOTE"}, {"ОКТ", "OCT"}, {"РАССТР", "DETUNE"}, {"УРОВЕНЬ", "LEVEL"}};
    static const int cx[DRONE_COLS] = {28, 76, 112, 166};
    for (int c = 0; c < DRONE_COLS; c++) dt(g, cx[c], 50, 1, row > 0 && colSel == c ? col::OR : col::DIM, gx::NOBG, T(head[c]));
    for (int l = 0; l < NLAYERS; l++) {
      int y = 61 + l * 11; bool sel = row == l + 1;
      rowBg(g, y, 11, sel);
      const Layer& y0 = p.L[l];
      snprintf(b, sizeof b, "%d", l + 1);
      dt(g, 6, y, 1, y0.lvl ? col::SEA : col::DIM, gx::NOBG, b);
      auto cell = [&](int c, const char* s) { dt(g, cx[c], y, 1, sel && colSel == c ? col::OR : (y0.lvl ? col::FG : col::DIM), gx::NOBG, s); };
      snprintf(b, sizeof b, "%s +%d", noteName(p.root + y0.semi), y0.semi); cell(0, b);
      snprintf(b, sizeof b, "%+d", y0.oct); cell(1, b);
      snprintf(b, sizeof b, "%dc", y0.det); cell(2, b);
      bar(g, cx[3], y, y0.lvl, 10, sel && colSel == 3, col::SEA);
    }
    hints(g, {"; . слой  Enter столбец  , / менять", "; . layer  Enter column  , / change"},
             {"Пробел старт  1-6 пресет  Tab стр.", "Space play  1-6 preset  Tab page"});
  }

  void drawMotion(gx::Gfx& g) const {
    const Params& p = e.p;
    static const Txt lab[MOTION_ROWS] = {{"СРЕЗ", "CUTOFF"}, {"РЕЗОНАНС", "RESONANCE"}, {"LFO ТЕМП", "LFO RATE"}, {"LFO ГЛУБ.", "LFO DEPTH"},
                                         {"ВОЛНЫ ТЕМП", "SWELL RATE"}, {"ВОЛНЫ ГЛУБ.", "SWELL DEPTH"}, {"ФОРМА", "WAVE"}, {"ЯЗЫК", "LANGUAGE"}};
    char b[24];
    for (int i = 0; i < MOTION_ROWS; i++) {
      int y = 35 + i * 9; bool sel = i == row;
      if (sel) g.fillRect(0, y - 1, 240, 9, col::DK);
      uint16_t c = sel ? col::OR : col::FG;
      dt(g, 4, y, 1, c, gx::NOBG, T(lab[i]));
      int x = 82;
      switch (i) {
        case 0: {
          float hz = cutoffHz(p.cut);
          if (hz >= 1000) snprintf(b, sizeof b, "%.1fk", hz / 1000.0f); else snprintf(b, sizeof b, "%d", (int)(hz + 0.5f));
          dt(g, x, y, 1, c, gx::NOBG, b);
          bar(g, 126, y, (p.cut + 1) / 2, 10, sel, col::FG);
          break;
        }
        case 1: bar(g, 126, y, p.reso, 10, sel, col::FG); break;
        case 2: case 4: {
          int st = i == 2 ? p.lfoRate : p.swRate;
          snprintf(b, sizeof b, "%ds", (int)(lfoPeriod(st) + 0.5f));
          dt(g, x, y, 1, c, gx::NOBG, b);
          bar(g, 126, y, st, 10, sel, col::FG);
          break;
        }
        case 3: bar(g, 126, y, p.lfoDepth, 10, sel, col::FG); break;
        case 5: bar(g, 126, y, p.swDepth, 10, sel, col::FG); break;
        case 6: dt(g, x + 44, y, 1, c, gx::NOBG, waveName(p.wave, lang)); break;
        case 7: dt(g, x + 44, y, 1, c, gx::NOBG, lang ? "ENGLISH" : "РУССКИЙ"); break;
      }
    }
    hints(g, {"; . выбор  , / менять  Tab страница", "; . pick  , / change  Tab page"},
             {"Пробел старт  T таймер  ` назад", "Space play  T timer  ` back"});
  }

  void draw(gx::Gfx& g) const {
    g.clear(col::BG);
    if (e.slept) {
      ct(g, 120, 46, 2, col::FG, gx::NOBG, lang ? "GOOD NIGHT" : "СПОКОЙНОЙ НОЧИ");
      ct(g, 120, 74, 1, col::DIM, gx::NOBG, lang ? "the timer faded the sound out" : "таймер плавно выключил звук");
      ct(g, 120, 112, 1, col::DIM, gx::NOBG, lang ? "any key" : "любая клавиша");
      return;
    }
    header(g);
    if (page == MIX) drawMix(g); else if (page == DRONE) drawDrone(g); else drawMotion(g);
  }
};

}  // namespace dn
