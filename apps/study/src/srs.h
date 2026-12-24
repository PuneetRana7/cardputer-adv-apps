// Spaced repetition (Leitner boxes with a simplified SM-2 ease), flashcard sessions, XP / level / day streak.
// No hardware here: everything is host-tested.
#pragma once
#include <stdint.h>
#include <string.h>
#include "text.h"
#include "wordpair.h"

namespace st {

struct Rng {
  uint32_t s = 2463534242u;
  void seed(uint32_t v) { s = v ? v : 2463534242u; for (int i = 0; i < 4; i++) next(); }
  uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
  int below(int n) { return n <= 1 ? 0 : (int)(next() % (uint32_t)n); }
};

// ---------- dates ----------
// Days since 2020-01-01, plus one, so that a valid day is never 0.
inline int dayNumber(int y, int m, int d) {
  y -= m <= 2;
  int era = (y >= 0 ? y : y - 399) / 400;
  unsigned yoe = (unsigned)(y - era * 400);
  unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  int z = era * 146097 + (int)doe - 719468;          // days since 1970-01-01
  return z - 18262 + 1;                              // 2020-01-01 is day 18262 since 1970
}

// ---------- cards ----------
struct Card {
  uint8_t box = 0;     // 0 = new, 1..7 Leitner box
  uint8_t ease = 5;    // 0..6, factor 1.3 + 0.2 * ease (SM-2 range 1.3 .. 2.5)
  uint16_t due = 0;    // day number modulo 1024
};
static const int MAX_BOX = 7;

inline int intervalDays(int box, int ease) {
  if (box <= 0) return 0;
  if (box == 1) return 1;
  float ef = 1.3f + 0.2f * ease, iv = 3;
  for (int b = 3; b <= box; b++) iv = iv * ef + 0.5f, iv = (float)(int)iv;
  return iv > 365 ? 365 : (int)iv;
}
// Signed days from today until the card is due (negative = overdue), valid for -300..+723.
inline int dueDelta(const Card& c, int today) {
  int d = ((int)c.due - today) & 1023;
  return d > 723 ? d - 1024 : d;
}
// good = answered right; easy = right and quick on the first try.
inline void review(Card& c, bool good, bool easy, int today) {
  if (!good) { c.box = 1; if (c.ease > 0) c.ease--; }
  else {
    if (c.box < MAX_BOX) c.box++;
    if (easy && c.ease < 6) c.ease++;
  }
  c.due = (uint16_t)((today + intervalDays(c.box, c.ease)) & 1023);
}
inline uint16_t packCard(const Card& c) { return (uint16_t)((c.box & 7) << 13 | (c.ease & 7) << 10 | (c.due & 1023)); }
inline Card unpackCard(uint16_t v) { Card c; c.box = (v >> 13) & 7; c.ease = (v >> 10) & 7; if (c.ease > 6) c.ease = 6; c.due = v & 1023; return c; }

static const int MAX_CARDS = 1200;
struct Deck {
  const WordPair* w = nullptr;
  int n = 0;
  Card c[MAX_CARDS];
  void init(const WordPair* words, int count) { w = words; n = count > MAX_CARDS ? MAX_CARDS : count; for (int i = 0; i < MAX_CARDS; i++) c[i] = Card(); }
  void pack(uint16_t* out) const { for (int i = 0; i < n; i++) out[i] = packCard(c[i]); }
  void unpack(const uint16_t* in) { for (int i = 0; i < n; i++) c[i] = unpackCard(in[i]); }
  int countNew() const { int k = 0; for (int i = 0; i < n; i++) k += c[i].box == 0; return k; }
  int countDue(int today) const { int k = 0; for (int i = 0; i < n; i++) k += c[i].box > 0 && dueDelta(c[i], today) <= 0; return k; }
  int countKnown() const { int k = 0; for (int i = 0; i < n; i++) k += c[i].box >= 5; return k; }   // box 5+: interval of a month or more
  int countSeen() const { return n - countNew(); }
};

// ---------- profile: XP, level, day streak ----------
static const int DAY_GOAL_XP = 20;
inline int levelStart(int level) { return 25 * level * (level - 1); }
inline int levelOf(uint32_t xp) { int l = 1; while ((uint32_t)levelStart(l + 1) <= xp) l++; return l; }

struct Profile {
  uint32_t xp = 0;
  uint16_t streak = 0, best = 0;
  uint16_t goalDay = 0;     // last day on which the daily goal was reached
  uint16_t dayStamp = 0, dayXp = 0;
  uint32_t answers = 0, right = 0;

