#include <unity.h>
#include <string>
#include <vector>
#include <set>
#include "app.h"
using namespace st;

void setUp() {}
void tearDown() {}

// ---------- text ----------
void test_utf8_decode_and_count() {
  const char* s = "aй я";   // a, Cyrillic short i, space, ya
  TEST_ASSERT_EQUAL(4, cpCount(s));
  const char* p = "é"; TEST_ASSERT_EQUAL_HEX32(0xE9, nextCp(p)); TEST_ASSERT_EQUAL(0, *p);
  TEST_ASSERT_EQUAL(12 * 5, textWidth("привет", 2) - 12 * 1);
}
void test_fold_and_same_answer() {
  TEST_ASSERT_TRUE(sameAnswer("manana", "mañana"));
  TEST_ASSERT_TRUE(sameAnswer("PAIS", "país"));
  TEST_ASSERT_TRUE(sameAnswer("libro", "el libro"));      // article may be skipped
  TEST_ASSERT_TRUE(sameAnswer("el libro", "el libro"));
  TEST_ASSERT_FALSE(sameAnswer("la libro", "el libro"));
  TEST_ASSERT_FALSE(sameAnswer("", "el"));
  TEST_ASSERT_FALSE(sameAnswer("el", "el libro"));
  TEST_ASSERT_TRUE(sameAnswer("  Hello ", "hello"));
  TEST_ASSERT_FALSE(sameAnswer("hell", "hello"));
  TEST_ASSERT_TRUE(sameAnswer("cafe", "café"));
  TEST_ASSERT_TRUE(sameAnswer("pinguino", "pingüino"));
}
void test_every_russian_letter_has_a_glyph() {
  for (uint32_t cp = 0x430; cp <= 0x44F; cp++) {
    uint32_t base = cp; Mark m; decompose(cp, base, m);
    bool ok = cyrLike(base) != 0;
    for (int i = 0; i < NCYR; i++) ok |= CYR[i].cp == base;
    TEST_ASSERT_TRUE_MESSAGE(ok, "missing glyph");
  }
  uint32_t b; Mark m;
  TEST_ASSERT_TRUE(decompose(0x451, b, m));
  for (int i = 0; i < NCYR; i++) for (int r = 0; r < 8; r++) TEST_ASSERT_EQUAL(5, (int)strlen(CYR[i].rows[r]));
}

// ---------- dates ----------
void test_day_numbers() {
  TEST_ASSERT_EQUAL(1, dayNumber(2020, 1, 1));
  TEST_ASSERT_EQUAL(2, dayNumber(2020, 1, 2));
  TEST_ASSERT_EQUAL(366, dayNumber(2020, 12, 31));
  TEST_ASSERT_EQUAL(367, dayNumber(2021, 1, 1));
  TEST_ASSERT_EQUAL(2, dayNumber(2024, 3, 1) - dayNumber(2024, 2, 28));
  TEST_ASSERT_EQUAL(1, dayNumber(2025, 3, 1) - dayNumber(2025, 2, 28));
  TEST_ASSERT_EQUAL(1, dayNumber(2026, 1, 1) - dayNumber(2025, 12, 31));
  TEST_ASSERT_EQUAL(2478, dayNumber(2026, 10, 13));   // 2478 days after 2020-01-01 (inclusive count)
}

// ---------- SRS ----------
void test_intervals_grow() {
  int prev = 0;
  for (int b = 1; b <= MAX_BOX; b++) { int iv = intervalDays(b, 6); TEST_ASSERT_TRUE(iv > prev); prev = iv; }
  TEST_ASSERT_EQUAL(1, intervalDays(1, 6));
  TEST_ASSERT_EQUAL(3, intervalDays(2, 6));
  TEST_ASSERT_TRUE(intervalDays(7, 0) < intervalDays(7, 6));    // low ease: shorter gaps
  TEST_ASSERT_TRUE(intervalDays(7, 6) <= 365);
}
void test_review_good_and_wrong() {
  Card c; int today = 100;
  review(c, true, false, today); TEST_ASSERT_EQUAL(1, c.box); TEST_ASSERT_EQUAL(1, dueDelta(c, today));
  review(c, true, true, today); TEST_ASSERT_EQUAL(2, c.box); TEST_ASSERT_EQUAL(6, c.ease); TEST_ASSERT_EQUAL(3, dueDelta(c, today));
  review(c, true, false, today); review(c, true, false, today);
  TEST_ASSERT_EQUAL(4, c.box);
  review(c, false, false, today); TEST_ASSERT_EQUAL(1, c.box); TEST_ASSERT_EQUAL(5, c.ease);   // lapse: back to box 1, ease down
  for (int i = 0; i < 20; i++) review(c, false, false, today);
  TEST_ASSERT_EQUAL(0, c.ease);
  for (int i = 0; i < 20; i++) review(c, true, false, today);
  TEST_ASSERT_EQUAL(MAX_BOX, c.box);
}
void test_due_delta_wraps() {
  Card c; c.box = 3;
  for (int today = 1; today < 3000; today += 37) {
    for (int delta : {-250, -30, -1, 0, 1, 5, 120, 365, 700}) {
      c.due = (uint16_t)((today + delta) & 1023);
      TEST_ASSERT_EQUAL(delta, dueDelta(c, today));
    }
  }
}
void test_pack_roundtrip() {
  for (int box = 0; box <= 7; box++) for (int ease = 0; ease <= 6; ease++) for (int due : {0, 1, 511, 1023}) {
    Card c; c.box = box; c.ease = ease; c.due = due;
    Card d = unpackCard(packCard(c));
    TEST_ASSERT_EQUAL(box, d.box); TEST_ASSERT_EQUAL(ease, d.ease); TEST_ASSERT_EQUAL(due, d.due);
  }
  Deck a; a.init(WORDS_EN, N_EN);
  a.c[5].box = 4; a.c[5].ease = 2; a.c[5].due = 77; a.c[N_EN - 1].box = 7;
  static uint16_t buf[MAX_CARDS]; a.pack(buf);
  Deck b; b.init(WORDS_EN, N_EN); b.unpack(buf);
  TEST_ASSERT_EQUAL(4, b.c[5].box); TEST_ASSERT_EQUAL(2, b.c[5].ease); TEST_ASSERT_EQUAL(77, b.c[5].due); TEST_ASSERT_EQUAL(7, b.c[N_EN - 1].box);
  TEST_ASSERT_EQUAL(0, b.c[6].box);
}
void test_level_and_streak() {
  TEST_ASSERT_EQUAL(1, levelOf(0)); TEST_ASSERT_EQUAL(1, levelOf(49)); TEST_ASSERT_EQUAL(2, levelOf(50));
  TEST_ASSERT_EQUAL(3, levelOf(150)); TEST_ASSERT_EQUAL(4, levelOf(300));
  Profile p;
  TEST_ASSERT_EQUAL(0, p.streakNow(10));
  p.addXp(10, 10); TEST_ASSERT_EQUAL(0, p.streak);                 // goal not reached yet
  p.addXp(10, 10); TEST_ASSERT_EQUAL(1, p.streak);                 // 20 xp: day counted
  p.addXp(30, 10); TEST_ASSERT_EQUAL(1, p.streak);                 // same day: no double count
  p.addXp(20, 11); TEST_ASSERT_EQUAL(2, p.streak);
  p.addXp(25, 12); TEST_ASSERT_EQUAL(3, p.streak); TEST_ASSERT_EQUAL(3, p.best);
  TEST_ASSERT_EQUAL(3, p.streakNow(12)); TEST_ASSERT_EQUAL(3, p.streakNow(13));   // still alive the day after
  TEST_ASSERT_EQUAL(0, p.streakNow(14));                                           // missed a day
  p.addXp(20, 15); TEST_ASSERT_EQUAL(1, p.streak); TEST_ASSERT_EQUAL(3, p.best);
  TEST_ASSERT_EQUAL(20, p.todayXp(15)); TEST_ASSERT_EQUAL(0, p.todayXp(16));
  Profile q; bool up = q.addXp(60, 1); TEST_ASSERT_TRUE(up);
  TEST_ASSERT_TRUE(q.levelFrac() >= 0 && q.levelFrac() < 1);
}

