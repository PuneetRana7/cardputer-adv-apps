// Pure logic of the "days" counter app: elapsed/remaining time, calendar differences, milestones,
// counter (de)serialisation, the inertial date drum and tilt mapping. No Arduino dependencies.
#pragma once
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "civil.h"

namespace dl {

struct Span { int64_t total; int days, h, m, s; };
inline Span split(int64_t secs) {
  Span p; p.total = secs; int64_t a = secs < 0 ? -secs : secs;
  p.days = (int)(a / 86400); p.h = (int)(a % 86400 / 3600); p.m = (int)(a % 3600 / 60); p.s = (int)(a % 60); return p;
}

struct Ymd { int y, m, d; };
// date + n months; the day is clamped to the end of the target month (Jan 31 + 1 month = Feb 28/29)
inline Ymd addMonths(Ymd a, int n) {
  int t = a.y * 12 + (a.m - 1) + n; Ymd r; r.y = t / 12; r.m = t % 12 + 1;
  int dim = cv::daysInMonth(r.y, r.m); r.d = a.d < dim ? a.d : dim; return r;
}
// calendar difference a -> b (a <= b) as years, months, days
inline void ymdDiff(Ymd a, Ymd b, int* years, int* months, int* days) {
  int m = (b.y - a.y) * 12 + (b.m - a.m); if (b.d < a.d) m--;
  if (m < 0) m = 0;
  Ymd anchor = addMonths(a, m);
  *days = cv::daysFromCivil(b.y, b.m, b.d) - cv::daysFromCivil(anchor.y, anchor.m, anchor.d);
  *years = m / 12; *months = m % 12;
}

// ---- milestones (in days): 1 7 14 30 60 90 100 180 365 500 730 1000, then every 365 ----
inline int nextMilestone(int days) {
  static const int B[] = {1, 7, 14, 30, 60, 90, 100, 180, 365, 500, 730, 1000};
  int best = (days / 365 + 1) * 365;                        // next whole year
  for (int m : B) if (m > days && m < best) best = m;
  return best;
}
// highest milestone m with prev < m <= now, or 0
inline int milestoneCrossed(int prev, int now) {
  int hit = 0, m = nextMilestone(prev);
  while (m <= now) { hit = m; m = nextMilestone(m); }
  return hit;
}

// ---- counter ----
struct Counter {
  char name[21]; uint8_t icon, mode;           // mode 0 = since the date, 1 = until the date
  int16_t y; uint8_t mo, d, hh, mi;
  uint32_t cel, best;                           // last celebrated milestone (days), best streak (days)
  int64_t when() const { return cv::naive(y, mo, d, hh, mi, 0); }
};
inline void cleanName(const char* in, char* out) {
  int k = 0; for (; in[k] && k < 20; k++) out[k] = (in[k] == '|' || in[k] == '\n' || in[k] == '\r') ? ' ' : in[k]; out[k] = 0;
}
inline void formatCounter(const Counter& c, char* out, int n) {
  snprintf(out, n, "%s|%d|%d|%04d%02d%02d%02d%02d|%lu|%lu", c.name, c.icon, c.mode, c.y, c.mo, c.d, c.hh, c.mi, (unsigned long)c.cel, (unsigned long)c.best);
}
inline bool parseCounter(const char* s, Counter* c) {
  const char* b = strchr(s, '|'); if (!b || b - s > 20 || b == s) return false;
  memset(c, 0, sizeof *c); memcpy(c->name, s, b - s);
  int icon, mode; char dt[16]; unsigned long cel, best;
  if (sscanf(b + 1, "%d|%d|%12[0-9]|%lu|%lu", &icon, &mode, dt, &cel, &best) != 5 || strlen(dt) != 12) return false;
  int y, mo, d, hh, mi; if (sscanf(dt, "%4d%2d%2d%2d%2d", &y, &mo, &d, &hh, &mi) != 5) return false;
  if (mo < 1 || mo > 12 || d < 1 || d > cv::daysInMonth(y, mo) || hh > 23 || mi > 59 || icon < 0 || icon > 5 || (mode != 0 && mode != 1)) return false;
  c->icon = icon; c->mode = mode; c->y = y; c->mo = mo; c->d = d; c->hh = hh; c->mi = mi; c->cel = cel; c->best = best; return true;
}
// whole days since/until `now` (naive local seconds); negative = not yet reached / already passed
inline int64_t elapsed(const Counter& c, int64_t now) { return c.mode == 0 ? now - c.when() : c.when() - now; }

// ---- date drum (inertia, snap, clicks) ----
inline int dayClamp(int y, int m, int d) { int dim = cv::daysInMonth(y, m); return d > dim ? dim : d; }

struct Drum {
  float pos = 0, vel = 0; int lo = 0, hi = 0; bool wrap = false;
  void setup(int l, int h, bool w, int v) { lo = l; hi = h; wrap = w; pos = (float)v; vel = 0; }
  int value() const {
    int r = (int)lroundf(pos);
    if (wrap) { int n = hi - lo + 1; return lo + (((r - lo) % n) + n) % n; }
    return r < lo ? lo : (r > hi ? hi : r);
  }
  void kick(float v) { vel += v; }
  // advance by dt seconds. drive != 0: tilt-driven speed (rows/s). Returns the number of detent clicks passed.
  int step(float dt, float drive) {
    int before = (int)lroundf(pos);
    float k;
    if (drive != 0) { k = dt * 8; if (k > 1) k = 1; vel += (drive - vel) * k; }
    else {
      vel *= expf(-dt * 2.5f);
      if (fabsf(vel) < 2.0f) {   // slow enough: fall into the nearest detent
        vel *= expf(-dt * 12);
        k = dt * 12; if (k > 1) k = 1; pos += (roundf(pos) - pos) * k;
        if (fabsf(vel) < 0.02f && fabsf(roundf(pos) - pos) < 0.003f) { vel = 0; pos = roundf(pos); }
      }
    }
    pos += vel * dt;
    if (!wrap) { if (pos < lo) { pos = (float)lo; vel = 0; } if (pos > hi) { pos = (float)hi; vel = 0; } }
    int d = (int)lroundf(pos) - before; return d < 0 ? -d : d;
  }
  bool settled() const { return vel == 0 && pos == roundf(pos); }
};

// board tilt (acceleration along the chosen axis in g) -> drum speed in rows per second; dead zone around level
inline float tiltVel(float a) {
  const float dead = 0.12f, gain = 40.0f, vmax = 20.0f;
  float m = fabsf(a); if (m <= dead) return 0;
  float v = (m - dead) * gain; if (v > vmax) v = vmax; return a < 0 ? -v : v;
}

}  // namespace dl
