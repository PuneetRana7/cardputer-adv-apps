// The whole app as a hardware-free state machine: update(Input) and draw(canvas). main.cpp only feeds keys and time,
// plays the tones the app asks for, saves to NVS and shows the canvas.
#pragma once
#include <stdio.h>
#include <string.h>
#include "srs.h"
#include "music.h"
#include "verbs.h"
#include "data_en.h"
#include "data_es.h"

namespace st {

static uint16_t cBG, cFG, cOR, cDIM, cRD, cGN, cYL;
template <class F> inline void setPalette(F rgb) {
  cBG = rgb(0, 0, 0); cFG = rgb(238, 234, 226); cOR = rgb(255, 140, 0); cDIM = rgb(120, 120, 114);
  cRD = rgb(225, 70, 60); cGN = rgb(80, 200, 110); cYL = rgb(250, 210, 60);
}

struct Input {
  char ch = 0;                   // a-z 0-9 space - (lowercase)
  bool up = false, down = false, left = false, right = false;
  bool ok = false, enter = false, del = false, back = false;
  bool press = false;            // any key went down (rhythm taps)
  uint32_t now = 0;              // ms
};

// Saved settings (small POD, stored as one NVS blob).
struct Settings {
  uint8_t ver = 1, ui = 0, sound = 1, vol = 170;
  uint8_t lvl[4] = {1, 1, 1, 1};     // ear intervals, ear notes, staff reading, rhythm
  uint8_t best[4] = {0, 0, 0, 0};    // best run score of each
  uint8_t verbsBest = 0, pad = 0;
};

class App {
 public:
  enum Scr { DATE, HOME, MUSIC, LANGMENU, QUIZ, QRESULT, EAR_INT, EAR_NOTE, STAFF, RHYTHM, MRESULT, VERBS, PROFILE };

  Scr scr = HOME;
  int sel = 0, lang = 0;                 // lang: 0 English, 1 Spanish
  Settings set;
  Profile pf;
  Deck deck[2];
  Session sess;
  EarInterval ei; EarNote en; NoteRead nr; Rhythm rh; VerbQuiz vq;
  ToneSeq seq;
  Rng rng;
  int today = 1; bool dateKnown = false, dateSkipped = false;
  uint32_t now = 0;
  bool dirty = false;                    // progress changed: save soon
  bool deckDirty = false;                // card states changed (saved when the session is left: fewer flash writes)
  int toneHz = 0, toneMs = 0;            // requested beep (main plays and clears)
  int setDateY = 0, setDateM = 0, setDateD = 0;   // set when the user typed a date: main writes it to the RTC
  bool dateChosen = false;
  // result screen data
  int resXp = 0, resRight = 0, resTotal = 0, resLevelFrom = 0, resLevelTo = 0, resKind = 0; bool resLevelUp = false;
  uint32_t fbAt = 0, levelUpAt = 0;
  int lastSessXp = 0, runXp = 0;
  char dateBuf[12] = {0}; int dateLen = 0; bool dateBad = false;
  int verbXp = 0;

  App() { deck[0].init(WORDS_EN, N_EN); deck[1].init(WORDS_ES, N_ES); }
  void begin(uint32_t seed, int day, bool known) {
    rng.seed(seed);
    today = day; dateKnown = known;
    scr = known ? HOME : DATE;
    applyLevels();
  }
  void applyLevels() {
    ei.level = clampLvl(set.lvl[0]); en.level = clampLvl(set.lvl[1]); nr.level = clampLvl(set.lvl[2]); rh.level = clampLvl(set.lvl[3]);
  }
  static int clampLvl(int v) { return v < 1 ? 1 : v > 4 ? 4 : v; }
  const char* T(const char* ru, const char* en_) const { return set.ui == 0 ? ru : en_; }

  bool takeTone(int& hz, int& ms) {
    if (!set.sound) { toneHz = 0; return false; }
    if (!toneHz) return false;
    hz = toneHz; ms = toneMs; toneHz = 0; return true;
  }
  void beep(int hz, int ms) { toneHz = hz; toneMs = ms; }
  void good() { beep(988, 70); }
  void bad() { beep(196, 160); }

  void addXp(int n) {
    if (n <= 0) return;
    if (pf.addXp(n, today)) { levelUpAt = now; beep(1318, 120); }
    dirty = true;
  }

  // ---------------- update ----------------
  void update(const Input& in) {
    now = in.now;
    int hz, ms;
    if (seq.poll(now, hz, ms) && set.sound) { toneHz = hz; toneMs = ms; }
    if (scr == RHYTHM) {
      if (rh.poll(now, hz, ms) && set.sound) { toneHz = hz; toneMs = ms; }
      if (rh.finished(now)) { rh.score(); if (rh.stars >= 2) good(); else bad(); }
    }
    if (!(in.ch || in.up || in.down || in.left || in.right || in.ok || in.enter || in.del || in.back || in.press)) {
      autoAdvance();
      return;
    }
    switch (scr) {
      case DATE: updDate(in); break;
      case HOME: updHome(in); break;
      case MUSIC: updMusic(in); break;
      case LANGMENU: updLang(in); break;
      case QUIZ: updQuiz(in); break;
      case QRESULT: case MRESULT: if (in.enter || in.ok || in.back || in.ch == ' ') scr = scr == QRESULT ? LANGMENU : MUSIC; break;
      case EAR_INT: updEarInt(in); break;
      case EAR_NOTE: updEarNote(in); break;
      case STAFF: updStaff(in); break;
      case RHYTHM: updRhythm(in); break;
      case VERBS: updVerbs(in); break;
      case PROFILE: updProfile(in); break;
    }
  }

