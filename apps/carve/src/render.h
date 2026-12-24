// CARVE screens: the slope seen from above the rider, HUD, title, finish. Draws through gx::Gfx (device, host tool, tests).
#pragma once
#include <stdio.h>
#include <math.h>
#include "carve.h"
#include "gfx.h"
#include "text.h"

namespace carve {

namespace col {
constexpr uint16_t BG = gx::rgb(5, 6, 15), CYAN = gx::rgb(53, 230, 255), CYAD = gx::rgb(22, 105, 125), CYAF = gx::rgb(14, 62, 76),
                   OR = gx::rgb(255, 170, 60), WHITE = gx::rgb(238, 236, 228), RED = gx::rgb(225, 70, 70), GREY = gx::rgb(105, 110, 135);
}

constexpr int HZ = 34;       // horizon row
constexpr int RY = 108;      // rider row
constexpr int OX = 120;      // track centre at the rider
constexpr float HALFR = 40;  // half track width at the rider, px
constexpr float PERSP = 1.15f;

inline float wander(float s) { return 2.4f * sinf(s * 0.115f) + 1.3f * sinf(s * 0.043f + 1.0f); }   // the track bends

struct Geo { float T, hw, cx, y; };
inline Geo geoAt(float t, float tau) {
  if (tau < -0.5f) tau = -0.5f;
  Geo g;
  g.T = 1.0f / (1.0f + PERSP * tau);
  g.hw = HALFR * powf(g.T, 1.15f);
  g.y = HZ + (RY - HZ) * g.T;
  g.cx = OX + g.hw * (wander(t + tau) - wander(t));
  return g;
}

inline uint32_t hash32(uint32_t x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }

inline void sky(gx::Gfx& g, float t) {
  int sh = (int)(wander(t) * 5);
  // stars and a dotted ridge
  for (int i = 0; i < 46; i++) {
    uint32_t h = hash32(i * 7919 + 13);
    int x = ((int)(h % 240) - sh / 3 + 480) % 240, y = 3 + (int)((h >> 8) % 20);
    g.px(x, y, (h >> 20) & 1 ? col::CYAD : col::CYAF);
  }
  for (int x = 0; x < 240; x += 3) {
    float u = (x + sh) * 0.045f;
    int y = 29 - (int)(2.5f + 2.5f * sinf(u * 1.7f + 1) + 1.5f * sinf(u * 4.1f));
    g.px(x, y, col::CYAD);
    if ((x / 3) % 2 == 0) g.px(x, y + 2, col::CYAF);
  }
  g.drawCircle(200 - sh / 4, 17, 5, col::CYAN);
  g.fillRect(199 - sh / 4, 16, 3, 1, col::OR);
  for (int x = 0; x < 240; x += 3) g.px(x, HZ, col::CYAD);   // dotted horizon
}

inline void trackEdges(gx::Gfx& g, float t) {
  const int N = 30; const float Tmax = (134.0f - HZ) / (RY - HZ), Tmin = 0.035f;
  float pLx = 0, pRx = 0, pY = 0;
  for (int i = 0; i <= N; i++) {
    float T = Tmax - (Tmax - Tmin) * ((float)i / N);
    float tau = (1.0f / T - 1.0f) / PERSP;
    Geo q = geoAt(t, tau);
    float lx = q.cx - q.hw, rx = q.cx + q.hw, y = HZ + (RY - HZ) * T;
    if (i) {
      g.line((int)pLx, (int)pY, (int)lx, (int)y, col::CYAN); g.line((int)pRx, (int)pY, (int)rx, (int)y, col::CYAN);
      if (T > 0.5f) { g.line((int)pLx + 1, (int)pY, (int)lx + 1, (int)y, col::CYAN); g.line((int)pRx - 1, (int)pY, (int)rx - 1, (int)y, col::CYAN); }
    }
    pLx = lx; pRx = rx; pY = (float)y;
  }
}

inline void ladder(gx::Gfx& g, float t, int64_t tUs) {
  // a dotted line on every beat, the bar start (beat 1 of 4) brighter, lamps on the edges every second beat
  int64_t n0 = (tUs - GRID_OFFSET_US) / BEAT_US - 1;
  for (int64_t n = n0 < 0 ? 0 : n0; n < n0 + 12; n++) {
    float tau = (float)(GRID_OFFSET_US + n * BEAT_US - tUs) / 1e6f;
    if (tau < -0.1f) continue;
    if (tau > 4.0f) break;
    Geo q = geoAt(t, tau);
    bool bar = (n % 4) == 1;
    int step = q.T > 0.5f ? 4 : 3;
    for (float x = q.cx - q.hw + 2; x < q.cx + q.hw - 1; x += step) g.px((int)x, (int)q.y, bar ? col::CYAN : col::CYAD);
    if (n % 2 == 0) { g.px((int)(q.cx - q.hw) - 4, (int)q.y, col::OR); g.px((int)(q.cx + q.hw) + 4, (int)q.y, col::OR); }
  }
}

inline void marks(gx::Gfx& g, const Game& gm, float t) {
  for (int i = 0; i < NMARKS; i++) {
    float tau = (float)(markUs(i) - gm.tUs) / 1e6f;
    if (tau < -0.35f) continue;
    if (tau > 3.6f) break;
    Geo q = geoAt(t, tau);
    if (q.y > 132) continue;
    float x0 = q.cx + q.hw * (markU(i) - markW(i) * 0.5f), x1 = q.cx + q.hw * (markU(i) + markW(i) * 0.5f);
    uint16_t c = col::OR;
    if (gm.res[i] == J_PERFECT) c = col::CYAN; else if (gm.res[i] == J_GOOD) c = col::WHITE; else if (gm.res[i] == J_MISS) c = col::RED;
    int th = q.T > 0.45f ? 2 : 1;
    g.fillRect((int)x0, (int)q.y - th + 1, (int)(x1 - x0) + 1, th, c);
    if (q.T > 0.3f && gm.res[i] == J_NONE) { g.fillRect((int)x0, (int)q.y - th - 1, 1, th + 2, c); g.fillRect((int)x1, (int)q.y - th - 1, 1, th + 2, c); }   // gate posts
  }
}

inline void guide(gx::Gfx& g, const Game& gm, float t) {
  // dotted hint from the rider to the next gate
  if (gm.next >= NMARKS) return;
  float tau = (float)(markUs(gm.next) - gm.tUs) / 1e6f;
  if (tau < 0 || tau > 2.0f) return;
  Geo q = geoAt(t, tau);
  float gx_ = q.cx + q.hw * markU(gm.next), gy = q.y;
  float rx = OX + HALFR * gm.ru, ry = RY - 9;
  for (int k = 1; k < 14; k++) { float f = k / 14.0f; g.px((int)(rx + (gx_ - rx) * f), (int)(ry + (gy - ry) * f), col::CYAD); }
}

inline void rider(gx::Gfx& g, const Game& gm) {
  int rx = OX + (int)lroundf(HALFR * gm.ru), l = (int)lroundf(gm.lean * 5.0f);   // -2..2
  int bx = rx - 1 + l / 2;
  g.fillRect(rx - 5 + l / 2, RY + 1, 11, 1, col::OR);      // board
  g.fillRect(rx - 4 + l / 2, RY + 2, 9, 1, col::OR);
  g.fillRect(rx - 2, RY - 4, 2, 5, col::OR); g.fillRect(rx + 1, RY - 4, 2, 5, col::OR);   // legs
  g.fillRect(bx, RY - 9, 3, 5, col::OR);                  // torso
  g.fillRect(bx, RY - 12, 3, 2, col::OR);                 // head
  g.px(bx - 1 + l / 2, RY - 8 + (l ? 1 : 0), col::OR); g.px(bx + 3 + l / 2, RY - 8 - (l ? 1 : 0), col::OR);   // arms
}

inline const char* tr(int lang, const char* en, const char* ru) { return lang ? en : ru; }

inline void flash(gx::Gfx& g, const Game& gm, int lang) {
  float age = (float)(gm.tUs - gm.lastJudgeUs) / 1e6f;
  if (gm.lastJudge == J_NONE || age < 0 || age > 0.45f) return;
  uint16_t c = gm.lastJudge == J_PERFECT ? col::CYAN : gm.lastJudge == J_GOOD ? col::WHITE : col::RED;
  if (gm.lastJudge != J_MISS && age < 0.25f) g.drawCircle(OX + (int)(HALFR * gm.ru), RY - 5, 8 + (int)(age * 24), c);
  const char* s = gm.lastJudge == J_PERFECT ? tr(lang, "PERFECT", "ТОЧНО") : gm.lastJudge == J_GOOD ? tr(lang, "GOOD", "ХОРОШО") : tr(lang, "MISS", "МИМО");
  ct(g, 120, 21, 1, c, gx::NOBG, s);
}

inline void drawPlay(gx::Gfx& g, const Game& gm, int lang) {
  float t = (float)gm.tUs / 1e6f;
  g.clear(col::BG);
  sky(g, t);
  trackEdges(g, t);
  ladder(g, t, gm.tUs);
  marks(g, gm, t);
  guide(g, gm, t);
  rider(g, gm);
  flash(g, gm, lang);
  char b[16];
  fmtTime(b, sizeof b, gm.tUs);
  gx::tiny(g, 4, 3, 2, col::CYAN, b);
  snprintf(b, sizeof b, "X%d", gm.combo);
  gx::tiny(g, 120 - gx::tinyW(b, 2) / 2, 3, 2, gm.combo >= 2 ? col::OR : col::GREY, b);
  snprintf(b, sizeof b, "%u", (unsigned)gm.score);
  gx::tiny(g, 236 - gx::tinyW(b, 2), 3, 2, col::CYAN, b);
}

// title: the quiet slope, no marks
inline void drawTitle(gx::Gfx& g, int lang, int bestPct, uint32_t bestScore, int syncMs, uint32_t ms) {
  Game gm;
  float t = 12.0f + ms / 1000.0f * 0.8f;
  gm.tUs = (int64_t)(t * 1e6f);
  g.clear(col::BG);
  sky(g, t);
  trackEdges(g, t);
  rider(g, gm);
  const uint16_t B = col::BG;
  ct(g, 120, 2, 3, col::OR, B, "CARVE");
  ct(g, 120, 28, 1, col::CYAN, gx::NOBG, tr(lang, "snowboard to the beat", "сноуборд в ритм"));
  if ((ms / 500) % 2 == 0) ct(g, 120, 50, 2, col::WHITE, B, tr(lang, "ENTER: RIDE", "ENTER: СТАРТ"));
  ct(g, 120, 72, 1, col::CYAN, B, tr(lang, "steer:  ,  and  /  (arrows)", "руль:  ,  и  /  (стрелки)"));
  ct(g, 120, 82, 1, col::GREY, B, tr(lang, "catch the marks on the beat", "лови метки в такт"));
  char s[64];
  if (bestPct > 0) snprintf(s, sizeof s, tr(lang, "BEST %d%%   %u", "ЛУЧШИЙ %d%%   %u"), bestPct, (unsigned)bestScore);
  else snprintf(s, sizeof s, "%s", tr(lang, "no record yet", "рекорда ещё нет"));
  ct(g, 120, 106, 1, col::OR, B, s);
  snprintf(s, sizeof s, tr(lang, "L: RU/EN   [ ]: sync %+d ms", "L: RU/EN   [ ]: синхр. %+d мс"), syncMs);
  ct(g, 120, 122, 1, col::GREY, B, s);
}

inline void drawDone(gx::Gfx& g, const Game& gm, int lang, int bestPct, uint32_t bestScore, bool record) {
  g.clear(col::BG);
  for (int x = 0; x < 240; x += 3) g.px(x, HZ - 6, col::CYAF);
  ct(g, 120, 4, 1, col::GREY, gx::NOBG, tr(lang, "FINISH", "ФИНИШ"));
  char b[64];
  snprintf(b, sizeof b, "%d%%", gm.hitPercent());
  ct(g, 120, 17, 5, col::OR, gx::NOBG, b);
  ct(g, 120, 60, 1, col::CYAN, gx::NOBG, tr(lang, "perfect hits", "точных попаданий"));
  snprintf(b, sizeof b, tr(lang, "PERFECT %d  GOOD %d  MISS %d", "ТОЧНО %d  ХОРОШО %d  МИМО %d"), gm.perfect, gm.good, gm.miss);
  ct(g, 120, 76, 1, col::WHITE, gx::NOBG, b);
  snprintf(b, sizeof b, tr(lang, "MAX COMBO X%d   SCORE %u", "КОМБО X%d   СЧЕТ %u"), gm.maxCombo, (unsigned)gm.score);
  ct(g, 120, 88, 1, col::WHITE, gx::NOBG, b);
  if (record) ct(g, 120, 103, 1, col::OR, gx::NOBG, tr(lang, "NEW RECORD!", "НОВЫЙ РЕКОРД!"));
  else { snprintf(b, sizeof b, tr(lang, "BEST %d%%   %u", "ЛУЧШИЙ %d%%   %u"), bestPct, (unsigned)bestScore); ct(g, 120, 103, 1, col::GREY, gx::NOBG, b); }
  ct(g, 120, 121, 1, col::GREY, gx::NOBG, tr(lang, "ENTER: again    `: menu", "ENTER: ещё раз    `: меню"));
}

}  // namespace carve