// ---------- word lists ----------
static bool validRu(const char* s) {
  const char* p = s;
  while (uint32_t cp = nextCp(p)) {
    bool ok = cp == ' ' || cp == ',' || cp == '.' || cp == '(' || cp == ')' || cp == '-' || cp == '/' || cp == 0xAB || cp == 0xBB || cp == '?' || cp == '!'
              || (cp >= 0x410 && cp <= 0x44F) || cp == 0x451 || cp == 0x401 || (cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z') || (cp >= '0' && cp <= '9');
    if (!ok) return false;
  }
  return true;
}
void test_word_lists() {
  TEST_ASSERT_TRUE(N_EN >= 1000); TEST_ASSERT_TRUE(N_ES >= 1000);
  TEST_ASSERT_TRUE(N_EN <= MAX_CARDS && N_ES <= MAX_CARDS);
  std::set<std::string> seen;
  for (int i = 0; i < N_EN; i++) {
    const WordPair& w = WORDS_EN[i];
    TEST_ASSERT_TRUE(strlen(w.w) > 0 && strlen(w.ru) > 0);
    for (const char* c = w.w; *c; c++) TEST_ASSERT_TRUE_MESSAGE((*c >= 'A' && *c <= 'Z') || (*c >= 'a' && *c <= 'z') || *c == ' ' || *c == '\'', w.w);
    TEST_ASSERT_TRUE_MESSAGE(validRu(w.ru), w.ru);
    std::string k = w.w; for (auto& ch : k) ch = (char)tolower(ch);
    TEST_ASSERT_TRUE_MESSAGE(seen.insert(k).second, w.w);
  }
  seen.clear();
  for (int i = 0; i < N_ES; i++) {
    const WordPair& w = WORDS_ES[i];
    TEST_ASSERT_TRUE(strlen(w.w) > 0 && strlen(w.ru) > 0);
    const char* p = w.w;
    while (uint32_t cp = nextCp(p)) {
      bool ok = (cp >= 'a' && cp <= 'z') || cp == ' ' || cp == 0xE1 || cp == 0xE9 || cp == 0xED || cp == 0xF3 || cp == 0xFA || cp == 0xFC || cp == 0xF1;
      TEST_ASSERT_TRUE_MESSAGE(ok, w.w);
    }
    TEST_ASSERT_TRUE_MESSAGE(validRu(w.ru), w.ru);
    TEST_ASSERT_TRUE_MESSAGE(seen.insert(w.w).second, w.w);
    TEST_ASSERT_TRUE_MESSAGE(strlen(w.w) < 30 && cpCount(w.ru) <= 36, w.w);
  }
  // every glyph used in the lists can be drawn
  for (int i = 0; i < N_EN; i++) { const char* p = WORDS_EN[i].ru; while (uint32_t cp = nextCp(p)) if (cp > 127) { uint32_t b = lowerCp(cp); Mark m; decompose(b, b, m); bool ok = b < 128 || cyrLike(b) != 0; for (int k = 0; k < NCYR; k++) ok |= CYR[k].cp == b; TEST_ASSERT_TRUE_MESSAGE(ok, WORDS_EN[i].ru); } }
  for (int i = 0; i < N_ES; i++) { const char* p = WORDS_ES[i].ru; while (uint32_t cp = nextCp(p)) if (cp > 127) { uint32_t b = lowerCp(cp); Mark m; decompose(b, b, m); bool ok = b < 128 || cyrLike(b) != 0; for (int k = 0; k < NCYR; k++) ok |= CYR[k].cp == b; TEST_ASSERT_TRUE_MESSAGE(ok, WORDS_ES[i].ru); } }
}

// ---------- sessions ----------
static void answerRight(Session& s, uint32_t now) {
  if (s.mode == Q_CHOICE) s.choose(s.correct, now);
  else { s.typedLen = 0; for (const char* c = s.word().w; *c; c++) { char ch = *c; if (ch >= 'A' && ch <= 'Z') ch += 32; if (ch == ' ' || (ch >= 'a' && ch <= 'z')) s.typeChar(ch); }
         s.submit(now); }
}
void test_session_first_day_flow() {
  Deck d; d.init(WORDS_EN, N_EN); Rng r; r.seed(7); Session s;
  s.begin(d, Q_CHOICE, 100, r, 0);
  TEST_ASSERT_EQUAL(5 + 5, s.total());              // 5 learn steps + 5 questions
  for (int i = 0; i < 5; i++) { TEST_ASSERT_EQUAL(Session::LEARN, s.phase); s.next(0); }
  int asked = 0;
  while (s.phase == Session::ASK) {
    // 4 distinct options, the correct one among them
    std::set<std::string> o;
    for (int i = 0; i < 4; i++) o.insert(s.toForeign ? d.w[s.opt[i]].w : d.w[s.opt[i]].ru);
    TEST_ASSERT_EQUAL(4, (int)o.size());
    TEST_ASSERT_EQUAL(s.cardIdx(), s.opt[s.correct]);
    answerRight(s, 1000); TEST_ASSERT_TRUE(s.lastRight);
    s.next(1000); asked++;
  }
  TEST_ASSERT_EQUAL(5, asked); TEST_ASSERT_EQUAL(Session::DONE, s.phase);
  TEST_ASSERT_EQUAL(5, d.countSeen()); TEST_ASSERT_EQUAL(5, s.rightN);
  TEST_ASSERT_EQUAL(1, d.c[0].box); TEST_ASSERT_EQUAL(101, 100 + dueDelta(d.c[0], 100));
  TEST_ASSERT_TRUE(s.xp >= 5 * 4 + 5 * 2);
}
void test_due_card_wrong_goes_back() {
  Deck d; d.init(WORDS_ES, N_ES); Rng r; r.seed(11); Session s;
  for (int i = 0; i < d.n; i++) { d.c[i].box = 3; d.c[i].due = (uint16_t)(130); }   // due in 30 days
  d.c[10].box = 4; d.c[10].due = 99;
  s.begin(d, Q_CHOICE, 100, r, 0);
  TEST_ASSERT_EQUAL(1, s.total());
  TEST_ASSERT_EQUAL(10, s.cardIdx());
  int wrong = (s.correct + 1) % 4;
  s.choose(wrong, 100);
  TEST_ASSERT_FALSE(s.lastRight);
  TEST_ASSERT_EQUAL(1, d.c[10].box);
  TEST_ASSERT_EQUAL(2, s.total());                   // queued once more
  s.next(100);
  TEST_ASSERT_EQUAL(Session::ASK, s.phase); TEST_ASSERT_EQUAL(10, s.cardIdx());
  s.choose(s.correct, 100);
  TEST_ASSERT_EQUAL(1, d.c[10].box);                 // the retry does not change the schedule
  s.next(100);
  TEST_ASSERT_EQUAL(Session::DONE, s.phase);
}
void test_typing_mode() {
  Deck d; d.init(WORDS_ES, N_ES); Rng r; r.seed(5); Session s;
  s.begin(d, Q_TYPE, 100, r, 0);
  for (int i = 0; i < 5; i++) s.next(0);
  TEST_ASSERT_EQUAL(Session::ASK, s.phase);
  TEST_ASSERT_TRUE(s.toForeign);
  TEST_ASSERT_FALSE(s.submit(0));                    // empty answer does nothing
  s.typeChar('z'); s.typeChar('z'); s.backspace(); s.backspace();
  TEST_ASSERT_EQUAL(0, s.typedLen);
  answerRight(s, 5000); TEST_ASSERT_TRUE(s.lastRight);
  s.next(5000);
  s.typeChar('q'); s.typeChar('q'); s.typeChar('q'); s.submit(0);
  TEST_ASSERT_FALSE(s.lastRight);
}
void test_nothing_to_do_session() {
  Deck d; d.init(WORDS_EN, 3); Rng r; r.seed(1); Session s;
  for (int i = 0; i < 3; i++) { d.c[i].box = 2; d.c[i].due = 500; }
  s.begin(d, Q_CHOICE, 100, r, 0);
  TEST_ASSERT_TRUE(s.empty()); TEST_ASSERT_EQUAL(Session::DONE, s.phase);
}
void test_bot_learns_the_whole_list_over_days() {
  Deck d; d.init(WORDS_EN, N_EN); Rng r; r.seed(99); Session s;
  int day = 200, newest = 0;
  for (int dayNo = 0; dayNo < 60; dayNo++, day++) {
    for (int sessions = 0; sessions < 6; sessions++) {
      s.begin(d, dayNo % 2 ? Q_TYPE : Q_CHOICE, day, r, 0);
      if (s.empty()) break;
      int guard = 0;
      while (s.phase != Session::DONE && guard++ < 200) {
        if (s.phase == Session::LEARN) { s.next(0); continue; }
        if (s.phase == Session::ASK) answerRight(s, 9999);
        s.next(0);
      }
    }
    newest = d.countSeen();
  }
  TEST_ASSERT_TRUE(newest > 100);
  TEST_ASSERT_TRUE(d.countKnown() > 0);
  // a card seen on day 1 must come back with growing gaps
  TEST_ASSERT_TRUE(d.c[0].box >= 4);
}

// ---------- Spanish verbs ----------
static std::string conj(const char* inf, int tense, int person) {
  for (int i = 0; i < N_VERBS; i++) if (!strcmp(VERBS[i].inf, inf)) { char b[40]; conjugate(VERBS[i], tense, person, b, sizeof b); return b; }
  return "NOVERB";
}
void test_conjugation_regular() {
  TEST_ASSERT_EQUAL_STRING("hablo", conj("hablar", T_PRES, 0).c_str());
  TEST_ASSERT_EQUAL_STRING("hablas", conj("hablar", T_PRES, 1).c_str());
  TEST_ASSERT_EQUAL_STRING("hablamos", conj("hablar", T_PRES, 3).c_str());
  TEST_ASSERT_EQUAL_STRING("habláis", conj("hablar", T_PRES, 4).c_str());
  TEST_ASSERT_EQUAL_STRING("hablan", conj("hablar", T_PRES, 5).c_str());
  TEST_ASSERT_EQUAL_STRING("como", conj("comer", T_PRES, 0).c_str());
  TEST_ASSERT_EQUAL_STRING("comemos", conj("comer", T_PRES, 3).c_str());
  TEST_ASSERT_EQUAL_STRING("viven", conj("vivir", T_PRES, 5).c_str());
  TEST_ASSERT_EQUAL_STRING("vivimos", conj("vivir", T_PRES, 3).c_str());
  TEST_ASSERT_EQUAL_STRING("viv\xC3\xAds", conj("vivir", T_PRES, 4).c_str());
  TEST_ASSERT_EQUAL_STRING("habl\xC3\xA9", conj("hablar", T_PRET, 0).c_str());
  TEST_ASSERT_EQUAL_STRING("hablaron", conj("hablar", T_PRET, 5).c_str());
  TEST_ASSERT_EQUAL_STRING("comieron", conj("comer", T_PRET, 5).c_str());
  TEST_ASSERT_EQUAL_STRING("viviste", conj("vivir", T_PRET, 1).c_str());
  TEST_ASSERT_EQUAL_STRING("hablar\xC3\xA9", conj("hablar", T_FUT, 0).c_str());
  TEST_ASSERT_EQUAL_STRING("comer\xC3\xA1s", conj("comer", T_FUT, 1).c_str());
  TEST_ASSERT_EQUAL_STRING("viviremos", conj("vivir", T_FUT, 3).c_str());
}
void test_conjugation_irregular() {
  TEST_ASSERT_EQUAL_STRING("soy", conj("ser", T_PRES, 0).c_str());
  TEST_ASSERT_EQUAL_STRING("fueron", conj("ir", T_PRET, 5).c_str());
  TEST_ASSERT_EQUAL_STRING("fueron", conj("ser", T_PRET, 5).c_str());
  TEST_ASSERT_EQUAL_STRING("tuvimos", conj("tener", T_PRET, 3).c_str());
  TEST_ASSERT_EQUAL_STRING("tendremos", conj("tener", T_FUT, 3).c_str());
  TEST_ASSERT_EQUAL_STRING("har\xC3\xA1", conj("hacer", T_FUT, 2).c_str());
  TEST_ASSERT_EQUAL_STRING("dir\xC3\xA1n", conj("decir", T_FUT, 5).c_str());
  TEST_ASSERT_EQUAL_STRING("pudo", conj("poder", T_PRET, 2).c_str());
  TEST_ASSERT_EQUAL_STRING("puedo", conj("poder", T_PRES, 0).c_str());
  TEST_ASSERT_EQUAL_STRING("pienso", conj("pensar", T_PRES, 0).c_str());
  TEST_ASSERT_EQUAL_STRING("pensamos", conj("pensar", T_PRES, 3).c_str());
  TEST_ASSERT_EQUAL_STRING("pens\xC3\xA9", conj("pensar", T_PRET, 0).c_str());
  TEST_ASSERT_EQUAL_STRING("llegu\xC3\xA9", conj("llegar", T_PRET, 0).c_str());
  TEST_ASSERT_EQUAL_STRING("busqu\xC3\xA9", conj("buscar", T_PRET, 0).c_str());
  TEST_ASSERT_EQUAL_STRING("siguieron", conj("seguir", T_PRET, 5).c_str());
  TEST_ASSERT_EQUAL_STRING("durmi\xC3\xB3", conj("dormir", T_PRET, 2).c_str());
  TEST_ASSERT_EQUAL_STRING("leyeron", conj("leer", T_PRET, 5).c_str());
  TEST_ASSERT_EQUAL_STRING("oiremos", conj("o\xC3\xADr", T_FUT, 3).c_str());
  TEST_ASSERT_EQUAL_STRING("vendr\xC3\xA1s", conj("venir", T_FUT, 1).c_str());
  TEST_ASSERT_EQUAL_STRING("conozco", conj("conocer", T_PRES, 0).c_str());
  TEST_ASSERT_EQUAL_STRING("jugu\xC3\xA9", conj("jugar", T_PRET, 0).c_str());
  TEST_ASSERT_EQUAL_STRING("juegan", conj("jugar", T_PRES, 5).c_str());
}
void test_every_verb_form_exists() {
  TEST_ASSERT_TRUE(N_VERBS >= 50);
  std::set<std::string> infs;
  for (int i = 0; i < N_VERBS; i++) {
    TEST_ASSERT_TRUE_MESSAGE(infs.insert(VERBS[i].inf).second, VERBS[i].inf);
    for (int t = 0; t < 3; t++) for (int p = 0; p < 6; p++) {
      char b[40]; conjugate(VERBS[i], t, p, b, sizeof b);
      TEST_ASSERT_TRUE_MESSAGE(strlen(b) >= 2, VERBS[i].inf);
    }
    // explicit lists have exactly six forms
    for (const char* l : {VERBS[i].pres, VERBS[i].pret}) if (l) { int sp = 0; for (const char* c = l; *c; c++) sp += *c == ' '; TEST_ASSERT_EQUAL_MESSAGE(5, sp, VERBS[i].inf); }
  }
}
void test_verb_quiz() {
  VerbQuiz q; Rng r; r.seed(4);
  q.tenseFilter = T_FUT; q.next(r);
  TEST_ASSERT_EQUAL(T_FUT, q.tense);
  for (const char* c = q.answer; *c; c++) { (void)c; }
  // type the answer without accents
  char fold[48]; foldStr(q.answer, fold, sizeof fold);
  for (const char* c = fold; *c; c++) q.typeChar(*c);
  TEST_ASSERT_TRUE(q.submit());
  TEST_ASSERT_EQUAL(1, q.rightN); TEST_ASSERT_TRUE(q.shown);
  q.next(r); q.typeChar('x'); TEST_ASSERT_FALSE(q.submit()); TEST_ASSERT_EQUAL(2, q.asked);
}

// ---------- music ----------
void test_pitch_and_notes() {
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 440.0f, midiHz(69));
  TEST_ASSERT_FLOAT_WITHIN(0.05f, 261.63f, midiHz(60));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 880.0f, midiHz(81));
  TEST_ASSERT_EQUAL(60, whiteMidi(0)); TEST_ASSERT_EQUAL(62, whiteMidi(1)); TEST_ASSERT_EQUAL(71, whiteMidi(6));
  TEST_ASSERT_EQUAL(72, whiteMidi(7)); TEST_ASSERT_EQUAL(59, whiteMidi(-1)); TEST_ASSERT_EQUAL(53, whiteMidi(-4)); TEST_ASSERT_EQUAL(48, whiteMidi(-7));
  TEST_ASSERT_EQUAL('c', noteLetter(0)); TEST_ASSERT_EQUAL('b', noteLetter(-1)); TEST_ASSERT_EQUAL('a', noteLetter(12));
  // treble clef: bottom line E4, bass clef: bottom line G2
  TEST_ASSERT_EQUAL('e', noteLetter(2)); TEST_ASSERT_EQUAL(64, whiteMidi(2));
  TEST_ASSERT_EQUAL('g', noteLetter(-10)); TEST_ASSERT_EQUAL(43, whiteMidi(-10));
}
void test_tone_seq_timing() {
  ToneSeq s; s.add(440, 100, 50); s.add(880, 200, 0);
  s.start(1000);
  int hz = 0, ms = 0;
  TEST_ASSERT_TRUE(s.poll(1000, hz, ms)); TEST_ASSERT_EQUAL(440, hz); TEST_ASSERT_EQUAL(100, ms);
  TEST_ASSERT_FALSE(s.poll(1100, hz, ms));
  TEST_ASSERT_TRUE(s.poll(1150, hz, ms)); TEST_ASSERT_EQUAL(880, hz);
  TEST_ASSERT_FALSE(s.active);
  TEST_ASSERT_FALSE(s.poll(5000, hz, ms));
  TEST_ASSERT_EQUAL(350, s.totalMs());
}
void test_ear_interval() {
  Rng r; r.seed(21);
  for (int level = 1; level <= 4; level++) {
    EarInterval e; e.level = level;
    int pool[12]; int n = intervalPool(level, pool);
    TEST_ASSERT_EQUAL(level == 1 ? 4 : level == 2 ? 6 : level == 3 ? 10 : 12, n);
    e.startRun(r);
    for (int q = 0; q < 200; q++) {
      e.next(r);
      std::set<int> o; for (int i = 0; i < 4; i++) o.insert(e.opt[i]);
      TEST_ASSERT_EQUAL(4, (int)o.size());
      TEST_ASSERT_EQUAL(e.idx, e.opt[e.correct]);
      for (int i = 0; i < 4; i++) { bool in = false; for (int k = 0; k < n; k++) in |= pool[k] == e.opt[i]; TEST_ASSERT_TRUE(in); }
      if (level < 4) TEST_ASSERT_FALSE(e.down);
      ToneSeq s; e.playTo(s, 0);
      int hz1, ms1, hz2, ms2;
      TEST_ASSERT_TRUE(s.poll(0, hz1, ms1)); TEST_ASSERT_TRUE(s.poll(10000, hz2, ms2));
      float ratio = (float)hz2 / (float)hz1; float want = powf(2.0f, (e.down ? -1 : 1) * INTERVALS[e.idx].semis / 12.0f);
      TEST_ASSERT_FLOAT_WITHIN(0.01f, want, ratio);
    }
  }
}
void test_ear_interval_scoring_and_levels() {
  Rng r; r.seed(5); EarInterval e; e.startRun(r);
  for (int i = 0; i < RUN_LEN; i++) { TEST_ASSERT_FALSE(e.run.done()); TEST_ASSERT_TRUE(e.answer(e.correct)); TEST_ASSERT_FALSE(e.answer(0)); e.next(r); }
  TEST_ASSERT_TRUE(e.run.done()); TEST_ASSERT_EQUAL(RUN_LEN, e.run.right);
  TEST_ASSERT_EQUAL(2, adjustLevel(1, 8, 10)); TEST_ASSERT_EQUAL(4, adjustLevel(4, 10, 10));
  TEST_ASSERT_EQUAL(1, adjustLevel(2, 4, 10)); TEST_ASSERT_EQUAL(1, adjustLevel(1, 0, 10)); TEST_ASSERT_EQUAL(2, adjustLevel(2, 6, 10));
}
void test_ear_note_and_staff() {
  Rng r; r.seed(8);
  for (int level = 1; level <= 4; level++) {
    EarNote e; e.level = level; e.startRun(r);
    for (int q = 0; q < 100; q++) {
      e.next(r);
      TEST_ASSERT_TRUE(e.d >= -5 && e.d <= 11);
      if (level == 1) TEST_ASSERT_TRUE(e.d >= 0 && e.d <= 6);
      char right = noteLetter(e.d);
      TEST_ASSERT_FALSE(e.answer('h'));
      TEST_ASSERT_TRUE(e.answer(right));
    }
    NoteRead nr; nr.level = level; nr.startRun(r);
    int minS = 99, maxS = -99; bool sawBass = false;
    for (int q = 0; q < 400; q++) {
      nr.next(r);
      int s = nr.steps(); if (s < minS) minS = s; if (s > maxS) maxS = s; sawBass |= nr.bass;
      TEST_ASSERT_TRUE(s >= -3 && s <= 10);
      TEST_ASSERT_TRUE(nr.answer(noteLetter(nr.d)));
    }
    if (level == 1) { TEST_ASSERT_EQUAL(0, minS); TEST_ASSERT_EQUAL(8, maxS); TEST_ASSERT_FALSE(sawBass); }
    if (level == 2) { TEST_ASSERT_EQUAL(-3, minS); TEST_ASSERT_EQUAL(10, maxS); TEST_ASSERT_FALSE(sawBass); }
    if (level >= 3) TEST_ASSERT_TRUE(sawBass);
  }
}
static Rhythm startedRhythm(int level, uint32_t t, Rng& r) { Rhythm h; h.level = level; h.start(t, r); return h; }
void test_rhythm_patterns_and_events() {
  Rng r; r.seed(13);
  for (int level = 1; level <= 4; level++) {
    for (int k = 0; k < 100; k++) {
      Rhythm h = startedRhythm(level, 0, r);
      int c = 0; for (int i = 0; i < 8; i++) c += (h.pattern >> i) & 1;
      TEST_ASSERT_TRUE(c >= 2 && c <= 6);
      if (level == 1) TEST_ASSERT_EQUAL(0, h.pattern & 0xAA);           // quarters only
      TEST_ASSERT_EQUAL(4 + c + 4, h.ne);
      for (int i = 1; i < h.ne; i++) TEST_ASSERT_TRUE(h.ev[i - 1].at <= h.ev[i].at);
    }
  }
  Rhythm h = startedRhythm(2, 1000, r);
  int hz, ms, n = 0; uint32_t t = 1000;
  for (; t < h.endAt() + 100; t += 5) while (h.poll(t, hz, ms)) n++;
  TEST_ASSERT_EQUAL(h.ne, n);
}
void test_rhythm_scoring() {
  Rng r; r.seed(2);
  Rhythm h = startedRhythm(2, 0, r);
  // perfect taps
  for (int i = 0; i < 8; i++) if ((h.pattern >> i) & 1) h.tap(h.slotTime(h.tapStart(), i));
  h.score();
  TEST_ASSERT_EQUAL(3, h.stars); TEST_ASSERT_EQUAL(h.expected, h.matched); TEST_ASSERT_EQUAL(0, h.extras); TEST_ASSERT_EQUAL(0, h.avgErr);
  // within the window but late by 100 ms
  Rhythm a = startedRhythm(2, 0, r);
  for (int i = 0; i < 8; i++) if ((a.pattern >> i) & 1) a.tap(a.slotTime(a.tapStart(), i) + 100);
  a.score(); TEST_ASSERT_EQUAL(3, a.stars); TEST_ASSERT_EQUAL(100, a.avgErr);
  // outside the window
  Rhythm b = startedRhythm(4, 0, r);
  for (int i = 0; i < 8; i++) if ((b.pattern >> i) & 1) b.tap(b.slotTime(b.tapStart(), i) + 140);
  b.score(); TEST_ASSERT_EQUAL(0, b.matched); TEST_ASSERT_EQUAL(0, b.stars);
  // no taps
  Rhythm c = startedRhythm(1, 0, r); c.score(); TEST_ASSERT_EQUAL(0, c.stars);
  // spamming the key is punished
  Rhythm d = startedRhythm(2, 0, r);
  for (int i = 0; i < 8; i++) if ((d.pattern >> i) & 1) d.tap(d.slotTime(d.tapStart(), i));
  for (int i = 0; i < 12; i++) d.tap(d.tapStart() + 40 + i * 150);
  d.score(); TEST_ASSERT_TRUE(d.extras > 0); TEST_ASSERT_TRUE(d.stars < 3);
  // taps outside the allowed time are ignored
  Rhythm e = startedRhythm(2, 5000, r);
  TEST_ASSERT_FALSE(e.tap(5000)); TEST_ASSERT_FALSE(e.tap(e.tapStart() - e.beatMs)); TEST_ASSERT_TRUE(e.tap(e.tapStart())); TEST_ASSERT_FALSE(e.tap(e.endAt() + 1));
  TEST_ASSERT_TRUE(e.finished(e.endAt()));
  TEST_ASSERT_EQUAL(750, e.beatMs);           // level 2 = 80 bpm
}

