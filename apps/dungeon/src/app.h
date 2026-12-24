// UI of the dungeon synth: input handling, saved settings, RU/EN texts and the two screens (play, settings).
// No hardware here: the same code runs on the board, in the host tests and in the screenshot tool.
#pragma once
#include <stdio.h>
#include "engine.h"
#include "text.h"

namespace dg {

namespace col {
using gx::rgb;
constexpr uint16_t BG = rgb(12, 12, 16), STONE = rgb(54, 54, 64), STONE2 = rgb(30, 30, 38), BONE = rgb(226, 218, 196),
                   DIM = rgb(120, 116, 108), TORCH = rgb(255, 150, 40), FLAME = rgb(255, 205, 80), BLOOD = rgb(170, 36, 36),
                   MOSS = rgb(110, 150, 90);
}

struct Input {
  uint32_t keys = 0;                 // note keys held right now (bit = key position)
  char ch = 0;                       // one new character key this frame
  char held = 0;                     // '-' or '=' kept down (repeat)
  bool tab = false, ok = false, space = false, del = false, back = false;
  bool up = false, down = false, left = false, right = false;   // ; . , /
};

struct Saved {
  uint8_t magic, ver;
  uint8_t preset, scale, root, oct, bpm, chord, arpMode, arpRate, arpOct, hold, drone, droneLvl, rev, echo, dark, lang;
};
constexpr uint8_t SAVED_MAGIC = 0xD6, SAVED_VER = 1;

struct Txt { const char* ru; const char* en; };
inline const char* chordName(int c, int lang) {
  static const Txt n[NCHORDS] = {{"нет", "off"}, {"квинта", "power"}, {"триада", "triad"}, {"септ", "7th"}};
  return lang ? n[c].en : n[c].ru;
}
inline const char* arpName(int a, int lang) {
  static const Txt n[NARPS] = {{"нет", "off"}, {"вверх", "up"}, {"вниз", "down"}, {"вв-вн", "up-dn"}, {"случ.", "rand"}};
  return lang ? n[a].en : n[a].ru;
}
inline const char* droneName(int d, int lang) {
  static const Txt n[NDRONEMODES] = {{"нет", "off"}, {"корень", "root"}, {"корень+5", "root+5"}, {"бездна", "abyss"}};
  return lang ? n[d].en : n[d].ru;
}
inline const char* rateName(int r) { static const char* const n[NRATES] = {"1/4", "1/8", "1/8T", "1/16"}; return n[r < 0 ? 0 : (r >= NRATES ? NRATES - 1 : r)]; }

constexpr int NMENU = 6;
enum Screen { PLAY = 0, MENU };

struct App {
  Engine& e;
  int scr = PLAY, menuSel = 0, lang = 1;   // 0 RU, 1 EN (English by default)
  bool dirty = false;
  char holdCh = 0; uint32_t holdSince = 0, nextRep = 0;
  uint32_t prevKeys = 0;
  explicit App(Engine& en) : e(en) {}

  // ---------- storage ----------
  Saved pack() const {
    Saved s;
    s.magic = SAVED_MAGIC; s.ver = SAVED_VER;
    s.preset = e.presetId; s.scale = e.scaleId; s.root = e.root; s.oct = (uint8_t)(e.oct + 1); s.bpm = e.bpm;
    s.chord = e.chord; s.arpMode = e.arpMode; s.arpRate = e.arpRate; s.arpOct = e.arpOct; s.hold = e.hold;
    s.drone = e.drone; s.droneLvl = e.droneLvl; s.rev = e.rev; s.echo = e.echoLvl; s.dark = e.dark; s.lang = lang;
    return s;
  }
  static bool valid(const Saved& s) {
    return s.magic == SAVED_MAGIC && s.ver == SAVED_VER && s.preset < NPRESETS && s.scale < NSCALES && s.root < 12 && s.oct <= 2 &&
           s.bpm >= BPM_MIN && s.bpm <= BPM_MAX && s.chord < NCHORDS && s.arpMode < NARPS && s.arpRate < NRATES && s.arpOct >= 1 &&
           s.arpOct <= 3 && s.hold <= 1 && s.drone < NDRONEMODES && s.droneLvl <= 10 && s.rev <= 10 && s.echo <= 10 && s.dark <= 10 && s.lang <= 1;
  }
  bool restore(const Saved* s) {   // false (and defaults kept) when absent or damaged
    if (!s || !valid(*s)) return false;
    e.presetId = s->preset; e.scaleId = s->scale; e.root = s->root; e.oct = (int)s->oct - 1; e.bpm = s->bpm;
    e.chord = s->chord; e.arpMode = s->arpMode; e.arpRate = s->arpRate; e.arpOct = s->arpOct; e.hold = s->hold != 0;
    e.drone = s->drone; e.droneLvl = s->droneLvl; e.rev = s->rev; e.echoLvl = s->echo; e.dark = s->dark; lang = s->lang;
    e.applyDrone();
    return true;
  }