  void autoAdvance() {
    if (scr == QUIZ && sess.phase == Session::FEEDBACK && sess.lastRight && now - fbAt > 700) nextQuestion();
  }

  bool global(const Input& in) {   // settings keys that work on menu screens
    if (in.ch == 'l') { set.ui ^= 1; dirty = true; return true; }
    if (in.ch == '-') { set.vol = (uint8_t)(set.vol > 40 ? set.vol - 25 : 15); beep(660, 40); dirty = true; return true; }
    if (in.ch == '=') { set.vol = (uint8_t)(set.vol < 230 ? set.vol + 25 : 255); beep(660, 40); dirty = true; return true; }
    if (in.ch == 'm') { set.sound = !set.sound; dirty = true; if (set.sound) beep(660, 40); return true; }
    return false;
  }
  int menuMove(const Input& in, int n) {
    if (in.up) sel = (sel + n - 1) % n;
    if (in.down) sel = (sel + 1) % n;
    if (in.ch >= '1' && in.ch < '1' + n) { sel = in.ch - '1'; return 1; }
    return in.enter || in.ok || in.ch == ' ' ? 1 : 0;
  }

  void updDate(const Input& in) {
    if (in.back) { dateSkipped = true; scr = HOME; sel = 0; return; }
    if (in.ch >= '0' && in.ch <= '9' && dateLen < 8) { dateBuf[dateLen++] = in.ch; dateBuf[dateLen] = 0; dateBad = false; }
    if (in.del && dateLen > 0) dateBuf[--dateLen] = 0;
    if (in.enter || in.ok) {
      int y = 0, m = 0, d = 0;
      if (dateLen == 8 && parseDate(dateBuf, y, m, d)) {
        today = dayNumber(y, m, d); dateKnown = true; dateChosen = true;
        setDateY = y; setDateM = m; setDateD = d; scr = HOME; sel = 0; dirty = true;
      } else dateBad = true;
    }
  }
  static bool parseDate(const char* s, int& y, int& m, int& d) {
    y = (s[0] - '0') * 1000 + (s[1] - '0') * 100 + (s[2] - '0') * 10 + (s[3] - '0');
    m = (s[4] - '0') * 10 + (s[5] - '0'); d = (s[6] - '0') * 10 + (s[7] - '0');
    static const int DM[12] = {31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return y >= 2024 && y <= 2099 && m >= 1 && m <= 12 && d >= 1 && d <= DM[m - 1];
  }

  void updHome(const Input& in) {
    if (global(in)) return;
    if (!menuMove(in, 4)) return;
    switch (sel) {
      case 0: scr = MUSIC; sel = 0; break;
      case 1: case 2: lang = sel - 1; scr = LANGMENU; sel = 0; break;
      case 3: scr = PROFILE; break;
    }
  }
  void updMusic(const Input& in) {
    if (global(in)) return;
    if (in.back) { scr = HOME; sel = 0; return; }
    if (!menuMove(in, 4)) return;
    switch (sel) {
      case 0: scr = EAR_INT; ei.startRun(rng); ei.playTo(seq, now); runXp = 0; break;
      case 1: scr = EAR_NOTE; en.startRun(rng); en.playTo(seq, now, true); runXp = 0; break;
      case 2: scr = STAFF; nr.startRun(rng); runXp = 0; break;
      case 3: scr = RHYTHM; rh.run.reset(); rh.starsSum = 0; rh.phase = Rhythm::IDLE; runXp = 0; break;
    }
  }
  void updLang(const Input& in) {
    int items = lang == 1 ? 3 : 2;
    if (global(in)) return;
    if (in.back) { scr = HOME; sel = lang + 1; return; }
    if (!menuMove(in, items)) return;
    if (sel == 2) { scr = VERBS; vq.tenseFilter = -1; vq.asked = vq.rightN = 0; verbXp = 0; vq.next(rng); return; }
    startSession(sel == 0 ? Q_CHOICE : Q_TYPE);
  }
  void startSession(int mode) {
    sess.begin(deck[lang], mode, today, rng, now);
    lastSessXp = 0; fbAt = now;
    if (sess.empty()) { resKind = 1; resXp = 0; resRight = resTotal = 0; resLevelUp = false; scr = QRESULT; return; }
    scr = QUIZ;
  }
  void syncXp() {
    int d = sess.xp - lastSessXp;
    if (d > 0) { lastSessXp = sess.xp; addXp(d); }
    dirty = true;
  }
  void nextQuestion() {
    sess.next(now);
    syncXp();
    fbAt = now;
    if (sess.phase == Session::DONE) {
      resKind = 0; resXp = sess.xp; resRight = sess.rightN; resTotal = sess.asked; resLevelUp = now - levelUpAt < 600000 && levelUpAt != 0;
      resLevelTo = levelOf(pf.xp);
      scr = QRESULT; dirty = true;
    }
  }
  void onGraded() {
    pf.answers++; if (sess.lastRight) pf.right++;
    deckDirty = true;
    if (sess.lastRight) good(); else bad();
    fbAt = now; syncXp();
  }
  void updQuiz(const Input& in) {
    if (in.back) { syncXp(); scr = LANGMENU; sel = sess.mode; dirty = true; return; }
    switch (sess.phase) {
      case Session::LEARN:
        if (in.enter || in.ok || in.ch == ' ') nextQuestion();
        break;
      case Session::FEEDBACK:
        if (in.enter || in.ok || in.ch == ' ' || in.ch) nextQuestion();
        break;
      case Session::ASK:
        if (sess.mode == Q_CHOICE) {
          if (in.ch >= '1' && in.ch <= '4') { sess.choose(in.ch - '1', now); onGraded(); }
        } else {
          if (in.del) sess.backspace();
          else if (in.enter || in.ok) { if (sess.submit(now)) onGraded(); else if (sess.phase == Session::FEEDBACK) onGraded(); }
          else if ((in.ch >= 'a' && in.ch <= 'z') || in.ch == ' ' || in.ch == '-') sess.typeChar(in.ch);
        }
        break;
      default: break;
    }
  }

  // ---- music runs ----
  void finishRun(int kind, int right, int total) {
    resKind = kind; resRight = right; resTotal = total; resXp = runXp;
    int idx = kind;   // 0 ear int, 1 ear note, 2 staff, 3 rhythm
    resLevelFrom = set.lvl[idx];
    int to = adjustLevel(set.lvl[idx], right, total);
    set.lvl[idx] = (uint8_t)to; resLevelTo = to;
    int score = right * 10 / (total ? total : 1);
    if (score > set.best[idx]) set.best[idx] = (uint8_t)score;
    applyLevels(); dirty = true; scr = MRESULT;
    resLevelUp = false;
  }
  void updEarInt(const Input& in) {
    if (in.back) { scr = MUSIC; sel = 0; seq.clear(); return; }
    if (in.ch == 'r') { ei.playTo(seq, now); return; }
    if (!ei.answered) {
      if (in.ch >= '1' && in.ch <= '4') {
        if (ei.answer(in.ch - '1')) { runXp += 4; addXp(4); good(); } else bad();
      }
    } else if (in.enter || in.ok || in.ch == ' ') {
      if (ei.run.done()) finishRun(0, ei.run.right, ei.run.asked);
      else { ei.next(rng); ei.playTo(seq, now); }
    }
  }
  void updEarNote(const Input& in) {
    if (in.back) { scr = MUSIC; sel = 1; seq.clear(); return; }
    if (in.ch == 'r') { en.playTo(seq, now, true); return; }
    if (!en.answered) {
      if (in.ch >= 'a' && in.ch <= 'g') {
        if (en.answer(in.ch)) { runXp += 4; addXp(4); good(); } else bad();
      }
    } else if (in.enter || in.ok || in.ch == ' ') {
      if (en.run.done()) finishRun(1, en.run.right, en.run.asked);
      else { en.next(rng); en.playTo(seq, now, true); }
    }
  }
  void updStaff(const Input& in) {
    if (in.back) { scr = MUSIC; sel = 2; return; }
    if (!nr.answered) {
      if (in.ch >= 'a' && in.ch <= 'g') {
        bool ok = nr.answer(in.ch);
        if (ok) { runXp += 3; addXp(3); }
        seq.clear(); seq.add((int)midiHz(whiteMidi(nr.d)), 500, 0); seq.start(now);
      }
    } else if (in.enter || in.ok || in.ch == ' ') {
      if (nr.run.done()) finishRun(2, nr.run.right, nr.run.asked);
      else nr.next(rng);
    }
  }
  void updRhythm(const Input& in) {
    if (in.back) { scr = MUSIC; sel = 3; rh.phase = Rhythm::IDLE; return; }
    if (rh.phase == Rhythm::IDLE) {
      if (in.enter || in.ok || in.ch == ' ') rh.start(now + 200, rng);
    } else if (rh.phase == Rhythm::PLAYING) {
      if (in.press) rh.tap(in.now);
    } else if (rh.phase == Rhythm::RESULT) {
      if (in.enter || in.ok || in.ch == ' ') {
        int xp = rh.stars * 4; runXp += xp; addXp(xp);
        if (rh.run.asked >= RHYTHM_RUN) finishRun(3, rh.run.right, rh.run.asked);
        else rh.phase = Rhythm::IDLE;
      }
    }
  }
  void updVerbs(const Input& in) {
    if (in.back) { if (verbXp) addXp(verbXp); verbXp = 0; scr = LANGMENU; sel = 2; return; }
    if (vq.shown) {
      if (in.enter || in.ok || in.ch == ' ') vq.next(rng);
      return;
    }
    if (in.ch >= '1' && in.ch <= '3') { vq.tenseFilter = in.ch - '1'; vq.next(rng); return; }
    if (in.ch == '0') { vq.tenseFilter = -1; vq.next(rng); return; }
    if (in.del) vq.backspace();
    else if (in.enter || in.ok) {
      if (vq.submit()) { verbXp += 6; addXp(6); good(); pf.answers++; pf.right++; }
      else if (vq.shown) { bad(); pf.answers++; }
      if (vq.rightN > set.verbsBest) { set.verbsBest = (uint8_t)(vq.rightN > 250 ? 250 : vq.rightN); }
      dirty = true;
    } else if (in.ch >= 'a' && in.ch <= 'z') vq.typeChar(in.ch);
  }
  void updProfile(const Input& in) {
    if (in.back) { scr = HOME; sel = 3; return; }
    if (global(in)) return;
    if (in.ch == 'd') { scr = DATE; dateLen = 0; dateBuf[0] = 0; dateBad = false; }
    if (in.ch == '-' || in.ch == '=') { /* volume handled by main */ }
  }

  // ---------------- drawing ----------------
  template <class G> void bar(G& g, const char* l, const char* r) const {
    g.fillRect(0, 0, 240, 13, cFG);
    drawText(g, 4, 3, l, 1, cBG, cFG);
    if (r && r[0]) drawRight(g, 236, 3, r, 1, cBG, cFG);
  }
  template <class G> void hints(G& g, const char* a, const char* b) const {
    if (a) drawText(g, 2, 118, a, 1, cDIM, cBG);
    if (b) drawText(g, 2, 126, b, 1, cDIM, cBG);
  }
  template <class G> void item(G& g, int i, int y, int h, bool on, const char* num, const char* label, const char* info, int size) const {
    uint16_t fg = on ? cBG : cFG, bg = on ? cOR : cBG;
    if (on) g.fillRect(4, y, 232, h, cOR); else g.drawRect(4, y, 232, h, cDIM);
    drawText(g, 9, y + (h - 8) / 2, num, 1, on ? cBG : cOR, bg);
    drawText(g, 22, y + (h - 8 * size) / 2, label, size, fg, bg);
    if (info && info[0]) drawRight(g, 231, y + (h - 8) / 2, info, 1, on ? cBG : cDIM, bg);
    (void)i;
  }
  template <class G> void xpBar(G& g, int y) const {
    g.drawRect(4, y, 232, 7, cDIM);
    int w = (int)(230 * pf.levelFrac()); if (w > 230) w = 230;
    if (w > 0) g.fillRect(5, y + 1, w, 5, cOR);
  }
  template <class G> void dots(G& g, int y, int done, int total) const {
    for (int i = 0; i < total; i++) {
      int x = 120 - total * 5 + i * 10;
      if (i < done) g.fillRect(x, y, 7, 3, cOR); else g.fillRect(x, y, 7, 1, cDIM);
    }
  }

  template <class G> void draw(G& g) const {
    g.fillSprite(cBG);
    switch (scr) {
      case DATE: drawDate(g); break;
      case HOME: drawHome(g); break;
      case MUSIC: drawMusic(g); break;
      case LANGMENU: drawLang(g); break;
      case QUIZ: drawQuiz(g); break;
      case QRESULT: drawResult(g, false); break;
      case MRESULT: drawResult(g, true); break;
      case EAR_INT: drawEarInt(g); break;
      case EAR_NOTE: drawEarNote(g); break;
      case STAFF: drawStaff(g); break;
      case RHYTHM: drawRhythm(g); break;
      case VERBS: drawVerbs(g); break;
      case PROFILE: drawProfile(g); break;
    }
    if (levelUpAt && now - levelUpAt < 2200 && scr != DATE) {
      char b[40]; snprintf(b, sizeof b, "%s %d!", T("новый уровень", "level up"), levelOf(pf.xp));
      g.fillRect(40, 54, 160, 26, cYL); g.drawRect(40, 54, 160, 26, cBG);
      drawCentered(g, 120, 62, b, 1, cBG, cYL);
      drawCentered(g, 120, 70, "+++", 1, cBG, cYL);
    }
  }

  template <class G> void drawDate(G& g) const {
    bar(g, T("дата", "date"), "");
    drawCentered(g, 120, 22, T("введи сегодняшнюю дату", "enter today's date"), 1, cFG, cBG);
    drawCentered(g, 120, 32, T("нужна для серии дней и повторов", "needed for day streaks and repeats"), 1, cDIM, cBG);
    char b[16] = "____-__-__";
    int k = 0;
    for (int i = 0; i < 10; i++) { if (i == 4 || i == 7) continue; if (k < dateLen) b[i] = dateBuf[k]; k++; }
    drawCentered(g, 120, 58, b, 2, cOR, cBG);
    drawCentered(g, 120, 82, T("ггггммдд, например 20261013", "yyyymmdd, e.g. 20261013"), 1, cDIM, cBG);
    if (dateBad) drawCentered(g, 120, 96, T("так не бывает, ещё раз", "not a valid date, again"), 1, cRD, cBG);
    hints(g, T("enter готово   del стереть", "enter ok   del erase"), T("` пропустить", "` skip"));
  }

  template <class G> void drawHome(G& g) const {
    char r[24]; snprintf(r, sizeof r, "%s %d", T("ур.", "lv"), levelOf(pf.xp));
    bar(g, T("учёба", "study"), r);
    char ie[24], is[24];
    int de = deck[0].countDue(today), ds = deck[1].countDue(today);
    snprintf(ie, sizeof ie, "%d %s", de, T("к повтору", "due"));
    snprintf(is, sizeof is, "%d %s", ds, T("к повтору", "due"));
    item(g, 0, 16, 19, sel == 0, "1", T("музыка", "music"), T("слух ритм ноты", "ear rhythm notes"), 2);
    item(g, 1, 36, 19, sel == 1, "2", T("английский", "english"), ie, 2);
    item(g, 2, 56, 19, sel == 2, "3", T("испанский", "spanish"), is, 2);
    item(g, 3, 76, 19, sel == 3, "4", T("профиль", "profile"), "", 2);
    char b[60];
    int st = pf.streakNow(today);
    snprintf(b, sizeof b, "%s %d/%d xp   %s %d", T("сегодня", "today"), pf.todayXp(today), DAY_GOAL_XP, T("серия", "streak"), st);
    drawText(g, 6, 98, b, 1, st ? cYL : cFG, cBG);
    xpBar(g, 108);
    hints(g, T("1-4 выбор  ;. вверх вниз  enter", "1-4 pick  ;. up down  enter"), T("l язык ru/en  m звук  -= громкость", "l language ru/en  m sound  -= volume"));
  }

  template <class G> void drawMusic(G& g) const {
    bar(g, T("музыка", "music"), "");
    const char* names[4] = {T("интервалы", "intervals"), T("слух: ноты", "note by ear"), T("чтение нот", "read staff"), T("ритм", "rhythm")};
    for (int i = 0; i < 4; i++) {
      char n[2] = {(char)('1' + i), 0}, inf[24];
      snprintf(inf, sizeof inf, "%s%d %s%d", T("ур.", "lv"), set.lvl[i], T("лучш.", "best"), set.best[i]);
      item(g, i, 16 + i * 24, 21, sel == i, n, names[i], inf, 2);
    }
    hints(g, T("1-4 выбор  ` назад", "1-4 pick  ` back"), T("слух: звук через динамик", "ear games use the speaker"));
  }

  template <class G> void drawLang(G& g) const {
    bar(g, lang == 0 ? T("английский", "english") : T("испанский", "spanish"), "");
    item(g, 0, 16, 21, sel == 0, "1", T("выбери перевод", "pick translation"), "", 1);
    item(g, 1, 40, 21, sel == 1, "2", T("напечатай перевод", "type translation"), "", 1);
    if (lang == 1) item(g, 2, 64, 21, sel == 2, "3", T("спряжения глаголов", "verb conjugation"), "", 1);
    const Deck& d = deck[lang];
    char b[64];
    snprintf(b, sizeof b, "%s %d/%d   %s %d   %s %d", T("видел", "seen"), d.countSeen(), d.n, T("знаю", "known"), d.countKnown(), T("повтор", "due"), d.countDue(today));
    drawText(g, 4, 92, b, 1, cFG, cBG);
    snprintf(b, sizeof b, "%s %d %s", T("новых слов в запасе", "new words left"), d.countNew(), "");
    drawText(g, 4, 102, b, 1, cDIM, cBG);
    hints(g, T("1-3 выбор  ` назад", "1-3 pick  ` back"), T("сессия: 10 вопросов, +5 новых слов", "a session: 10 questions, +5 new words"));
  }

  template <class G> void bigWord(G& g, int y, const char* s, uint16_t col) const {
    int w = textWidth(s, 2);
    if (w <= 230) drawCentered(g, 120, y, s, 2, col, cBG);
    else drawCentered(g, 120, y + 4, s, 1, col, cBG);
  }

  template <class G> void drawQuiz(G& g) const {
    char r[24]; snprintf(r, sizeof r, "%d/%d", sess.qi + 1 > sess.total() ? sess.total() : sess.qi + 1, sess.total());
    bar(g, lang == 0 ? T("английский", "english") : T("испанский", "spanish"), r);
    const Deck& d = deck[lang];
    if (sess.phase == Session::LEARN) {
      const WordPair& w = sess.word();
      drawCentered(g, 120, 18, T("новое слово", "new word"), 1, cGN, cBG);
      bigWord(g, 36, w.w, cOR);
      drawCentered(g, 120, 62, "=", 1, cDIM, cBG);
      int wr = textWidth(w.ru, 2);
      if (wr <= 230) drawCentered(g, 120, 76, w.ru, 2, cFG, cBG); else drawCentered(g, 120, 80, w.ru, 1, cFG, cBG);
      hints(g, T("запомни, потом он спросится", "remember it, you will be asked"), T("enter далее", "enter next"));
      return;
    }
    if (sess.phase == Session::DONE) return;
    const WordPair& w = sess.word();
    drawCentered(g, 120, 17, sess.toForeign ? T("как по-иностранному?", "how do you say it?") : T("что это значит?", "what does it mean?"), 1, cDIM, cBG);
    bigWord(g, 28, sess.toForeign ? w.ru : w.w, cOR);
    if (sess.mode == Q_CHOICE) {
      for (int i = 0; i < 4; i++) {
        const WordPair& o = d.w[sess.opt[i]];
        const char* t = sess.toForeign ? o.w : o.ru;
        bool fb = sess.phase == Session::FEEDBACK;
        bool isCorrect = i == sess.correct, isPicked = i == sess.picked;
        uint16_t bg = cBG, fg = cFG;
        if (fb && isCorrect) { bg = cGN; fg = cBG; }
        else if (fb && isPicked) { bg = cRD; fg = cBG; }
        int y = 52 + i * 15;
        if (bg != cBG) g.fillRect(4, y, 232, 13, bg); else g.drawRect(4, y, 232, 13, cDIM);
        char n[2] = {(char)('1' + i), 0};
        drawText(g, 9, y + 3, n, 1, fb && (isCorrect || isPicked) ? cBG : cOR, bg);
        drawText(g, 22, y + 3, t, 1, fg, bg);
      }
      hints(g, sess.phase == Session::ASK ? T("1-4 ответ", "1-4 answer") : (sess.lastRight ? T("верно", "right") : T("неверно: enter далее", "wrong: enter next")), T("` выйти (прогресс сохранён)", "` leave (progress is saved)"));
    } else {
      g.drawRect(10, 58, 220, 22, sess.phase == Session::ASK ? cOR : (sess.lastRight ? cGN : cRD));
      int len = sess.typedLen, off = len > 17 ? len - 17 : 0;
      char b[34]; snprintf(b, sizeof b, "%s", sess.typed + off);
      int x = drawText(g, 16, 62, b, 2, cFG, cBG);
      if (sess.phase == Session::ASK && ((now / 400) & 1) == 0) g.fillRect(x + 1, 62, 8, 14, cOR);
      if (sess.phase == Session::FEEDBACK) {
        if (sess.lastRight) drawCentered(g, 120, 90, T("верно!", "right!"), 2, cGN, cBG);
        else { drawCentered(g, 120, 86, T("правильно:", "correct:"), 1, cRD, cBG); bigWord(g, 98, w.w, cGN); }
      }
      hints(g, T("печатай без акцентов, enter ответ", "type without accents, enter to answer"), T("del стереть  ` выйти", "del erase  ` leave"));
    }
  }

  template <class G> void drawResult(G& g, bool music) const {
    bar(g, music ? T("музыка", "music") : T("итог", "result"), "");
    char b[64];
    if (!music && resKind == 1) {
      drawCentered(g, 120, 40, T("на сегодня всё!", "all done for now!"), 2, cGN, cBG);
      drawCentered(g, 120, 66, T("повторов нет, новые слова кончились", "nothing due and no new words left"), 1, cFG, cBG);
      hints(g, T("enter назад", "enter back"), nullptr);
      return;
    }
    snprintf(b, sizeof b, "%d / %d", resRight, resTotal);
    drawCentered(g, 120, 22, music ? T("результат", "score") : T("верно", "correct"), 1, cDIM, cBG);
    drawCentered(g, 120, 34, b, 2, cOR, cBG);
    snprintf(b, sizeof b, "+%d xp", resXp);
    drawCentered(g, 120, 58, b, 2, cGN, cBG);
    if (music) {
      if (resLevelTo > resLevelFrom) snprintf(b, sizeof b, "%s %d", T("уровень вырос до", "level up to"), resLevelTo);
      else if (resLevelTo < resLevelFrom) snprintf(b, sizeof b, "%s %d", T("уровень снижен до", "level down to"), resLevelTo);
      else snprintf(b, sizeof b, "%s %d", T("уровень", "level"), resLevelTo);
      drawCentered(g, 120, 84, b, 1, cFG, cBG);
    } else {
      snprintf(b, sizeof b, "%s %d   %s %d", T("уровень", "level"), levelOf(pf.xp), T("серия", "streak"), pf.streakNow(today));
      drawCentered(g, 120, 84, b, 1, cFG, cBG);
      xpBar(g, 98);
    }
    hints(g, T("enter далее", "enter next"), nullptr);
  }

  template <class G> void speakerIcon(G& g, int x, int y) const {
    bool on = seq.active;
    for (int i = 0; i < 5; i++) {
      int h = on ? 4 + (int)((now / 90 + i * 3) % 5) * 3 : 4;
      g.fillRect(x + i * 5, y + 16 - h, 3, h, on ? cOR : cDIM);
    }
  }
  template <class G> void drawEarInt(G& g) const {
    char r[24]; snprintf(r, sizeof r, "%s %d  %d/%d", T("ур.", "lv"), ei.level, ei.run.asked + (ei.answered ? 0 : 1) > RUN_LEN ? RUN_LEN : ei.run.asked + (ei.answered ? 0 : 1), RUN_LEN);
    bar(g, T("интервалы на слух", "intervals by ear"), r);
    drawText(g, 8, 18, ei.down ? T("какой интервал? (вниз)", "which interval? (down)") : T("какой интервал?", "which interval?"), 1, cDIM, cBG);
    speakerIcon(g, 200, 15);
    for (int i = 0; i < 4; i++) {
      int y = 31 + i * 19;
      bool fb = ei.answered, c = i == ei.correct, p = i == ei.picked;
      uint16_t bg = (fb && c) ? cGN : (fb && p) ? cRD : cBG, fg = bg == cBG ? cFG : cBG;
      if (bg != cBG) g.fillRect(4, y, 232, 18, bg); else g.drawRect(4, y, 232, 18, cDIM);
      char n[2] = {(char)('1' + i), 0};
      drawText(g, 9, y + 5, n, 1, bg == cBG ? cOR : cBG, bg);
      drawText(g, 22, y + 1, set.ui == 0 ? INTERVALS[ei.opt[i]].ru : INTERVALS[ei.opt[i]].en, 2, fg, bg);
    }
    hints(g, ei.answered ? T("enter далее", "enter next") : T("1-4 ответ   r повтор", "1-4 answer   r replay"), T("` выйти", "` leave"));
    dots(g, 109, ei.run.right, RUN_LEN);
  }

  template <class G> void drawEarNote(G& g) const {
    char r[24]; snprintf(r, sizeof r, "%s %d  %d/%d", T("ур.", "lv"), en.level, en.run.asked + (en.answered ? 0 : 1) > RUN_LEN ? RUN_LEN : en.run.asked + (en.answered ? 0 : 1), RUN_LEN);
    bar(g, T("нота на слух", "note by ear"), r);
    drawText(g, 8, 18, en.level >= 4 ? T("какая нота? (без подсказки)", "which note? (no reference)") : (en.level >= 3 ? T("какая нота? сначала звучит ля", "which note? A sounds first") : T("какая нота? сначала звучит до", "which note? C sounds first")), 1, cDIM, cBG);
    speakerIcon(g, 200, 28);
    static const char* const SOL[7] = {"до", "ре", "ми", "фа", "соль", "ля", "си"};
    static const char* const SOLE[7] = {"do", "re", "mi", "fa", "sol", "la", "ti"};
    static const char ORDER[7] = {'c', 'd', 'e', 'f', 'g', 'a', 'b'};
    for (int i = 0; i < 7; i++) {
      int x = 4 + i * 33;
      bool fb = en.answered, c = ORDER[i] == noteLetter(en.d), p = ORDER[i] == en.picked;
      uint16_t bg = (fb && c) ? cGN : (fb && p) ? cRD : cBG, fg = bg == cBG ? cFG : cBG;
      if (bg != cBG) g.fillRect(x, 54, 31, 40, bg); else g.drawRect(x, 54, 31, 40, cDIM);
      char l[2] = {ORDER[i], 0};
      drawCentered(g, x + 15, 60, l, 2, fg, bg);
      drawCentered(g, x + 15, 82, set.ui == 0 ? SOL[i] : SOLE[i], 1, bg == cBG ? cDIM : cBG, bg);
    }
    hints(g, en.answered ? T("enter далее", "enter next") : T("c d e f g a b ответ   r повтор", "c d e f g a b answer   r replay"), T("` выйти", "` leave"));
    dots(g, 105, en.run.right, RUN_LEN);
  }

  template <class G> void drawStaff(G& g) const {
    char r[24]; snprintf(r, sizeof r, "%s %d  %d/%d", T("ур.", "lv"), nr.level, nr.run.asked + (nr.answered ? 0 : 1) > RUN_LEN ? RUN_LEN : nr.run.asked + (nr.answered ? 0 : 1), RUN_LEN);
    bar(g, T("ноты на стане", "read the staff"), r);
    const int yb = 76, sp = 4;           // bottom line y, half-step in pixels
    for (int i = 0; i < 5; i++) g.fillRect(40, yb - i * 2 * sp, 160, 1, cFG);
    drawText(g, 46, yb - 7 * sp, nr.bass ? "F" : "G", 2, cOR, cBG);
    int s = nr.steps(), y = yb - s * sp, x = 130;
    for (int k = -2; k >= s; k -= 2) g.fillRect(x - 9, yb - k * sp, 19, 1, cFG);
    for (int k = 10; k <= s; k += 2) g.fillRect(x - 9, yb - k * sp, 19, 1, cFG);
    uint16_t nc = nr.answered ? (nr.lastRight ? cGN : cRD) : cFG;
    g.fillCircle(x, y, 4, nc);
    int stem = s >= 4 ? 1 : -1;
    g.fillRect(stem > 0 ? x - 4 : x + 4, stem > 0 ? y : y - 22, 1, 22, nc);
    if (nr.answered) {
      static const char* const SOL[7] = {"до", "ре", "ми", "фа", "соль", "ля", "си"};
      static const char* const SOLE[7] = {"do", "re", "mi", "fa", "sol", "la", "ti"};
      static const char ORDER[7] = {'c', 'd', 'e', 'f', 'g', 'a', 'b'};
      char c = noteLetter(nr.d); int k = 0; while (ORDER[k] != c) k++;
      char b[2] = {c, 0};
      drawCentered(g, 222, 38, b, 2, nr.lastRight ? cGN : cRD, cBG);
      drawCentered(g, 222, 58, set.ui == 0 ? SOL[k] : SOLE[k], 1, nr.lastRight ? cGN : cRD, cBG);
    }
    drawText(g, 2, 104, T("c до d ре e ми f фа g соль a ля b си", "c do d re e mi f fa g sol a la b ti"), 1, cDIM, cBG);
    hints(g, nr.answered ? T("enter далее", "enter next") : T("c d e f g a b ответ", "c d e f g a b answer"), T("` выйти", "` leave"));
    (void)stem;
  }

  template <class G> void drawRhythm(G& g) const {
    char r[24]; snprintf(r, sizeof r, "%s %d  %d/%d", T("ур.", "lv"), rh.level, rh.run.asked + (rh.phase == Rhythm::RESULT ? 0 : 1) > RHYTHM_RUN ? RHYTHM_RUN : rh.run.asked + (rh.phase == Rhythm::RESULT ? 0 : 1), RHYTHM_RUN);
    bar(g, T("ритм", "rhythm"), r);
    bool playing = rh.phase == Rhythm::PLAYING;
    uint32_t t = now;
    const char* st = T("enter - начать", "enter - start");
    bool showPattern = true;
    if (playing) {
      if (t < rh.demoStart()) st = T("раз, два, три, четыре...", "count in: 1 2 3 4");
      else if (t < rh.tapStart()) st = T("слушай ритм", "listen");
      else { st = T("повтори нажатиями!", "now tap it!"); showPattern = rh.level == 1; }
    } else if (rh.phase == Rhythm::RESULT) st = T("результат", "result");
    drawCentered(g, 120, 18, st, 1, playing && t >= rh.tapStart() ? cOR : cFG, cBG);
    for (int i = 0; i < Rhythm::SLOTS; i++) {
      int x = 24 + i * 27, y = 54;
      bool on = (rh.pattern >> i) & 1;
      if (rh.phase == Rhythm::IDLE) on = false;
      if (!showPattern && rh.phase == Rhythm::PLAYING) on = false;
      if (on) g.fillCircle(x, y, 7, cOR); else g.drawCircle(x, y, 7, cDIM);
      if ((i & 1) == 0) { char n[2] = {(char)('1' + i / 2), 0}; drawCentered(g, x, y + 14, n, 1, cDIM, cBG); }
    }
    if (playing && t >= rh.tapStart() - 100 && t <= rh.endAt()) {   // play head over the tap bar
      int px = 24 - 13 + (int)((int64_t)((int32_t)(t - rh.tapStart())) * (27 * 8) / (rh.beatMs * 4));
      if (px < 11) px = 11;
      if (px > 237) px = 237;
      g.fillRect(px, 38, 1, 32, cYL);
    }
    if (rh.phase != Rhythm::IDLE) {   // tap marks
      for (int k = 0; k < rh.nt; k++) {
        int px = 24 - 13 + (int)((int64_t)((int32_t)(rh.taps[k] - rh.tapStart())) * (27 * 8) / (rh.beatMs * 4));
        if (px >= 4 && px <= 236) g.fillRect(px, 78, 2, 8, cFG);
      }
    }
    if (rh.phase == Rhythm::RESULT) {
      for (int s2 = 0; s2 < 3; s2++) { if (s2 < rh.stars) g.fillCircle(100 + s2 * 20, 98, 6, cYL); else g.drawCircle(100 + s2 * 20, 98, 6, cDIM); }
      char b[48]; snprintf(b, sizeof b, "%d%%  %d/%d  %+d %s", (int)(rh.accuracy * 100 + 0.5f), rh.matched, rh.expected, rh.avgErr, T("мс", "ms"));
      drawCentered(g, 120, 108, b, 1, cFG, cBG);
    }
    hints(g, rh.phase == Rhythm::RESULT ? T("enter далее", "enter next") : T("любая клавиша = удар", "any key = a tap"), T("` выйти", "` leave"));
  }

  template <class G> void drawVerbs(G& g) const {
    char r[24]; snprintf(r, sizeof r, "%d/%d", vq.rightN, vq.asked);
    bar(g, T("спряжения", "conjugation"), r);
    static const char* const TN[3] = {"presente", "pretérito", "futuro"};
    const Verb& v = st::VERBS[vq.verb];
    char b[64];
    bigWord(g, 18, v.inf, cOR);
    drawCentered(g, 120, 36, v.ru, 1, cDIM, cBG);
    snprintf(b, sizeof b, "%s  -  %s", TN[vq.tense], PERSONS[vq.person]);
    drawCentered(g, 120, 48, b, 1, cFG, cBG);
    g.drawRect(10, 62, 220, 22, vq.shown ? (vq.lastRight ? cGN : cRD) : cOR);
    int len = vq.typedLen, off = len > 17 ? len - 17 : 0;
    int x = drawText(g, 16, 66, vq.typed + off, 2, cFG, cBG);
    if (!vq.shown && ((now / 400) & 1) == 0) g.fillRect(x + 1, 66, 8, 14, cOR);
    if (vq.shown) {
      if (vq.lastRight) drawCentered(g, 120, 94, vq.answer, 2, cGN, cBG);
      else { drawCentered(g, 120, 90, T("правильно:", "correct:"), 1, cRD, cBG); drawCentered(g, 120, 100, vq.answer, 2, cGN, cBG); }
    }
    hints(g, vq.shown ? T("enter далее", "enter next") : T("enter ответ  1 2 3 время  0 все", "enter answer  1 2 3 tense  0 all"), T("` выйти", "` leave"));
  }

  template <class G> void drawProfile(G& g) const {
    char r[24]; snprintf(r, sizeof r, "%s %d", T("ур.", "lv"), levelOf(pf.xp));
    bar(g, T("профиль", "profile"), r);
    char b[64];
    snprintf(b, sizeof b, "xp %u   %s %d", (unsigned)pf.xp, T("до следующего", "next in"), levelStart(levelOf(pf.xp) + 1) - (int)pf.xp);
    drawText(g, 6, 18, b, 1, cFG, cBG);
    xpBar(g, 28);
    int st = pf.streakNow(today);
    snprintf(b, sizeof b, "%s %d %s   %s %d", T("серия", "streak"), st, T("дн.", "d"), T("рекорд", "best"), pf.best);
    drawText(g, 6, 42, b, 1, st ? cYL : cFG, cBG);
    snprintf(b, sizeof b, "%s %d/%d xp", T("сегодня", "today"), pf.todayXp(today), DAY_GOAL_XP);
    drawText(g, 6, 52, b, 1, cFG, cBG);
    int pct = pf.answers ? (int)(100 * pf.right / pf.answers) : 0;
    snprintf(b, sizeof b, "%s %u (%d%%)", T("ответов", "answers"), (unsigned)pf.answers, pct);
    drawText(g, 6, 62, b, 1, cFG, cBG);
    snprintf(b, sizeof b, "%s %d/%d   %s %d/%d", T("англ. знаю", "en known"), deck[0].countKnown(), deck[0].n, T("исп.", "es"), deck[1].countKnown(), deck[1].n);
    drawText(g, 6, 72, b, 1, cFG, cBG);
    snprintf(b, sizeof b, "%s %d %d %d %d", T("музыка, ур.:", "music lv:"), set.lvl[0], set.lvl[1], set.lvl[2], set.lvl[3]);
    drawText(g, 6, 82, b, 1, cFG, cBG);
    snprintf(b, sizeof b, "%s %s   %s", T("дата:", "date:"), dateKnown ? T("есть", "set") : T("не задана", "not set"), set.sound ? T("звук вкл", "sound on") : T("звук выкл", "sound off"));
    drawText(g, 6, 92, b, 1, cDIM, cBG);
    hints(g, T("l язык   m звук   d дата", "l language   m sound   d date"), T("` назад", "` back"));
  }
};

}  // namespace st
