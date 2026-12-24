// Drum machine application: keys, screens (play grid, editor, mixer, style list, menu), settings and slot storage.
// Generic over gx::Gfx, so the same code draws on the device and in the host tests / screenshot tool.
#pragma once
#include <stdio.h>
#include <string.h>
#include "engine.h"
#include "text.h"

namespace dm {
using namespace gx;

struct Input {
  bool ok = false, space = false, tab = false, del = false, back = false;
  bool up = false, down = false, left = false, right = false;
  char ch = 0;      // a key that went down now: lowercase letter, digit or symbol (shifted symbols arrive as typed: ! @ # ...)
  char held = 0;    // a key that is down now (for auto-repeat of [ and ])
};

// Everything that is stored besides the 8 slots (NVS namespace "drums", key "cfg").
struct Saved {
  uint8_t ver, lang, swing, follow, style, var, myKit, mute;
  uint8_t tvol[NT];
  uint16_t bpm;
};
inline bool validSaved(const Saved& s) {
  if (s.ver != 1 || s.lang > 1 || s.swing > SWING_MAX || s.follow > 1 || s.style > MY_STYLE || s.myKit >= NKITS) return false;
  if (s.var >= styleVars(s.style) || s.bpm < BPM_MIN || s.bpm > BPM_MAX) return false;
  for (int i = 0; i < NT; i++) if (s.tvol[i] > 10) return false;
  return true;
}
inline bool validSlot(const Pat& p) {
  if (p.flags > 7) return false;
  for (int t = 0; t < NT; t++) for (int i = 0; i < NS; i++) if (p.s[t][i] > 3) return false;
  return true;
}

struct App {
  enum Screen : uint8_t { PLAY, EDIT, MIX, LIST, MENU };
  Engine* e;
  Screen scr = PLAY;
  uint8_t lang = 0;                       // 0 = Russian, 1 = English
  int curT = 0, curS = 0;                 // editor cursor
  int mixSel = 0;                         // mixer track
  int listSel = 0;                        // style list row
  int menuSel = 0;
  bool armedClear = false, armedReset = false;
  bool dirty = false;                     // settings changed: save "cfg"
  uint32_t now = 0;
  char toast[40] = {0}; uint32_t toastUntil = 0;
  // tap tempo
  uint32_t taps[4] = {0}; int nTaps = 0;
  // auto-repeat of [ ]
  char repCh = 0; uint32_t repStart = 0, repNext = 0;

  explicit App(Engine& eng) : e(&eng) {}

  const char* T(const char* ru, const char* en) const { return lang == 0 ? ru : en; }
  void say(const char* ru, const char* en) { snprintf(toast, sizeof toast, "%s", T(ru, en)); toastUntil = now + 1700; }

  const char* styleName(int s) const {
    if (s == MY_STYLE) return T("Мой бит", "My beat");
    return lang == 0 ? STYLES[s].ru : STYLES[s].en;
  }

  Saved pack() const {
    Saved s; memset(&s, 0, sizeof s);
    s.ver = 1; s.lang = lang; s.swing = (uint8_t)e->swing; s.follow = e->follow; s.style = (uint8_t)e->style; s.var = (uint8_t)e->var;
    s.myKit = e->myKit; s.mute = e->mute; memcpy(s.tvol, e->tvol, NT); s.bpm = (uint16_t)(e->bpm + 0.5f);
    return s;
  }
  void restore(const Saved* s, const Pat* slots, const bool* usedSlots) {
    for (int i = 0; i < NSLOTS; i++) if (slots && usedSlots && usedSlots[i] && validSlot(slots[i])) { e->my[i] = slots[i]; e->used[i] = true; }
    e->slotDirty = 0;
    if (s && validSaved(*s)) {
      lang = s->lang; e->setSwing(s->swing); e->follow = s->follow; e->myKit = s->myKit; e->mute = s->mute;
      memcpy(e->tvol, s->tvol, NT); e->setBpm(s->bpm);
      float b = e->bpm; int sw = e->swing;
      bool fol = e->follow; e->follow = false;
      e->applyNow(s->style, s->var);
      e->follow = fol; e->setBpm(b); e->setSwing(sw);
    }
    dirty = false;
  }

  // ---- logic ----
  void bpmAdj(int d) { e->setBpm(e->bpm + d); dirty = true; }
  void swingAdj(int d) { e->setSwing(e->swing + d); dirty = true; }