  // ---------- input ----------
  void bumpBpm(int d) { e.setBpm(e.bpm + d); dirty = true; }
  void menuChange(int d) {
    switch (menuSel) {
      case 0: e.rev = clamp(e.rev + d, 0, 10); break;
      case 1: e.echoLvl = clamp(e.echoLvl + d, 0, 10); break;
      case 2: e.dark = clamp(e.dark + d, 0, 10); break;
      case 3: e.setDroneLvl(e.droneLvl + d); break;
      case 4: e.arpOct = clamp(e.arpOct + d, 1, 3); break;
      case 5: lang = lang ? 0 : 1; break;
    }
    dirty = true;
  }
  static int clamp(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

  void update(const Input& in, uint32_t now) {
    // notes: the difference between the keys down now and a frame ago
    uint32_t k = in.keys & ((1u << NKEYS) - 1);
    if (scr == PLAY) {
      for (int p = 0; p < NKEYS; p++) {
        bool was = (prevKeys >> p) & 1, is = (k >> p) & 1;
        if (is && !was) e.press(p);
        if (!is && was) e.release(p);
      }
    } else {
      for (int p = 0; p < NKEYS; p++) if ((prevKeys >> p) & 1) e.release(p);
    }
    prevKeys = scr == PLAY ? k : 0;

    // repeat for tempo keys
    if (in.held) {
      if (in.held != holdCh) { holdCh = in.held; holdSince = now; nextRep = now + 450; }
      else if (now >= nextRep && scr == PLAY) { bumpBpm(in.held == '=' ? 1 : -1); nextRep = now + (now - holdSince > 1800 ? 25 : 70); }
    } else holdCh = 0;

    if (in.tab) { scr = scr == PLAY ? MENU : PLAY; if (scr == MENU) e.allOff(); dirty = true; }
    if (scr == MENU) {
      if (in.back) { scr = PLAY; dirty = true; }
      if (in.up) menuSel = (menuSel + NMENU - 1) % NMENU;
      if (in.down) menuSel = (menuSel + 1) % NMENU;
      if (in.left) menuChange(-1);
      if (in.right || in.ok) menuChange(+1);
      return;
    }
    // play screen
    if (in.up) { e.setScale(e.scaleId - 1); dirty = true; }
    if (in.down) { e.setScale(e.scaleId + 1); dirty = true; }
    if (in.left) { e.setRoot(e.root - 1); dirty = true; }
    if (in.right) { e.setRoot(e.root + 1); dirty = true; }
    if (in.space) { e.setDrone(e.drone + 1); dirty = true; }
    if (in.ok) { e.setHold(!e.hold); dirty = true; }
    if (in.del) e.allOff();
    if (in.back) { lang = lang ? 0 : 1; dirty = true; }
    char c = in.ch;
    if (c >= '1' && c <= '8') { e.setPreset(c - '1'); dirty = true; }
    else if (c == '9') { e.setArp(e.arpMode + 1); dirty = true; }
    else if (c == '0') { e.setChord(e.chord + 1); dirty = true; }
    else if (c == '\'') { e.setRate(e.arpRate + 1); dirty = true; }
    else if (c == '[') { e.setOct(e.oct - 1); dirty = true; }
    else if (c == ']') { e.setOct(e.oct + 1); dirty = true; }
    else if (c == '-') bumpBpm(-1);
    else if (c == '=') bumpBpm(+1);
  }

  // ---------- drawing ----------
  void flame(gx::Gfx& g, int x, int y, uint32_t now) const {
    int f = (int)((now / 90) % 5);
    static const int8_t jit[5] = {0, 1, -1, 1, 0};
    g.fillRect(x - 1, y + 8, 3, 12, col::STONE);
    g.fillTri(x - 4, y + 8, x + 4, y + 8, x + jit[f], y - 4 - (f & 1), col::TORCH);
    g.fillTri(x - 2, y + 8, x + 2, y + 8, x - jit[f], y + 1, col::FLAME);
  }
  void drawKeys(gx::Gfx& g, uint32_t lit) const {
    static const int rowLen[3] = {7, 9, 10}, rowX[3] = {26, 18, 10}, rowY[3] = {83, 68, 53};
    int pos = 0;
    for (int r = 0; r < 3; r++) {
      for (int i = 0; i < rowLen[r]; i++, pos++) {
        int x = rowX[r] + i * 17, y = rowY[r];
        bool on = (lit >> pos) & 1;
        bool tonic = posDegree(pos) % 7 == 0;
        char t[2] = {posKey(pos), 0};
        if (on) { g.fillRect(x, y, 15, 13, col::TORCH); g.text(x + 5, y + 3, 1, col::BG, gx::NOBG, t); }
        else {
          g.fillRect(x, y, 15, 13, col::STONE2); g.drawRect(x, y, 15, 13, tonic ? col::BLOOD : col::STONE);
          g.text(x + 5, y + 3, 1, tonic ? col::BLOOD : col::DIM, gx::NOBG, t);
        }
      }
    }
  }
  void draw(gx::Gfx& g, uint32_t now) const {
    g.clear(col::BG);
    if (scr == MENU) { drawMenu(g); return; }
    const Preset& p = preset(e.presetId);
    dt(g, 4, 2, 2, col::BONE, gx::NOBG, lang ? p.en : p.ru);
    char b[16]; snprintf(b, sizeof b, "%d", e.bpm);
    rt(g, 236, 2, 2, col::TORCH, gx::NOBG, b);
    rt(g, 236, 19, 1, col::DIM, gx::NOBG, lang ? "BPM" : "темп");
    char l[48]; const Scale& sc = scale(e.scaleId);
    snprintf(l, sizeof l, "%s  %s", rootName(e.root), lang ? sc.en : sc.ru);
    dt(g, 4, 20, 1, col::MOSS, gx::NOBG, l);
    g.hline(0, 29, 240, col::STONE);
    // status: two columns
    char v[40];
    dt(g, 4, 33, 1, col::DIM, gx::NOBG, lang ? "DRONE" : "ДРОН");
    dt(g, 44, 33, 1, e.drone ? col::TORCH : col::DIM, gx::NOBG, droneName(e.drone, lang));
    dt(g, 124, 33, 1, col::DIM, gx::NOBG, lang ? "CHORD" : "АККОРД");
    dt(g, 172, 33, 1, e.chord ? col::TORCH : col::DIM, gx::NOBG, chordName(e.chord, lang));
    dt(g, 4, 43, 1, col::DIM, gx::NOBG, lang ? "ARP" : "АРП");
    snprintf(v, sizeof v, e.arpMode ? "%s %s%s" : "%s", arpName(e.arpMode, lang), rateName(e.arpRate), e.hold ? " *" : "");
    dt(g, 44, 43, 1, e.arpMode ? col::TORCH : col::DIM, gx::NOBG, v);
    dt(g, 124, 43, 1, col::DIM, gx::NOBG, lang ? "OCT" : "ОКТ");
    snprintf(v, sizeof v, "%+d", e.oct);
    dt(g, 172, 43, 1, col::BONE, gx::NOBG, v);
    drawKeys(g, e.litMask());
    // right: meter and a torch
    int mh = (int)(e.peak * 43.0f); if (mh > 43) mh = 43;
    g.drawRect(222, 53, 10, 45, col::STONE);
    if (mh > 0) g.fillRect(223, 53 + 43 - mh + 1, 8, mh, mh > 36 ? col::BLOOD : col::TORCH);
    flame(g, 212, 33, now);
    g.hline(0, 102, 240, col::STONE);
    int page = (int)((now / 3000) % 2);
    static const Txt h[2][2] = {
      {{"1-8 звук   9 арп   0 аккорд", "1-8 sound  9 arp  0 chord"}, {"Пробел дрон   Enter удержать", "Space drone  Enter hold"}},
      {{"; . лад  , / тоника  [ ] окт", "; . scale  , / root  [ ] oct"}, {"- = темп  ' ритм  Tab меню", "- = tempo  ' rate  Tab menu"}},
    };
    dt(g, 4, 107, 1, col::DIM, gx::NOBG, lang ? h[page][0].en : h[page][0].ru);
    dt(g, 4, 119, 1, col::DIM, gx::NOBG, lang ? h[page][1].en : h[page][1].ru);
  }
  void drawMenu(gx::Gfx& g) const {
    ct(g, 120, 3, 2, col::BONE, gx::NOBG, lang ? "SETTINGS" : "НАСТРОЙКИ");
    g.hline(0, 22, 240, col::STONE);
    static const Txt lab[NMENU] = {{"Реверб", "Reverb"}, {"Эхо", "Echo"}, {"Тьма (тон)", "Dark (tone)"}, {"Громк. дрона", "Drone level"}, {"Октав арпа", "Arp octaves"}, {"Язык", "Language"}};
    const int vals[NMENU] = {e.rev, e.echoLvl, e.dark, e.droneLvl, e.arpOct, lang};
    for (int i = 0; i < NMENU; i++) {
      int y = 27 + i * 14;
      bool sel = i == menuSel;
      if (sel) g.fillRect(0, y - 2, 240, 13, col::STONE2);
      dt(g, 8, y, 1, sel ? col::TORCH : col::BONE, gx::NOBG, lang ? lab[i].en : lab[i].ru);
      if (i == 5) { dt(g, 130, y, 1, sel ? col::TORCH : col::BONE, gx::NOBG, lang ? "ENGLISH" : "РУССКИЙ"); continue; }
      int n = i == 4 ? 3 : 10;
      for (int k = 0; k < n; k++) {
        bool f = k < vals[i];
        g.fillRect(130 + k * 10, y, 8, 8, f ? (sel ? col::TORCH : col::DIM) : col::STONE2);
      }
    }
    dt(g, 4, 119, 1, col::DIM, gx::NOBG, lang ? "; . pick   , / change   Tab back" : "; . выбор   , / менять   Tab назад");
  }
};

}  // namespace dg
