// pomodoro: pure logic (timer, stand-up detector, statistics, CSV, JSON, dates). No Arduino. Tested with `pio test -e native`.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

// ---- settings --------------------------------------------------------------------------------------------
struct PmCfg {
  uint8_t work, shortB, longB, every;     // minutes, minutes, minutes, sessions before the long break
  uint8_t autoNext;                       // start the next phase by itself
  uint8_t stand;                          // IMU stand-up check during breaks
  uint8_t volume;                         // 0..255
};
inline void pm_cfg_default(PmCfg& c, int work, int sh, int lg, int every, int vol) {
  c.work = work; c.shortB = sh; c.longB = lg; c.every = every; c.autoNext = 1; c.stand = 0; c.volume = vol;
}
inline int pm_clamp(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline void pm_cfg_fix(PmCfg& c) {
  c.work = pm_clamp(c.work, 1, 120); c.shortB = pm_clamp(c.shortB, 1, 60); c.longB = pm_clamp(c.longB, 1, 90);
  c.every = pm_clamp(c.every, 2, 12);
}

// ---- timer -----------------------------------------------------------------------------------------------
enum PmPhase { PM_WORK = 0, PM_SHORT = 1, PM_LONG = 2 };
enum PmEvent { PM_NONE = 0, PM_WORK_DONE = 1, PM_BREAK_DONE = 2 };

struct PmTimer {
  uint8_t phase;
  bool running;
  uint8_t sessions;            // work sessions finished in this cycle (0..every-1)
  int32_t remMs;               // time left in this phase
};
inline int32_t pm_phase_ms(const PmCfg& c, int phase) {
  return 60000L * (phase == PM_WORK ? c.work : (phase == PM_SHORT ? c.shortB : c.longB));
}
inline void pm_reset(PmTimer& t, const PmCfg& c) { t.phase = PM_WORK; t.running = false; t.sessions = 0; t.remMs = pm_phase_ms(c, PM_WORK); }
inline void pm_toggle(PmTimer& t) { t.running = !t.running; }
inline int pm_total_ms(const PmTimer& t, const PmCfg& c) { return pm_phase_ms(c, t.phase); }

// Advance by dtMs while running. When a phase finishes, switches to the next one (running only if autoNext) and
// returns what finished. Time left over after the end is discarded: a phase always starts with its full length.
inline PmEvent pm_tick(PmTimer& t, const PmCfg& c, uint32_t dtMs) {
  if (!t.running) return PM_NONE;
  t.remMs -= (int32_t)dtMs;
  if (t.remMs > 0) return PM_NONE;
  PmEvent ev;
  if (t.phase == PM_WORK) {
    ev = PM_WORK_DONE; t.sessions++;
    if (t.sessions >= c.every) { t.phase = PM_LONG; t.sessions = 0; } else t.phase = PM_SHORT;
  } else { ev = PM_BREAK_DONE; t.phase = PM_WORK; }
  t.remMs = pm_phase_ms(c, t.phase);
  t.running = c.autoNext != 0;
  return ev;
}
// Skip the current phase without counting it as finished work.
inline void pm_skip(PmTimer& t, const PmCfg& c) {
  if (t.phase == PM_WORK) t.phase = PM_SHORT; else t.phase = PM_WORK;
  t.remMs = pm_phase_ms(c, t.phase);
}
// After a change of durations: a stopped (idle or paused) timer restarts the current phase with the new length;
// a running one is left alone until its phase ends.
inline void pm_apply_cfg(PmTimer& t, const PmCfg& c) {
  if (!t.running) t.remMs = pm_phase_ms(c, t.phase);
  if (t.sessions >= c.every) t.sessions = 0;
}
// "25:00"; rounds up so the last second shows 00:01 and not 00:00.
inline void pm_fmt(int32_t remMs, char* out, size_t n) {
  if (remMs < 0) remMs = 0;
  int s = (remMs + 999) / 1000;
  snprintf(out, n, "%02d:%02d", s / 60, s % 60);
}

// ---- stand-up detector (IMU) -----------------------------------------------------------------------------
// Feed the acceleration magnitude in milli-g at a steady rate (about 10..20 Hz). A resting board sits at ~1000 mg and
// barely moves; picking it up or walking with it makes it deviate from its own slow baseline. Enough motion = "stood up".
struct PmStand { int32_t base; int32_t motion; bool stood; bool init; };
#define PM_STAND_DEV_MG   120     // deviation that counts as motion
#define PM_STAND_NEED     6000    // accumulated deviation (about 3 s of clear motion at 15 Hz)
inline void pm_stand_reset(PmStand& s) { s.base = 1000; s.motion = 0; s.stood = false; s.init = false; }
inline void pm_stand_feed(PmStand& s, int32_t mg) {
  if (!s.init) { s.base = mg; s.init = true; return; }
  int32_t dev = mg > s.base ? mg - s.base : s.base - mg;
  s.base = (s.base * 15 + mg) / 16;
  if (dev >= PM_STAND_DEV_MG) { s.motion += dev; if (s.motion >= PM_STAND_NEED) s.stood = true; }
  else if (s.motion > 0) s.motion -= s.motion / 64 + 1;     // slow decay: scattered bumps must not add up forever
}

// ---- dates (days since 1970-01-01, proleptic Gregorian) --------------------------------------------------
inline int32_t pm_days_from_civil(int y, int m, int d) {
  y -= m <= 2; int era = (y >= 0 ? y : y - 399) / 400; unsigned yoe = (unsigned)(y - era * 400);
  unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1; unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (int)doe - 719468;
}
inline void pm_civil_from_days(int32_t z, int* y, int* m, int* d) {
  z += 719468; int era = (z >= 0 ? z : z - 146096) / 146097; unsigned doe = (unsigned)(z - era * 146097);
  unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365; int yy = (int)yoe + era * 400;
  unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100); unsigned mp = (5 * doy + 2) / 153;
  *d = doy - (153 * mp + 2) / 5 + 1; *m = mp < 10 ? mp + 3 : mp - 9; *y = yy + (*m <= 2);
}
// Valid calendar date? (used for typed YYYYMMDD)
inline bool pm_date_ok(int y, int m, int d) {
  if (y < 2020 || y > 2100 || m < 1 || m > 12 || d < 1) return false;
  int y2, m2, d2; pm_civil_from_days(pm_days_from_civil(y, m, d), &y2, &m2, &d2);
  return y2 == y && m2 == m && d2 == d;
}
inline int pm_weekday(int32_t day) { return (int)(((day % 7) + 7 + 4) % 7); }   // 0 = Sunday (1970-01-01 was a Thursday)