  void tap() {
    if (nTaps && now - taps[nTaps - 1] > 2000) nTaps = 0;
    if (nTaps == 4) { for (int i = 0; i < 3; i++) taps[i] = taps[i + 1]; nTaps = 3; }
    taps[nTaps++] = now;
    if (nTaps >= 2) {
      float avg = (float)(taps[nTaps - 1] - taps[0]) / (nTaps - 1);
      e->setBpm(60000.0f / avg); dirty = true;
      char b[24]; snprintf(b, sizeof b, "%d BPM", (int)(e->bpm + 0.5f)); snprintf(toast, sizeof toast, "%s", b); toastUntil = now + 900;
    } else say("Тап-темп: ещё раз", "Tap tempo: again");
  }

  static int nextLevel(int l) { return l == 0 ? 2 : l == 2 ? 3 : l == 3 ? 1 : 0; }

  void enterEdit() {
    int slot = e->beginEdit();
    scr = EDIT; curS = 0; armedClear = false;
    char b[40]; snprintf(b, sizeof b, "%s %d", T("Слот", "Slot"), slot + 1); snprintf(toast, sizeof toast, "%s", b); toastUntil = now + 1500;
    dirty = true;
  }
  void leaveEdit() { scr = PLAY; armedClear = false; say("Сохранено", "Saved"); dirty = true; }

  void toggleTransport() { e->toggle(); }

  void common(const Input& in) {
    // keys with the same meaning on every screen
    if (in.space) { toggleTransport(); }
    if (in.ch == 't') tap();
  }

  void update(const Input& in, uint32_t t) {
    now = t;
    if (toast[0] && now > toastUntil) toast[0] = 0;
    // auto-repeat of the tempo keys
    if (in.ch == '[' || in.ch == ']') { repCh = in.ch; repStart = now; repNext = now + 400; }
    if (!in.held || in.held != repCh) repCh = 0;
    else if (now >= repNext) { bpmAdjKey(repCh, now - repStart > 1500 ? 5 : 1); repNext = now + 70; }
    if (in.ch == '[' || in.ch == ']') bpmAdjKey(in.ch, 1);
    common(in);
    switch (scr) {
      case PLAY: updPlay(in); break;
      case EDIT: updEdit(in); break;
      case MIX: updMix(in); break;
      case LIST: updList(in); break;
      default: updMenu(in); break;
    }
  }
  void bpmAdjKey(char c, int n) { bpmAdj(c == ']' ? n : -n); }

  static int soloIndex(char c) {
    const char* s = "!@#$%^&*";
    for (int i = 0; i < 8; i++) if (s[i] == c) return i;
    return -1;
  }

  void updPlay(const Input& in) {
    if (in.left) { e->nextStyle(-1); listSel = e->pend ? e->pendStyle() : e->style; }
    if (in.right) { e->nextStyle(1); listSel = e->pend ? e->pendStyle() : e->style; }
    if (in.up) e->nextVar(1);
    if (in.down) e->nextVar(-1);
    if (in.ok) { scr = LIST; listSel = e->pend ? e->pendStyle() : e->style; }
    if (in.back) { scr = MENU; menuSel = 0; armedReset = false; }
    if (in.tab || in.ch == 'e') enterEdit();
    if (in.del) { e->mute = 0; e->solo = 0; dirty = true; say("Всё звучит", "All tracks on"); }
    char c = in.ch;
    if (c == 'f') { e->fill(); say("Филл", "Fill"); }
    else if (c == 'm') { scr = MIX; }
    else if (c == 'q') swingAdj(-5);
    else if (c == 'w') swingAdj(5);
    else if (c >= '1' && c <= '8') { e->toggleMute(c - '1'); dirty = true; }
    else if (soloIndex(c) >= 0) { e->toggleSolo(soloIndex(c)); dirty = true; }
  }