  // Returns true if the level went up.
  bool addXp(int n, int today) {
    if (n <= 0) return false;
    int before = levelOf(xp);
    if (dayStamp != today) { dayStamp = (uint16_t)today; dayXp = 0; }
    xp += (uint32_t)n; dayXp = (uint16_t)(dayXp + n > 65000 ? 65000 : dayXp + n);
    if (dayXp >= DAY_GOAL_XP && goalDay != today) {
      streak = (goalDay != 0 && goalDay == today - 1) ? streak + 1 : 1;
      goalDay = (uint16_t)today;
      if (streak > best) best = streak;
    }
    return levelOf(xp) > before;
  }
  int streakNow(int today) const { return (goalDay != 0 && goalDay >= today - 1) ? streak : 0; }
  int todayXp(int today) const { return dayStamp == today ? dayXp : 0; }
  float levelFrac() const { int l = levelOf(xp); return (float)(xp - levelStart(l)) / (float)(levelStart(l + 1) - levelStart(l)); }
};

// ---------- a flashcard session ----------
enum QMode { Q_CHOICE = 0, Q_TYPE = 1 };

struct Session {
  enum Phase { ASK, FEEDBACK, LEARN, DONE };
  static const int LEN = 10, NEW_MAX = 5, QCAP = 48;
  struct Item { int16_t card; uint8_t kind; uint8_t retry; };   // kind: 0 = ask, 1 = learn step
  Deck* deck = nullptr;
  Rng* rng = nullptr;
  int mode = Q_CHOICE, today = 1;
  Item q[QCAP]; int qn = 0, qi = 0;
  Phase phase = DONE;
  bool toForeign = false;            // the answer is the foreign word
  int opt[4] = {0, 0, 0, 0}, correct = 0, picked = -1;
  bool lastRight = false;
  uint32_t t0 = 0;
  int asked = 0, rightN = 0, learned = 0, xp = 0;
  char typed[32] = {0}; int typedLen = 0;

  int cardIdx() const { return qi < qn ? q[qi].card : -1; }
  const WordPair& word() const { return deck->w[cardIdx()]; }
  bool empty() const { return qn == 0; }

  void begin(Deck& d, int m, int day, Rng& r, uint32_t now) {
    deck = &d; rng = &r; mode = m; today = day; qn = qi = 0; asked = rightN = learned = xp = 0;
    // due cards, most overdue first
    int due[LEN], dn = 0;
    for (int pass = 0; pass < LEN; pass++) {
      int best = -1, bd = 1 << 30;
      for (int i = 0; i < d.n; i++) {
        if (d.c[i].box == 0) continue;
        int dd = dueDelta(d.c[i], day);
        if (dd > 0 || dd >= bd) continue;
        bool used = false; for (int k = 0; k < dn; k++) used |= due[k] == i;
        if (!used) { best = i; bd = dd; }
      }
      if (best < 0) break;
      due[dn++] = best;
    }
    // learn steps for new words first (up to NEW_MAX), then the due cards, then a short quiz on the new words
    int newIdx[NEW_MAX], newN = 0;
    for (int i = 0; i < d.n && dn + newN < LEN && newN < NEW_MAX; i++) if (d.c[i].box == 0) newIdx[newN++] = i;
    for (int i = 0; i < newN; i++) q[qn++] = {(int16_t)newIdx[i], 1, 0};
    for (int i = 0; i < dn; i++) q[qn++] = {(int16_t)due[i], 0, 0};
    for (int i = 0; i < newN; i++) q[qn++] = {(int16_t)newIdx[i], 0, 0};
    shuffleAsks();
    if (qn) enter(now); else phase = DONE;
  }
  void shuffleAsks() {   // learn items stay in front; the asking part of the queue is mixed
    int first = 0; while (first < qn && q[first].kind == 1) first++;
    for (int i = qn - 1; i > first; i--) { int j = first + rng->below(i - first + 1); Item t = q[i]; q[i] = q[j]; q[j] = t; }
  }