// ---- statistics ------------------------------------------------------------------------------------------
#define PS_DAYS 60
#define PS_TASKS 12
struct PsDay  { uint16_t day; uint16_t count; uint16_t minutes; uint8_t stands; uint8_t pad; };   // day = days since 1970
struct PsTask { char name[20]; uint16_t count; uint16_t pad; uint32_t minutes; };
struct PsStats { PsDay days[PS_DAYS]; int nDays; PsTask tasks[PS_TASKS]; int nTasks; };

inline void ps_clear(PsStats& s) { memset(&s, 0, sizeof s); }

inline PsDay* ps_day_slot(PsStats& s, int32_t day) {
  if (s.nDays > 0 && s.days[s.nDays - 1].day == day) return &s.days[s.nDays - 1];
  for (int i = 0; i < s.nDays; i++) if (s.days[i].day == day) return &s.days[i];
  if (s.nDays == PS_DAYS) { memmove(&s.days[0], &s.days[1], sizeof(PsDay) * (PS_DAYS - 1)); s.nDays--; }
  // keep ascending order (a clock that went back is rare; insert in place)
  int at = s.nDays; while (at > 0 && s.days[at - 1].day > day) at--;
  memmove(&s.days[at + 1], &s.days[at], sizeof(PsDay) * (s.nDays - at));
  memset(&s.days[at], 0, sizeof(PsDay)); s.days[at].day = (uint16_t)day; s.nDays++;
  return &s.days[at];
}
inline void ps_task_name(char* dst, size_t cap, const char* src) {     // trim, ASCII only, no commas/quotes (CSV-safe)
  while (*src == ' ') src++;
  size_t n = 0;
  for (; *src && n < cap - 1; src++) { unsigned char c = (unsigned char)*src; dst[n++] = (c < 32 || c >= 127 || c == ',' || c == '"') ? ' ' : (char)c; }
  while (n > 0 && dst[n - 1] == ' ') n--;
  dst[n] = 0;
  if (!dst[0]) snprintf(dst, cap, "-");
}
// Record a finished work session. Returns false only if the task table is full and the task is new (the day is still counted).
inline bool ps_record(PsStats& s, int32_t day, const char* task, int minutes) {
  PsDay* d = ps_day_slot(s, day); d->count++; d->minutes += minutes;
  char nm[20]; ps_task_name(nm, sizeof nm, task);
  for (int i = 0; i < s.nTasks; i++) if (strcmp(s.tasks[i].name, nm) == 0) { s.tasks[i].count++; s.tasks[i].minutes += minutes; return true; }
  if (s.nTasks >= PS_TASKS) return false;
  PsTask& t = s.tasks[s.nTasks++]; snprintf(t.name, sizeof t.name, "%s", nm); t.count = 1; t.minutes = minutes;
  return true;
}
inline void ps_stand_done(PsStats& s, int32_t day) { PsDay* d = ps_day_slot(s, day); if (d->stands < 255) d->stands++; }
inline int ps_count_on(const PsStats& s, int32_t day) { for (int i = 0; i < s.nDays; i++) if (s.days[i].day == day) return s.days[i].count; return 0; }
inline int ps_minutes_on(const PsStats& s, int32_t day) { for (int i = 0; i < s.nDays; i++) if (s.days[i].day == day) return s.days[i].minutes; return 0; }
// Sessions in the 7 days ending today.
inline int ps_week(const PsStats& s, int32_t today) { int c = 0; for (int k = 0; k < 7; k++) c += ps_count_on(s, today - k); return c; }
// Consecutive days with at least one session. Today not done yet does not break the streak: it counts from yesterday.
inline int ps_streak(const PsStats& s, int32_t today) {
  int32_t d = ps_count_on(s, today) > 0 ? today : today - 1;
  int n = 0; while (ps_count_on(s, d) > 0) { n++; d--; }
  return n;
}
// Index of the task with the most sessions not yet listed (rank 0 = top); -1 if none. Ties: more minutes, then earlier.
inline int ps_top_task(const PsStats& s, int rank) {
  bool used[PS_TASKS] = {false}; int best = -1;
  for (int r = 0; r <= rank; r++) {
    best = -1;
    for (int i = 0; i < s.nTasks; i++) {
      if (used[i]) continue;
      if (best < 0 || s.tasks[i].count > s.tasks[best].count || (s.tasks[i].count == s.tasks[best].count && s.tasks[i].minutes > s.tasks[best].minutes)) best = i;
    }
    if (best < 0) return -1;
    used[best] = true;
  }
  return best;
}