  void updEdit(const Input& in) {
    if (in.back || in.tab || in.ch == 'e') { leaveEdit(); return; }
    if (in.left) curS = (curS + NS - 1) % NS;
    if (in.right) curS = (curS + 1) % NS;
    if (in.up) curT = (curT + NT - 1) % NT;
    if (in.down) curT = (curT + 1) % NT;
    if (in.ok) {
      int l = nextLevel(e->cur.s[curT][curS]);
      e->setStep(curT, curS, l); dirty = true;
      if (l) e->preview(curT, l);
    }
    if (in.del) { e->setStep(curT, curS, 0); dirty = true; }
    char c = in.ch;
    if (c >= '1' && c <= '8') { e->editSlot(c - '1'); dirty = true; char b[24]; snprintf(b, sizeof b, "%s %c", T("Слот", "Slot"), c); snprintf(toast, sizeof toast, "%s", b); toastUntil = now + 1200; }
    else if (c == 'p') e->preview(curT, 2);
    else if (c == 'c') { e->clearTrack(curT); dirty = true; say("Дорожка очищена", "Track cleared"); }
    else if (c == 'v') {
      if (armedClear) { e->clearAll(); armedClear = false; dirty = true; say("Всё очищено", "Cleared"); }
      else { armedClear = true; say("v ещё раз: очистить всё", "v again: clear all"); }
    }
    else if (c == 'k') { e->cycleKit(); dirty = true; say("Набор звуков", "Sound kit"); }
    else if (c == 'h') { e->setFlags(e->cur.flags ^ F_SHAKER); dirty = true; }
    else if (c == 'g') { e->setFlags(e->cur.flags ^ F_CONGA); dirty = true; }
    else if (c == 'j') { e->setFlags(e->cur.flags ^ F_EIGHTH); dirty = true; }
    else if (c == 'f') { e->fill(); }
    if (c && c != 'v') armedClear = false;
  }

  void updMix(const Input& in) {
    if (in.back || in.ch == 'm') { scr = PLAY; return; }
    if (in.left) mixSel = (mixSel + NT - 1) % NT;
    if (in.right) mixSel = (mixSel + 1) % NT;
    if (in.up) { e->setVol(mixSel, e->tvol[mixSel] + 1); dirty = true; }
    if (in.down) { e->setVol(mixSel, e->tvol[mixSel] - 1); dirty = true; }
    if (in.ok) { e->toggleMute(mixSel); dirty = true; }
    char c = in.ch;
    if (c >= '1' && c <= '8') { mixSel = c - '1'; e->toggleMute(mixSel); dirty = true; }
    else if (soloIndex(c) >= 0) { e->toggleSolo(soloIndex(c)); dirty = true; }
    if (in.del) { e->mute = 0; e->solo = 0; dirty = true; }
  }

  void updList(const Input& in) {
    if (in.back) { scr = PLAY; return; }
    if (in.up) listSel = (listSel + NSTYLES) % (NSTYLES + 1);
    if (in.down) listSel = (listSel + 1) % (NSTYLES + 1);
    if (in.ok) { e->queue(listSel, 0); scr = PLAY; }
  }

  enum { M_LANG, M_SWING, M_FOLLOW, M_RESET, M_BACK, NMENU };
  void updMenu(const Input& in) {
    if (in.back) { scr = PLAY; return; }
    if (in.up) { menuSel = (menuSel + NMENU - 1) % NMENU; armedReset = false; }
    if (in.down) { menuSel = (menuSel + 1) % NMENU; armedReset = false; }
    int d = in.right ? 1 : in.left ? -1 : 0;
    bool act = in.ok;
    switch (menuSel) {
      case M_LANG: if (d || act) { lang ^= 1; dirty = true; } break;
      case M_SWING: if (d) swingAdj(5 * d); else if (act) swingAdj(e->swing >= SWING_MAX ? -SWING_MAX : 5); break;
      case M_FOLLOW: if (d || act) { e->follow = !e->follow; dirty = true; } break;
      case M_RESET:
        if (act) {
          if (armedReset) {
            for (int i = 0; i < NSLOTS; i++) e->clearSlot(i);
            armedReset = false; dirty = true; say("Свои биты удалены", "My beats deleted");
          } else armedReset = true;
        }
        break;
      default: if (act) scr = PLAY; break;
    }
  }

  // ---- drawing ----
  static constexpr int GX = 28, GY = 31, CW = 13, RH = 11;
  static uint16_t trackColor(int t) {
    static const uint16_t c[NT] = {kOR, kRED, kMAG, kYEL, rgb(190, 160, 40), kBL, kCYN, kGRN};
    return c[t & 7];
  }
  static uint16_t shade(uint16_t c, int pct) {   // scales an RGB565 colour
    int r = ((c >> 11) & 31) * pct / 100, g = ((c >> 5) & 63) * pct / 100, b = (c & 31) * pct / 100;
    return (uint16_t)((r << 11) | (g << 5) | b);
  }

  void hint(Gfx& g, const char* s) {
    g.fillRect(0, 123, W, 12, kBG);
    dt(g, 2, 125, 1, kDIM, kBG, s);
  }

