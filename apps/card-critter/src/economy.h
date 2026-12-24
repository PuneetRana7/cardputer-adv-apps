// Card Critter economy: levels, XP, coins, needs, shop, prestige, persistence record, host events.
// Pure logic, no Arduino/M5 dependencies: unit-testable on the host.
#pragma once
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <math.h>

namespace tg {

constexpr int MAX_LEVEL = 99;
constexpr int PRESTIGE_LEVEL = 20;   // after the final evolution the pet can be reborn
constexpr int MAX_PRESTIGE = 99;

enum GameId : uint8_t { G_CATCH, G_BEAT, G_GUESS, G_PET, NGAMES };
enum Item : uint8_t { I_SNACK, I_MEAL, I_CAKE, I_BALL, I_DRUM, NITEMS };
enum Up : uint8_t { U_COIN, U_HUNGER, U_BASKET, NUPS };
enum Face : uint8_t { HAPPY, FINE, SAD };

// Level n -> n+1 needs this much XP. Gentle early, steeper after 10.
inline uint32_t xpNeed(int level) { int e = level > 10 ? level - 10 : 0; return 25 + 10 * level + 2 * e * e; }
// Evolution at levels 5 / 10 / 20: 0 baby, 1 teen, 2 adult, 3 master.
inline int stageOf(int level) { return level >= 20 ? 3 : level >= 10 ? 2 : level >= 5 ? 1 : 0; }

struct State {
  uint8_t level = 1, prestige = 0;
  uint8_t unlocked = (1 << G_CATCH) | (1 << G_PET);
  uint8_t color = 0, hat = 0;      // equipped cosmetics, 0 = none
  uint8_t cos = 0;                 // owned: bits 0..2 colors 1..3, bits 3..5 hats 1..3
  uint8_t up[NUPS] = {0, 0, 0};
  uint8_t inv[NITEMS] = {0, 0, 0, 0, 0};
  bool sound = true;
  float hunger = 80, mood = 80, energy = 100;   // 0..100, never drop below FLOOR
  uint32_t xp = 0, coins = 0, plays = 0, tasks = 0;
  uint32_t best[NGAMES] = {0, 0, 0, 0};
};

// ---- needs: real time, soft ------------------------------------------------
constexpr float FLOOR = 5;          // needs never go below this: the pet gets sad, it does not die
constexpr float OFFLINE_FLOOR = 20; // after the device sat switched off
constexpr float OFFLINE_RATE = 0.4f;
constexpr float HUNGER_SEC = 60;    // seconds per point at base
constexpr float MOOD_SEC = 75;
constexpr float ENERGY_SEC = 120;

inline float decayMul(const State& s) { return 1.f - 0.08f * s.up[U_HUNGER]; }
inline float dec(float v, float amt, float floor) { return v <= floor ? v : (v - amt < floor ? floor : v - amt); }
inline float clamp100(float v) { return v < 0 ? 0 : v > 100 ? 100 : v; }

inline void tick(State& s, float sec, bool offline = false) {
  float r = offline ? OFFLINE_RATE : 1.f, fl = offline ? OFFLINE_FLOOR : FLOOR;
  s.hunger = dec(s.hunger, sec * r * decayMul(s) / HUNGER_SEC, fl);
  s.mood = dec(s.mood, sec * r * (s.hunger < 30 ? 1.5f : 1.f) / MOOD_SEC, fl);
  s.energy = dec(s.energy, sec * r / ENERGY_SEC, fl);
}
inline void nap(State& s, float sec) { s.energy = clamp100(s.energy + 4.f * sec); s.mood = clamp100(s.mood + 0.4f * sec); }

inline float avgNeeds(const State& s) { return (s.hunger + s.mood + s.energy) / 3.f; }
inline Face faceOf(const State& s) { float a = avgNeeds(s); return a >= 65 ? HAPPY : a >= 35 ? FINE : SAD; }
inline float moodMul(const State& s) { Face f = faceOf(s); return f == HAPPY ? 1.2f : f == FINE ? 1.f : 0.7f; }

// ---- multipliers -------------------------------------------------------------
inline float coinMul(const State& s) { return (1.f + 0.10f * s.up[U_COIN]) * (1.f + 0.15f * s.prestige); }
inline float xpMul(const State& s) { return 1.f + 0.10f * s.prestige; }

// ---- XP and rewards ----------------------------------------------------------
struct Reward { uint32_t xp = 0, coins = 0; int levels = 0, perf = 0; bool evolved = false, best = false, canRebirth = false; };

inline void addXp(State& s, uint32_t xp, Reward* r = nullptr) {
  s.xp += xp;
  while (s.level < MAX_LEVEL && s.xp >= xpNeed(s.level)) {
    s.xp -= xpNeed(s.level);
    int before = stageOf(s.level);
    s.level++;
    if (r) { r->levels++; if (stageOf(s.level) != before) r->evolved = true; }
  }
  if (s.level >= MAX_LEVEL) s.xp = 0;
}

// perf is 0..100 from a mini-game. Playing costs a little energy and hunger and cheers the pet up.
inline Reward reward(State& s, int game, int perf) {
  Reward r; if (perf < 0) perf = 0; if (perf > 100) perf = 100;
  r.perf = perf;
  float mm = moodMul(s);
  r.coins = (uint32_t)lroundf((4.f + perf * 0.12f) * coinMul(s) * mm * (1.f + 0.03f * (s.level - 1)));
  r.xp = (uint32_t)lroundf((8.f + perf * 0.22f) * xpMul(s) * mm);
  s.coins += r.coins;
  addXp(s, r.xp, &r);
  s.plays++;
  if ((uint32_t)perf > s.best[game]) { s.best[game] = perf; r.best = true; }
  s.energy = dec(s.energy, 6, FLOOR);
  s.hunger = dec(s.hunger, 3, FLOOR);
  s.mood = clamp100(s.mood + 4);
  r.canRebirth = s.level >= PRESTIGE_LEVEL;
  return r;
}

// ---- shop ----------------------------------------------------------------------
enum Kind : uint8_t { K_FOOD, K_TOY, K_UP, K_UNLOCK, K_COLOR, K_HAT };
struct Entry { const char* name; const char* desc; Kind kind; uint8_t arg; uint16_t base; float growth; uint8_t max; uint8_t minLevel; };
// arg: item id / upgrade id / game id / cosmetic index 1..3
inline const Entry SHOP[] = {
  {"Snack",   "hunger +25",        K_FOOD,   I_SNACK, 6,   1,    9,  1},
  {"Meal",    "hunger +55",        K_FOOD,   I_MEAL,  18,  1,    9,  1},
  {"Cake",    "hunger+mood, xp",   K_FOOD,   I_CAKE,  40,  1,    9,  3},
  {"Ball",    "mood +30",          K_TOY,    I_BALL,  12,  1,    9,  1},
  {"Drum",    "mood +60",          K_TOY,    I_DRUM,  30,  1,    9,  3},
  {"Coin boost", "+10% coins",        K_UP,     U_COIN,  25,  1.5f, 10, 1},
  {"Slow hunger", "-8% hunger",    K_UP,     U_HUNGER, 30, 1.6f, 6,  1},
  {"Big basket",  "wider catch",   K_UP,     U_BASKET, 40, 2.0f, 3,  2},
  {"Game BEAT",   "rhythm game",   K_UNLOCK, G_BEAT,  60,  1,    1,  3},
  {"Game GUESS",  "cups game",     K_UNLOCK, G_GUESS, 120, 1,    1,  5},
  {"Blue",    "color",             K_COLOR,  1,       40,  1,    1,  1},
  {"Green",   "color",             K_COLOR,  2,       40,  1,    1,  1},
  {"Pink",    "color",             K_COLOR,  3,       40,  1,    1,  1},
  {"Bow",     "hat",               K_HAT,    1,       60,  1,    1,  1},
  {"Cap",     "hat",               K_HAT,    2,       100, 1,    1,  1},
  {"Crown",   "hat",               K_HAT,    3,       250, 1,    1,  1},
};
constexpr int NSHOP = sizeof(SHOP) / sizeof(SHOP[0]);

inline int cosBit(const Entry& e) { return e.kind == K_COLOR ? e.arg - 1 : 3 + e.arg - 1; }
inline bool owned(const State& s, const Entry& e) {
  if (e.kind == K_UNLOCK) return s.unlocked & (1 << e.arg);
  if (e.kind == K_COLOR || e.kind == K_HAT) return s.cos & (1 << cosBit(e));
  return false;
}
inline int upLevel(const State& s, const Entry& e) { return e.kind == K_UP ? s.up[e.arg] : 0; }
inline uint32_t price(const State& s, int i) {
  const Entry& e = SHOP[i];
  if (e.kind == K_UP) return (uint32_t)lroundf(e.base * powf(e.growth, (float)s.up[e.arg]));
  return e.base;
}
enum Buy : uint8_t { B_OK, B_POOR, B_LOCKED, B_MAXED, B_EQUIPPED, B_UNEQUIPPED };
inline Buy canBuy(const State& s, int i) {
  const Entry& e = SHOP[i];
  if (owned(s, e)) return B_EQUIPPED;  // cosmetics re-select, unlocks are done
  if (e.kind == K_UP && s.up[e.arg] >= e.max) return B_MAXED;
  if ((e.kind == K_FOOD || e.kind == K_TOY) && s.inv[e.arg] >= e.max) return B_MAXED;
  if (s.level < e.minLevel) return B_LOCKED;
  if (s.coins < price(s, i)) return B_POOR;
  return B_OK;
}
inline Buy buy(State& s, int i) {
  const Entry& e = SHOP[i];
  if (owned(s, e)) {
    if (e.kind == K_COLOR) { bool on = s.color == e.arg; s.color = on ? 0 : e.arg; return on ? B_UNEQUIPPED : B_EQUIPPED; }
    if (e.kind == K_HAT) { bool on = s.hat == e.arg; s.hat = on ? 0 : e.arg; return on ? B_UNEQUIPPED : B_EQUIPPED; }
    return B_MAXED;
  }
  Buy c = canBuy(s, i);
  if (c != B_OK) return c;
  s.coins -= price(s, i);
  switch (e.kind) {
    case K_FOOD: case K_TOY: s.inv[e.arg]++; break;
    case K_UP: s.up[e.arg]++; break;
    case K_UNLOCK: s.unlocked |= 1 << e.arg; break;
    case K_COLOR: s.cos |= 1 << cosBit(e); s.color = e.arg; break;
    case K_HAT: s.cos |= 1 << cosBit(e); s.hat = e.arg; break;
  }
  return B_OK;
}

// ---- using items -----------------------------------------------------------------
// Eat the smallest owned food. Returns the item or -1.
inline int eat(State& s) {
  for (int it = I_SNACK; it <= I_CAKE; it++) {
    if (!s.inv[it]) continue;
    s.inv[it]--;
    if (it == I_SNACK) s.hunger = clamp100(s.hunger + 25);
    else if (it == I_MEAL) { s.hunger = clamp100(s.hunger + 55); s.mood = clamp100(s.mood + 5); }
    else { s.hunger = clamp100(s.hunger + 100); s.mood = clamp100(s.mood + 20); addXp(s, 10); }
    return it;
  }
  return -1;
}
inline int play(State& s) {  // toy
  for (int it = I_BALL; it <= I_DRUM; it++) {
    if (!s.inv[it]) continue;
    s.inv[it]--;
    s.mood = clamp100(s.mood + (it == I_BALL ? 30 : 60));
    return it;
  }
  return -1;
}

// ---- prestige ----------------------------------------------------------------------
inline bool canRebirth(const State& s) { return s.level >= PRESTIGE_LEVEL && s.prestige < MAX_PRESTIGE; }
// Level, XP, coins and upgrades start over; stars, cosmetics, bests and items stay.
// Each star: +15% coins and +10% XP for good, plus a small starting purse.
inline bool rebirth(State& s) {
  if (!canRebirth(s)) return false;
  s.prestige++;
  s.level = 1; s.xp = 0;
  s.coins = 25u * s.prestige;
  memset(s.up, 0, sizeof s.up);
  s.unlocked = (1 << G_CATCH) | (1 << G_PET);
  s.hunger = s.mood = s.energy = 100;
  return true;
}

// ---- host events (task tracker) -----------------------------------------------------
enum EventType : uint8_t { EV_NONE, EV_TASK_DONE, EV_OVERDUE, EV_BLOCKED };

// A closed task is a treat; a late one is a small blow to the mood; blocked is just a note.
inline void applyEvent(State& s, EventType e) {
  if (e == EV_TASK_DONE) { s.hunger = clamp100(s.hunger + 40); s.mood = clamp100(s.mood + 15); s.coins += 10; s.tasks++; addXp(s, 15); }
  else if (e == EV_OVERDUE) s.mood = dec(s.mood, 8, FLOOR);
  else if (e == EV_BLOCKED) s.mood = dec(s.mood, 3, FLOOR);
}

inline EventType parseEvent(const char* line) {
  if (!line) return EV_NONE;
  const char* p = strstr(line, "\"event\"");
  if (!p) return EV_NONE;
  p += 7;
  while (*p == ' ' || *p == ':' || *p == '\t') p++;
  if (*p != '"') return EV_NONE;
  p++;
  if (!strncmp(p, "task_done\"", 10)) return EV_TASK_DONE;
  if (!strncmp(p, "overdue\"", 8)) return EV_OVERDUE;
  if (!strncmp(p, "blocked\"", 8)) return EV_BLOCKED;
  return EV_NONE;
}

// ---- persistence (NVS blob, namespace "tama2") ----------------------------------------
constexpr uint32_t MAGIC = 0x54414D32;  // "TAM2"
struct Saved { uint32_t magic; State s; };
inline Saved pack(const State& s) { return Saved{MAGIC, s}; }
inline bool unpack(const Saved& v, State& s) {
  const State& x = v.s;
  if (v.magic != MAGIC || x.level < 1 || x.level > MAX_LEVEL || x.prestige > MAX_PRESTIGE) return false;
  if (!(x.hunger >= 0 && x.hunger <= 100 && x.mood >= 0 && x.mood <= 100 && x.energy >= 0 && x.energy <= 100)) return false;
  if (x.color > 3 || x.hat > 3 || x.unlocked > 15) return false;
  for (int i = 0; i < NUPS; i++) if (x.up[i] > 10) return false;
  s = x;
  return true;
}

}  // namespace tg