// ---------- the app ----------
struct Rec {
  int cmds = 0, texts = 0, bad = 0; int size = 1; std::string lastBad;
  void chk(int x, int y, int w, int h) { cmds++; if (x < 0 || y < 0 || x + w > 240 || y + h > 135) { bad++; char b[64]; snprintf(b, sizeof b, "%d,%d,%d,%d", x, y, w, h); lastBad = b; } }
  void fillSprite(uint16_t) {}
  void fillRect(int x, int y, int w, int h, uint16_t) { chk(x, y, w, h); }
  void drawRect(int x, int y, int w, int h, uint16_t) { chk(x, y, w, h); }
  void fillCircle(int x, int y, int r, uint16_t) { chk(x - r, y - r, 2 * r + 1, 2 * r + 1); }
  void drawCircle(int x, int y, int r, uint16_t) { chk(x - r, y - r, 2 * r + 1, 2 * r + 1); }
  void setTextSize(int s) { size = s; }
  void setTextColor(uint16_t, uint16_t) {}
  void setCursor(int x, int y) { chk(x, y, 6 * size, 8 * size); }
  void print(const char*) { texts++; }
};
static Input key(char c, uint32_t now) { Input i; i.ch = c; i.now = now; i.press = true; return i; }
static Input enterKey(uint32_t now) { Input i; i.enter = true; i.press = true; i.now = now; return i; }
static Input dir(char which, uint32_t now) { Input i; i.now = now; i.press = true; if (which == 'u') i.up = true; if (which == 'd') i.down = true; if (which == 'b') i.back = true; return i; }