  void drawGrid(Gfx& g, bool editing) {
    bool sh = (e->cur.flags & F_SHAKER) != 0, cg = (e->cur.flags & F_CONGA) != 0;
    int cur = e->playing ? e->lastStep : -1;
    for (int t = 0; t < NT; t++) {
      int y = GY + t * RH;
      bool aud = e->audible(t);
      uint16_t tc = aud ? trackColor(t) : kDK;
      bool solo = (e->solo >> t) & 1;
      if (solo) g.fillRect(0, y, 14, 10, kYEL);
      dt(g, 1, y + 1, 1, solo ? kBG : (aud ? tc : kDIM), solo ? kYEL : kBG, trackShort(t, sh, cg));
      // volume mark between label and grid
      g.fillRect(15, y + 4, 11, 2, kDK);
      g.fillRect(15, y + 4, e->tvol[t] * 11 / 10, 2, aud ? shade(tc, 70) : kDIM);
      for (int i = 0; i < NS; i++) {
        int x = GX + i * CW;
        int lv = e->cur.s[t][i];
        bool col = i == cur;
        uint16_t off = col ? rgb(74, 74, 70) : ((i / 4) & 1 ? rgb(30, 30, 28) : rgb(46, 46, 43));
        g.fillRect(x, y, CW - 2, RH - 2, off);
        if (lv) {
          uint16_t c = aud ? tc : rgb(70, 70, 66);
          if (col && aud) c = kFG;
          if (lv == 3) g.fillRect(x, y, CW - 2, RH - 2, c);
          else if (lv == 2) g.fillRect(x + 1, y + 1, CW - 4, RH - 4, c);
          else g.fillRect(x + 4, y + 3, 3, 3, c);
        }
      }
    }
    if (cur >= 0) {   // marker above the running column
      int x = GX + cur * CW;
      g.fillTri(x + 1, GY - 4, x + 8, GY - 4, x + 4, GY - 1, kFG);
    }
    if (editing) {
      int x = GX + curS * CW, y = GY + curT * RH;
      g.drawRect(x - 1, y - 1, CW, RH, kYEL);
      g.drawRect(x - 1, y - 1, CW, RH, kYEL);
    }
  }

  void header(Gfx& g, bool editing) {
    // transport icon
    if (e->playing) g.fillTri(3, 4, 3, 14, 11, 9, kGRN); else g.fillRect(3, 4, 8, 10, kRED);
    int s = e->style, v = e->var;
    const char* nm = styleName(s);
    int sz = tw(nm, 2) <= 140 ? 2 : 1;
    dt(g, 15, sz == 2 ? 2 : 6, sz, editing ? kYEL : kFG, kBG, nm);
    char b[32];
    snprintf(b, sizeof b, "%d", (int)(e->bpm + 0.5f));
    rt(g, 236, 2, 2, kOR, kBG, b);
    rt(g, 238, 20, 1, kDIM, kBG, "BPM");
    snprintf(b, sizeof b, "%s %d/%d", T("Вар", "Var"), v + 1, styleVars(s));
    dt(g, 3, 20, 1, kFG, kBG, b);
    snprintf(b, sizeof b, "%s %d", T("Свинг", "Swing"), e->swing);
    dt(g, 52, 20, 1, e->swing ? kCYN : kDIM, kBG, b);
    if (e->pend) {
      snprintf(b, sizeof b, "> %s %d", styleName(e->pendStyle()), e->pendVar() + 1);
      dt(g, 108, 20, 1, kYEL, kBG, b);
    } else if (e->fillReq || e->fillOn) dt(g, 108, 20, 1, kMAG, kBG, T("филл", "fill"));
    else if (editing) { snprintf(b, sizeof b, "%s %d  %s", T("слот", "slot"), v + 1, kit(e->kitId()).name); dt(g, 108, 20, 1, kOR, kBG, b); }
  }

  void toastOrHint(Gfx& g, const char* h) {
    if (toast[0]) { g.fillRect(0, 123, W, 12, kBG); dt(g, 2, 125, 1, kYEL, kBG, toast); }
    else hint(g, h);
  }