// ---- CSV -------------------------------------------------------------------------------------------------
inline int ps_csv_days(const PsStats& s, char* out, size_t cap) {
  int n = snprintf(out, cap, "date,sessions,minutes,stand_breaks\n");
  for (int i = 0; i < s.nDays && n < (int)cap - 40; i++) {
    int y, m, d; pm_civil_from_days(s.days[i].day, &y, &m, &d);
    n += snprintf(out + n, cap - n, "%04d-%02d-%02d,%u,%u,%u\n", y, m, d, s.days[i].count, s.days[i].minutes, s.days[i].stands);
  }
  return n;
}
inline int ps_csv_tasks(const PsStats& s, char* out, size_t cap) {
  int n = snprintf(out, cap, "task,sessions,minutes\n");
  for (int i = 0; i < s.nTasks && n < (int)cap - 60; i++) n += snprintf(out + n, cap - n, "%s,%u,%lu\n", s.tasks[i].name, s.tasks[i].count, (unsigned long)s.tasks[i].minutes);
  return n;
}
// One line for the append-only log on the SD card.
inline int ps_csv_event(char* out, size_t cap, int32_t day, int minuteOfDay, const char* task, int minutes) {
  int y, m, d; pm_civil_from_days(day, &y, &m, &d); char nm[20]; ps_task_name(nm, sizeof nm, task);
  if (minuteOfDay < 0) return snprintf(out, cap, "%04d-%02d-%02d,,%s,%d\n", y, m, d, nm, minutes);
  return snprintf(out, cap, "%04d-%02d-%02d,%02d:%02d,%s,%d\n", y, m, d, minuteOfDay / 60, minuteOfDay % 60, nm, minutes);
}

// ---- host JSON -------------------------------------------------------------------------------------------
inline int pm_json_escape(char* out, size_t cap, const char* s) {     // quotes, backslashes, controls; always NUL-terminated
  size_t n = 0;
  for (; *s && n + 7 < cap; s++) {
    unsigned char c = (unsigned char)*s;
    if (c == '"' || c == '\\') { out[n++] = '\\'; out[n++] = (char)c; }
    else if (c < 32) n += snprintf(out + n, cap - n, "\\u%04x", c);
    else out[n++] = (char)c;
  }
  out[n] = 0; return (int)n;
}
// {"event":"pomodoro_done","task":"...","min":25,"today":3}
inline int pm_json_done(char* out, size_t cap, const char* task, int minutes, int today) {
  char t[48]; pm_json_escape(t, sizeof t, task);
  return snprintf(out, cap, "{\"event\":\"pomodoro_done\",\"task\":\"%s\",\"min\":%d,\"today\":%d}", t, minutes, today);
}
inline int pm_json_stats(char* out, size_t cap, const PsStats& s, int32_t today, int minutesToday) {
  return snprintf(out, cap, "{\"event\":\"stats\",\"today\":%d,\"min_today\":%d,\"week\":%d,\"streak\":%d}",
                  ps_count_on(s, today), minutesToday, ps_week(s, today), ps_streak(s, today));
}