static void initApp(App& a, int day = 300) { setPalette([](int r, int g, int b) { return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)); }); a.begin(77, day, true); }
static void drawCheck(App& a, const char* what) {
  Rec g; a.draw(g);
  TEST_ASSERT_TRUE_MESSAGE(g.cmds > 5, what);
  TEST_ASSERT_TRUE_MESSAGE(g.texts > 3, what);
  TEST_ASSERT_EQUAL_MESSAGE(0, g.bad, (std::string(what) + " out of screen: " + g.lastBad).c_str());
}
void test_app_flow_english_choice() {
  App a; initApp(a);
  uint32_t t = 1000;
  drawCheck(a, "home");
  a.update(key('2', t));                                       // English
  TEST_ASSERT_EQUAL(App::LANGMENU, a.scr); drawCheck(a, "lang menu");
  a.update(key('1', t += 50));                                 // pick translation
  TEST_ASSERT_EQUAL(App::QUIZ, a.scr);
  drawCheck(a, "learn");
  for (int i = 0; i < 5; i++) { TEST_ASSERT_EQUAL(Session::LEARN, a.sess.phase); a.update(enterKey(t += 50)); }
  int guard = 0;
  while (a.scr == App::QUIZ && guard++ < 30) {
    drawCheck(a, "ask");
    a.update(key('1' + a.sess.correct, t += 800));
    drawCheck(a, "feedback");
    a.update(enterKey(t += 50));
  }
  TEST_ASSERT_EQUAL(App::QRESULT, a.scr); drawCheck(a, "result");
  TEST_ASSERT_TRUE(a.pf.xp >= 30);
  TEST_ASSERT_TRUE(a.dirty && a.deckDirty);
  TEST_ASSERT_EQUAL(1, a.pf.streak);                            // 20 xp reached today
  a.update(enterKey(t += 50)); TEST_ASSERT_EQUAL(App::LANGMENU, a.scr);
  a.update(dir('b', t += 50)); TEST_ASSERT_EQUAL(App::HOME, a.scr);
}
void test_app_flow_spanish_typing_and_verbs() {
  App a; initApp(a);
  uint32_t t = 1000;
  a.update(key('3', t)); TEST_ASSERT_EQUAL(1, a.lang);
  a.update(key('2', t += 50)); TEST_ASSERT_EQUAL(App::QUIZ, a.scr);
  for (int i = 0; i < 5; i++) a.update(enterKey(t += 50));
  TEST_ASSERT_EQUAL(Session::ASK, a.sess.phase);
  drawCheck(a, "type ask");
  const char* w = a.sess.word().w;
  for (const char* c = w; *c; c++) { char ch = *c; if (ch == ' ' || (ch >= 'a' && ch <= 'z')) a.update(key(ch, t += 30)); }
  a.update(enterKey(t += 30));
  TEST_ASSERT_TRUE(a.sess.lastRight);
  drawCheck(a, "type feedback");
  a.update(dir('b', t += 50)); TEST_ASSERT_EQUAL(App::LANGMENU, a.scr);
  a.update(key('3', t += 50)); TEST_ASSERT_EQUAL(App::VERBS, a.scr);
  drawCheck(a, "verbs");
  char fold[48]; foldStr(a.vq.answer, fold, sizeof fold);
  for (const char* c = fold; *c; c++) a.update(key(*c, t += 30));
  a.update(enterKey(t += 30));
  TEST_ASSERT_EQUAL(1, a.vq.rightN); drawCheck(a, "verbs fb");
  a.update(enterKey(t += 30)); TEST_ASSERT_FALSE(a.vq.shown);
  uint32_t before = a.pf.xp;
  a.update(dir('b', t += 30)); TEST_ASSERT_EQUAL(App::LANGMENU, a.scr); TEST_ASSERT_TRUE(a.pf.xp >= before);
}
void test_app_music_screens() {
  App a; initApp(a);
  uint32_t t = 1000;
  a.update(key('1', t)); TEST_ASSERT_EQUAL(App::MUSIC, a.scr); drawCheck(a, "music");
  // intervals: answer a whole run
  a.update(key('1', t += 50)); TEST_ASSERT_EQUAL(App::EAR_INT, a.scr);
  for (int i = 0; i < RUN_LEN; i++) {
    drawCheck(a, "ear");
    int hz, ms; bool any = a.takeTone(hz, ms); (void)any;
    a.update(key('1' + a.ei.correct, t += 3000)); drawCheck(a, "ear fb");
    a.update(enterKey(t += 50));
  }
  TEST_ASSERT_EQUAL(App::MRESULT, a.scr); drawCheck(a, "mresult");
  TEST_ASSERT_EQUAL(2, a.set.lvl[0]);                          // 10/10 moves up
  TEST_ASSERT_EQUAL(10, a.set.best[0]);
  a.update(enterKey(t += 50)); TEST_ASSERT_EQUAL(App::MUSIC, a.scr);
  // note by ear
  a.update(key('2', t += 50)); TEST_ASSERT_EQUAL(App::EAR_NOTE, a.scr);
  for (int i = 0; i < RUN_LEN; i++) { drawCheck(a, "note ear"); a.update(key(noteLetter(a.en.d), t += 2000)); drawCheck(a, "note ear fb"); a.update(enterKey(t += 50)); }
  TEST_ASSERT_EQUAL(App::MRESULT, a.scr);
  a.update(enterKey(t += 50));
  // staff
  a.update(key('3', t += 50)); TEST_ASSERT_EQUAL(App::STAFF, a.scr);
  for (int lvl = 0; lvl < 4; lvl++) { a.nr.level = lvl + 1; for (int i = 0; i < 40; i++) { a.nr.next(a.rng); a.nr.answered = false; drawCheck(a, "staff"); } }
  a.update(dir('b', t += 50)); TEST_ASSERT_EQUAL(App::MUSIC, a.scr);
  a.update(key('3', t += 50));
  for (int i = 0; i < RUN_LEN; i++) { a.update(key(noteLetter(a.nr.d), t += 2000)); drawCheck(a, "staff fb"); a.update(enterKey(t += 50)); }
  TEST_ASSERT_EQUAL(App::MRESULT, a.scr); a.update(enterKey(t += 50));
}
void test_app_rhythm_screen_with_a_perfect_player() {
  App a; initApp(a);
  uint32_t t = 1000;
  a.update(key('1', t)); a.update(key('4', t += 50));
  TEST_ASSERT_EQUAL(App::RHYTHM, a.scr); drawCheck(a, "rhythm idle");
  for (int round = 0; round < RHYTHM_RUN; round++) {
    a.update(enterKey(t += 100));
    TEST_ASSERT_EQUAL(Rhythm::PLAYING, a.rh.phase);
    uint32_t end = a.rh.endAt() + 50;
    std::vector<uint32_t> taps;
    for (int i = 0; i < 8; i++) if ((a.rh.pattern >> i) & 1) taps.push_back(a.rh.slotTime(a.rh.tapStart(), i));
    size_t ti = 0; int toneCount = 0;
    for (; t < end; t += 4) {
      Input in; in.now = t;
      if (ti < taps.size() && t >= taps[ti]) { in.ch = ' '; in.press = true; in.now = taps[ti]; ti++; }
      a.update(in);
      int hz, ms; if (a.takeTone(hz, ms)) toneCount++;
      if (((t / 4) % 25) == 0) drawCheck(a, "rhythm playing");
    }
    TEST_ASSERT_EQUAL(Rhythm::RESULT, a.rh.phase);
    TEST_ASSERT_TRUE(toneCount >= 8);
    TEST_ASSERT_EQUAL(3, a.rh.stars);
    drawCheck(a, "rhythm result");
    a.update(enterKey(t += 100));
  }
  TEST_ASSERT_EQUAL(App::MRESULT, a.scr);
  TEST_ASSERT_EQUAL(2, a.set.lvl[3]);                         // 5 of 5 good rounds: level 1 -> 2
}
void test_app_date_screen_and_settings() {
  App a; setPalette([](int r, int g, int b) { return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)); });
  a.begin(1, 5, false);
  TEST_ASSERT_EQUAL(App::DATE, a.scr); drawCheck(a, "date");
  uint32_t t = 10;
  for (char c : std::string("20261013")) a.update(key(c, t += 10));
  drawCheck(a, "date typed");
  a.update(enterKey(t += 10));
  TEST_ASSERT_EQUAL(App::HOME, a.scr); TEST_ASSERT_TRUE(a.dateKnown); TEST_ASSERT_TRUE(a.dateChosen);
  TEST_ASSERT_EQUAL(2026, a.setDateY); TEST_ASSERT_EQUAL(10, a.setDateM); TEST_ASSERT_EQUAL(13, a.setDateD);
  TEST_ASSERT_EQUAL(dayNumber(2026, 10, 13), a.today);
  // a bad date is refused, back skips
  App b; b.begin(1, 5, false);
  for (char c : std::string("20261345")) b.update(key(c, t += 10));
  b.update(enterKey(t += 10)); TEST_ASSERT_EQUAL(App::DATE, b.scr); TEST_ASSERT_TRUE(b.dateBad); drawCheck(b, "date bad");
  b.update(dir('b', t += 10)); TEST_ASSERT_EQUAL(App::HOME, b.scr);
  // language and sound
  TEST_ASSERT_EQUAL(0, b.set.ui);
  b.update(key('l', t += 10)); TEST_ASSERT_EQUAL(1, b.set.ui); drawCheck(b, "home en");
  b.update(key('m', t += 10)); TEST_ASSERT_EQUAL(0, b.set.sound);
  b.beep(500, 10); int hz, ms; TEST_ASSERT_FALSE(b.takeTone(hz, ms));
  b.update(key('m', t += 10)); b.update(key('4', t += 10)); TEST_ASSERT_EQUAL(App::PROFILE, b.scr); drawCheck(b, "profile en");
  b.update(key('l', t += 10)); TEST_ASSERT_EQUAL(0, b.set.ui); drawCheck(b, "profile ru");
  int vol = b.set.vol; b.update(dir('b', t += 10)); b.update(key('-', t += 10)); TEST_ASSERT_TRUE(b.set.vol < vol);
}
void test_every_screen_fits_in_both_languages() {
  App a; initApp(a);
  uint32_t t = 1000;
  for (int ui = 0; ui < 2; ui++) {
    a.set.ui = ui;
    for (int s = App::DATE; s <= App::PROFILE; s++) {
      a.scr = (App::Scr)s; a.now = t;
      if (s == App::QUIZ) { a.lang = 1; a.sess.begin(a.deck[1], Q_CHOICE, 300, a.rng, t); }
      if (s == App::VERBS) a.vq.next(a.rng);
      if (s == App::QUIZ) { for (int k = 0; k < 7; k++) { drawCheck(a, "quiz sweep"); if (a.sess.phase == Session::LEARN) a.sess.next(t); } }
      else drawCheck(a, "sweep");
    }
  }
  // every word of both lists fits on the quiz screen
  for (int lang = 0; lang < 2; lang++) {
    a.lang = lang; a.scr = App::QUIZ; a.sess.deck = &a.deck[lang]; a.sess.mode = Q_CHOICE; a.sess.qn = 1; a.sess.qi = 0;
    for (int i = 0; i < a.deck[lang].n; i += 3) {
      a.sess.q[0] = {(int16_t)i, 0, 0}; a.sess.phase = Session::ASK; a.sess.toForeign = (i & 1); a.sess.makeOptions(i);
      drawCheck(a, "all words");
      a.sess.phase = Session::FEEDBACK; a.sess.picked = (a.sess.correct + 1) & 3; drawCheck(a, "all words fb");
    }
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_utf8_decode_and_count);
  RUN_TEST(test_fold_and_same_answer);
  RUN_TEST(test_every_russian_letter_has_a_glyph);
  RUN_TEST(test_day_numbers);
  RUN_TEST(test_intervals_grow);
  RUN_TEST(test_review_good_and_wrong);
  RUN_TEST(test_due_delta_wraps);
  RUN_TEST(test_pack_roundtrip);
  RUN_TEST(test_level_and_streak);
  RUN_TEST(test_word_lists);
  RUN_TEST(test_session_first_day_flow);
  RUN_TEST(test_due_card_wrong_goes_back);
  RUN_TEST(test_typing_mode);
  RUN_TEST(test_nothing_to_do_session);
  RUN_TEST(test_bot_learns_the_whole_list_over_days);
  RUN_TEST(test_conjugation_regular);
  RUN_TEST(test_conjugation_irregular);
  RUN_TEST(test_every_verb_form_exists);
  RUN_TEST(test_verb_quiz);
  RUN_TEST(test_pitch_and_notes);
  RUN_TEST(test_tone_seq_timing);
  RUN_TEST(test_ear_interval);
  RUN_TEST(test_ear_interval_scoring_and_levels);
  RUN_TEST(test_ear_note_and_staff);
  RUN_TEST(test_rhythm_patterns_and_events);
  RUN_TEST(test_rhythm_scoring);
  RUN_TEST(test_app_flow_english_choice);
  RUN_TEST(test_app_flow_spanish_typing_and_verbs);
  RUN_TEST(test_app_music_screens);
  RUN_TEST(test_app_rhythm_screen_with_a_perfect_player);
  RUN_TEST(test_app_date_screen_and_settings);
  RUN_TEST(test_every_screen_fits_in_both_languages);
  return UNITY_END();
}
