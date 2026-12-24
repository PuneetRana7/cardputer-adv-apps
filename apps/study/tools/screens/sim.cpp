// Host tool: renders the real screens (the same draw code) against a command recorder; screens.html turns them into pictures.
// Build: c++ -std=c++17 -I../../src sim.cpp -o sim && (printf 'const SCENES='; ./sim; printf ';') > scenes.js
#include <stdio.h>
#include <string>
#include "app.h"
using namespace st;

struct Rec {
  std::string o; int size = 1, cx = 0, cy = 0; uint16_t fg = 0, bg = 0; bool first = true;
  void cmd(const std::string& s) { if (!first) o += ","; first = false; o += s; }
  static std::string n(int v) { return std::to_string(v); }
  void fillSprite(uint16_t c) { cmd("[\"c\"," + n(c) + "]"); }
  void fillRect(int x, int y, int w, int h, uint16_t c) { cmd("[\"f\"," + n(x) + "," + n(y) + "," + n(w) + "," + n(h) + "," + n(c) + "]"); }
  void drawRect(int x, int y, int w, int h, uint16_t c) { cmd("[\"r\"," + n(x) + "," + n(y) + "," + n(w) + "," + n(h) + "," + n(c) + "]"); }
  void fillCircle(int x, int y, int r, uint16_t c) { cmd("[\"fc\"," + n(x) + "," + n(y) + "," + n(r) + "," + n(c) + "]"); }
  void drawCircle(int x, int y, int r, uint16_t c) { cmd("[\"dc\"," + n(x) + "," + n(y) + "," + n(r) + "," + n(c) + "]"); }
  void setTextSize(int s) { size = s; }
  void setTextColor(uint16_t f, uint16_t b) { fg = f; bg = b; }
  void setCursor(int x, int y) { cx = x; cy = y; }
  void print(const char* s) {
    cmd("[\"t\"," + n(cx) + "," + n(cy) + "," + n(size) + "," + n(fg) + "," + n(bg) + ",\"" + std::string(s) + "\"]");
    cx += 6 * size * (int)strlen(s);
  }
};

static std::string scenes;
static void emit(const char* name, App& a) {
  Rec r; a.draw(r);
  if (!scenes.empty()) scenes += ",";
  scenes += std::string("{\"name\":\"") + name + "\",\"cmds\":[" + r.o + "]}";
}
static Input key(char c, uint32_t t) { Input i; i.ch = c; i.now = t; i.press = true; return i; }
static Input enterKey(uint32_t t) { Input i; i.enter = true; i.now = t; i.press = true; return i; }

int main() {
  setPalette([](int r, int g, int b) { return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)); });
  App a; a.begin(2026, 2478, true);
  uint32_t t = 10000;
  // a plausible learner: some xp, a streak, a few cards already known
  a.pf.xp = 410; a.pf.streak = 5; a.pf.best = 9; a.pf.goalDay = 2478; a.pf.dayStamp = 2478; a.pf.dayXp = 34; a.pf.answers = 380; a.pf.right = 317;
  for (int i = 0; i < 140; i++) { a.deck[0].c[i].box = 1 + i % 7; a.deck[0].c[i].due = (uint16_t)((2478 + (i % 9) - 3) & 1023); }
  for (int i = 0; i < 60; i++) { a.deck[1].c[i].box = 1 + i % 6; a.deck[1].c[i].due = (uint16_t)((2478 + (i % 7) - 2) & 1023); }
  a.set.lvl[0] = 2; a.set.lvl[1] = 2; a.set.lvl[2] = 3; a.set.lvl[3] = 2; a.applyLevels();
  a.now = t; emit("home", a);
  a.set.ui = 1; emit("home-en", a); a.set.ui = 0;
  a.update(key('1', t)); emit("music", a);
  a.update(key('1', t += 50)); a.update(Input()); a.ei.root = 60; a.ei.idx = 2; emit("ear-intervals", a);
  a.update(key('1' + a.ei.correct, t += 500)); emit("ear-intervals-answer", a);
  a.scr = App::MUSIC; a.update(key('3', t += 50)); a.nr.level = 2; a.nr.d = -1; a.nr.bass = false; a.nr.answered = false; emit("staff", a);
  a.nr.d = 9; a.nr.answer('d'); emit("staff-answer", a);
  a.nr.level = 3; a.nr.bass = true; a.nr.d = -8; a.nr.answered = false; emit("staff-bass", a);
  a.scr = App::MUSIC; a.update(key('2', t += 50)); emit("ear-note", a);
  a.scr = App::MUSIC; a.update(key('4', t += 50)); a.update(enterKey(t += 50));
  a.rh.pattern = 0x6D; a.rh.level = 2; a.now = a.rh.tapStart() - 100; emit("rhythm-listen", a);
  a.now = a.rh.tapStart() + a.rh.beatMs * 2;
  a.rh.nt = 0; for (int i : {0, 2, 3, 5, 6}) a.rh.taps[a.rh.nt++] = a.rh.slotTime(a.rh.tapStart(), i) + (i * 7 % 40) - 15; emit("rhythm-tap", a);
  a.now = a.rh.endAt() + 10; a.rh.score(); emit("rhythm-result", a);
  a.scr = App::HOME; a.update(key('2', t += 50)); emit("english-menu", a);
  a.update(key('1', t += 50));
  {   // first lesson of a fresh learner: the learn step
    App f; f.begin(5, 2478, true); f.lang = 0; f.sess.begin(f.deck[0], Q_CHOICE, 2478, f.rng, t); f.scr = App::QUIZ; f.now = t;
    f.sess.next(t); f.sess.next(t); emit("learn", f);
  }
  a.sess.begin(a.deck[0], Q_CHOICE, 2478, a.rng, t); a.scr = App::QUIZ; a.lang = 0;
  while (a.sess.phase == Session::LEARN) a.sess.next(t);
  emit("choice", a);
  a.sess.choose((a.sess.correct + 1) & 3, t); emit("choice-wrong", a);
  a.scr = App::HOME; a.update(key('3', t += 50)); a.update(key('2', t += 50));
  while (a.sess.phase == Session::LEARN) a.sess.next(t);
  const char* w = a.sess.word().w; for (const char* c = w; *c && a.sess.typedLen < 3; c++) a.sess.typeChar(*c);
  a.now = 400; emit("type-es", a);
  a.scr = App::LANGMENU; a.lang = 1; a.update(key('3', t += 50)); a.vq.tenseFilter = T_PRET; a.vq.verb = 0; a.vq.tense = T_PRET; a.vq.person = 3;
  conjugate(VERBS[0], T_PRET, 3, a.vq.answer, sizeof a.vq.answer); a.vq.typeChar('f'); a.vq.typeChar('u'); a.vq.typeChar('i');
  emit("verbs", a);
  a.scr = App::PROFILE; emit("profile", a);
  a.scr = App::MRESULT; a.resRight = 9; a.resTotal = 10; a.resXp = 36; a.resLevelFrom = 2; a.resLevelTo = 3; emit("music-result", a);
  printf("[%s]\n", scenes.c_str());
}