  void drawPlay(Gfx& g) {
    g.clear(kBG);
    header(g, false);
    drawGrid(g, false);
    toastOrHint(g, T("Пробел ,/ стиль ;. вар f филл e бит", "Space ,/ style ;. var f fill e edit"));
  }
  void drawEdit(Gfx& g) {
    g.clear(kBG);
    header(g, true);
    drawGrid(g, true);
    toastOrHint(g, T("Enter шаг p звук c стереть 1-8 слот", "Enter step p hear c clear 1-8 slot"));
  }
  void drawMix(Gfx& g) {
    g.clear(kBG);
    dt(g, 4, 3, 2, kFG, kBG, T("Микшер", "Mixer"));
    rt(g, 236, 6, 1, kDIM, kBG, "M/S");
    bool sh = (e->cur.flags & F_SHAKER) != 0, cg = (e->cur.flags & F_CONGA) != 0;
    for (int t = 0; t < NT; t++) {
      int x = 8 + t * 28, base = 104;
      bool aud = e->audible(t);
      uint16_t c = aud ? trackColor(t) : kDIM;
      for (int k = 0; k < 10; k++) {
        int y = base - (k + 1) * 7;
        g.fillRect(x, y, 18, 5, k < e->tvol[t] ? c : rgb(34, 34, 32));
      }
      if (t == mixSel) g.drawRect(x - 3, 22, 24, 95, kYEL);
      dt(g, x + 3, 108, 1, aud ? kFG : kDIM, kBG, trackShort(t, sh, cg));
      char b[4]; snprintf(b, sizeof b, "%d", t + 1);
      dt(g, x + 6, 24, 1, kDIM, kBG, b);
      if ((e->solo >> t) & 1) dt(g, x + 6, 14, 1, kYEL, kBG, "S");
      else if ((e->mute >> t) & 1) dt(g, x + 6, 14, 1, kRED, kBG, "M");
    }
    toastOrHint(g, T(",/ дорожка ;. уровень Enter тихо m", ",/ track ;. level Enter mute m back"));
  }
  void drawList(Gfx& g) {
    g.clear(kBG);
    dt(g, 4, 2, 1, kOR, kBG, T("Стиль", "Style"));
    char b[40]; snprintf(b, sizeof b, "%d", NSTYLES);
    rt(g, 236, 2, 1, kDIM, kBG, b);
    int rows = 10, first = listSel - rows / 2; int total = NSTYLES + 1;
    if (first > total - rows) first = total - rows;
    if (first < 0) first = 0;
    for (int r = 0; r < rows && first + r < total; r++) {
      int s = first + r, y = 13 + r * 11;
      bool sel = s == listSel;
      if (sel) g.fillRect(0, y - 1, W, 11, rgb(50, 50, 46));
      if (s == e->style) g.fillTri(3, y, 3, y + 7, 8, y + 3, kGRN);
      dt(g, 14, y, 1, sel ? kFG : (s == MY_STYLE ? kCYN : rgb(180, 176, 168)), sel ? rgb(50, 50, 46) : kBG, styleName(s));
      if (s != MY_STYLE) { snprintf(b, sizeof b, "%d", STYLES[s].bpm); rt(g, 200, y, 1, kDIM, sel ? rgb(50, 50, 46) : kBG, b); }
      snprintf(b, sizeof b, "x%d", styleVars(s));
      rt(g, 234, y, 1, kYEL, sel ? rgb(50, 50, 46) : kBG, b);
    }
    hint(g, T(";. выбор  Enter в очередь  ` назад", ";. move  Enter queue  ` back"));
  }
  void drawMenu(Gfx& g) {
    g.clear(kBG);
    dt(g, 4, 3, 2, kFG, kBG, T("Меню", "Menu"));
    for (int i = 0; i < NMENU; i++) {
      int y = 28 + i * 16;
      bool sel = i == menuSel;
      if (sel) g.fillRect(0, y - 3, W, 14, rgb(50, 50, 46));
      uint16_t bg = sel ? rgb(50, 50, 46) : kBG;
      const char* label = ""; char val[16] = "";
      switch (i) {
        case M_LANG: label = T("Язык", "Language"); snprintf(val, sizeof val, "%s", lang == 0 ? "RU" : "EN"); break;
        case M_SWING: label = T("Свинг", "Swing"); snprintf(val, sizeof val, "%d%%", e->swing); break;
        case M_FOLLOW: label = T("Темп по стилю", "Tempo follows style"); snprintf(val, sizeof val, "%s", e->follow ? T("да", "on") : T("нет", "off")); break;
        case M_RESET: label = armedReset ? T("Enter: удалить свои биты", "Enter: delete my beats") : T("Удалить свои биты", "Delete my beats"); break;
        default: label = T("Назад", "Back"); break;
      }
      dt(g, 8, y, 1, i == M_RESET && armedReset ? kRED : kFG, bg, label);
      if (val[0]) rt(g, 230, y, 1, kOR, bg, val);
    }
    hint(g, T(";. выбор  ,/ значение  Enter  ` назад", ";. move  ,/ value  Enter  ` back"));
  }

  void draw(Gfx& g) {
    switch (scr) {
      case PLAY: drawPlay(g); break;
      case EDIT: drawEdit(g); break;
      case MIX: drawMix(g); break;
      case LIST: drawList(g); break;
      default: drawMenu(g); break;
    }
  }
};

}  // namespace dm