  void enter(uint32_t now) {
    t0 = now; picked = -1; typedLen = 0; typed[0] = 0;
    if (qi >= qn) { phase = DONE; return; }
    const Item& it = q[qi];
    if (it.kind == 1) { phase = LEARN; return; }
    phase = ASK;
    const Card& c = deck->c[it.card];
    toForeign = mode == Q_TYPE ? true : (c.box <= 1 ? false : (rng->next() & 1) != 0);
    if (mode == Q_CHOICE) makeOptions(it.card);
  }

  void makeOptions(int ci) {
    int n = deck->n, got = 0, cand[4]; cand[got++] = ci;
    int lo = ci - 60 < 0 ? 0 : ci - 60, hi = ci + 60 >= n ? n - 1 : ci + 60;
    for (int tries = 0; got < 4 && tries < 400; tries++) {
      int j = lo + rng->below(hi - lo + 1);
      if (tries > 200) j = rng->below(n);
      bool dup = false;
      for (int k = 0; k < got; k++) {
        const WordPair& a = deck->w[cand[k]]; const WordPair& b = deck->w[j];
        if (cand[k] == j || !strcmp(toForeign ? a.w : a.ru, toForeign ? b.w : b.ru)) dup = true;
      }
      if (!dup) cand[got++] = j;
    }
    while (got < 4) { cand[got] = (ci + got) % n; got++; }   // tiny decks only
    for (int i = 3; i > 0; i--) { int j = rng->below(i + 1); int t = cand[i]; cand[i] = cand[j]; cand[j] = t; }
    for (int i = 0; i < 4; i++) { opt[i] = cand[i]; if (cand[i] == ci) correct = i; }
  }

  void grade(bool right, uint32_t now) {
    Item it = q[qi];
    asked++; lastRight = right;
    bool first = !it.retry;
    if (right) rightN++;
    if (first) {
      Card& c = deck->c[it.card];
      bool easy = right && now - t0 < 3500;
      review(c, right, easy, today);
    }
    if (right) xp += mode == Q_TYPE ? 8 : (toForeign ? 6 : 4);
    else if (qn < QCAP) q[qn++] = {it.card, 0, 1};   // asked once more at the end
    phase = FEEDBACK;
  }
  bool choose(int i, uint32_t now) {
    if (phase != ASK || mode != Q_CHOICE || i < 0 || i > 3) return false;
    picked = i; grade(i == correct, now); return lastRight;
  }
  void typeChar(char ch) {
    if (phase != ASK || mode != Q_TYPE || typedLen >= (int)sizeof typed - 1) return;
    typed[typedLen++] = ch; typed[typedLen] = 0;
  }
  void backspace() { if (phase == ASK && typedLen > 0) typed[--typedLen] = 0; }
  bool submit(uint32_t now) {
    if (phase != ASK || mode != Q_TYPE || !typedLen) return false;
    grade(sameAnswer(typed, word().w), now); return lastRight;
  }
  // Learn step or feedback acknowledged.
  void next(uint32_t now) {
    if (phase == LEARN) { learned++; xp += 2; qi++; enter(now); }
    else if (phase == FEEDBACK) { qi++; enter(now); }
  }
  int total() const { return qn; }
};

}  // namespace st
