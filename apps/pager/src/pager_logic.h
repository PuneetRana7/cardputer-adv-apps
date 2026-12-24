// pager: pure logic (no Arduino, no I/O), tested on the host with `pio test -e native`.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <ctype.h>

// ---- priorities --------------------------------------------------------------------------------------------
enum PgPrio { PG_LOW = 0, PG_NORMAL = 1, PG_HIGH = 2, PG_URGENT = 3 };
static const char* const PG_PRIO_NAME[4] = {"LOW", "NORMAL", "HIGH", "URGENT"};

// Case-insensitive; returns -1 for anything unknown (the caller then rejects the message).
inline int pg_prio_parse(const char* s) {
  if (!s) return -1;
  static const char* n[4] = {"low", "normal", "high", "urgent"};
  for (int i = 0; i < 4; i++) {
    const char* a = s; const char* b = n[i];
    while (*a && *b && tolower((unsigned char)*a) == *b) { a++; b++; }
    if (!*a && !*b) return i;
  }
  return -1;
}

// ---- RTTTL -------------------------------------------------------------------------------------------------
struct PgNote { uint16_t hz; uint16_t ms; };   // hz 0 = rest; ms = the whole slot

// Parses "name:d=4,o=5,b=120:8c,8e.,4p,g#6" into notes. Returns the count, 0 on any error.
inline int pg_rtttl_parse(const char* s, PgNote* out, int max) {
  if (!s) return 0;
  const char* p = strchr(s, ':'); if (!p) return 0; p++;
  int d = 4, o = 6, b = 63;
  while (*p && *p != ':') {
    while (*p == ' ' || *p == ',') p++;
    char k = *p; if (!k || k == ':') break;
    if (p[1] != '=') return 0;
    p += 2; int v = 0; bool any = false;
    while (*p >= '0' && *p <= '9') { v = v * 10 + (*p - '0'); p++; any = true; }
    if (!any) return 0;
    if (k == 'd') d = v; else if (k == 'o') o = v; else if (k == 'b') b = v;
  }
  if (*p != ':') return 0;
  p++;
  if (d < 1 || d > 64 || o < 3 || o > 8 || b < 20 || b > 400) return 0;
  long whole = 60000L * 4 / b;                // ms of a whole note
  int n = 0;
  while (*p) {
    while (*p == ' ' || *p == ',') p++;
    if (!*p) break;
    if (n >= max) return 0;
    int dur = 0; bool any = false;
    while (*p >= '0' && *p <= '9') { dur = dur * 10 + (*p - '0'); p++; any = true; }
    if (!any) dur = d;
    if (dur < 1 || dur > 64) return 0;
    int semi;
    switch (tolower((unsigned char)*p)) {
      case 'c': semi = 0; break; case 'd': semi = 2; break; case 'e': semi = 4; break; case 'f': semi = 5; break;
      case 'g': semi = 7; break; case 'a': semi = 9; break; case 'b': semi = 11; break; case 'p': semi = -1; break;
      default: return 0;
    }
    p++;
    if (*p == '#') { if (semi < 0) return 0; semi++; p++; }
    bool dot = false;
    if (*p == '.') { dot = true; p++; }
    int oct = o;
    if (*p >= '0' && *p <= '9') { oct = *p - '0'; p++; if (oct < 3 || oct > 8) return 0; }
    if (*p == '.') { dot = true; p++; }
    long ms = whole / dur; if (dot) ms += ms / 2;
    out[n].ms = (uint16_t)ms;
    if (semi < 0) out[n].hz = 0;
    else { int midi = 12 * (oct + 1) + semi; out[n].hz = (uint16_t)(440.0 * pow(2.0, (midi - 69) / 12.0) + 0.5); }
    n++;
    if (*p && *p != ',' && *p != ' ') return 0;
  }
  return n;
}

// ---- built-in tunes (original, short) -------------------------------------------------------------------
struct PgTune { const char* name; const char* rtttl; };
#define PG_MAX_NOTES 40
#define PG_TUNE_N 10
static const PgTune PG_TUNES[PG_TUNE_N] = {
  {"chime",   "chime:d=8,o=6,b=140:c,e,g,4c7"},
  {"ping",    "ping:d=16,o=7,b=200:e,4b"},
  {"drops",   "drops:d=8,o=6,b=160:g,e,c,p,g5,4e"},
  {"rise",    "rise:d=16,o=5,b=180:c,e,g,c6,e6,g6,2c7"},
  {"knock",   "knock:d=8,o=4,b=120:4c,c,p,4c,c,p,2c"},
  {"tick",    "tick:d=16,o=7,b=240:c,p,c"},
  {"done",    "done:d=8,o=6,b=150:c,g,4e,g,2c7"},
  {"fanfare", "fanfare:d=8,o=5,b=150:g,g,g,2c6,4p,g,4c6,2e6"},
  {"alert",   "alert:d=8,o=6,b=200:a,e,a,e,a,e,4a"},
  {"alarm",   "alarm:d=16,o=6,b=180:a,p,a,p,a,p,e7,p,e7,p,e7,p,a,p,a,p,a"},
};

inline int pg_tune_by_name(const char* name) {
  if (!name) return -1;
  for (int i = 0; i < PG_TUNE_N; i++) if (strcmp(name, PG_TUNES[i].name) == 0) return i;
  return -1;
}

// ---- settings: tune choice, quiet hours ---------------------------------------------------------------
#define PG_MAX_SENDERS 8
struct PgSender { char from[16]; uint8_t tune; };
struct PgSettings {
  uint8_t prioTune[4];        // default tune per priority
  uint8_t volume;             // 0..255
  uint8_t quietOn;            // quiet hours enabled
  uint8_t quietFrom, quietTo; // hours 0..23; from > to wraps past midnight (22 -> 7)
  uint8_t flash;              // flash the screen on a new message
  PgSender senders[PG_MAX_SENDERS];
};

inline void pg_settings_default(PgSettings& s, uint8_t volume) {
  memset(&s, 0, sizeof s);
  s.prioTune[PG_LOW] = 5; s.prioTune[PG_NORMAL] = 0; s.prioTune[PG_HIGH] = 3; s.prioTune[PG_URGENT] = 9;
  s.volume = volume; s.quietOn = 0; s.quietFrom = 22; s.quietTo = 7; s.flash = 1;
}

inline int pg_sender_find(const PgSettings& s, const char* from) {
  for (int i = 0; i < PG_MAX_SENDERS; i++) if (s.senders[i].from[0] && strcmp(s.senders[i].from, from) == 0) return i;
  return -1;
}
// Assigns a tune to a sender; tune < 0 removes the assignment. Returns false if the table is full.
inline bool pg_sender_set(PgSettings& s, const char* from, int tune) {
  int i = pg_sender_find(s, from);
  if (tune < 0) { if (i >= 0) memset(&s.senders[i], 0, sizeof s.senders[i]); return true; }
  if (i < 0) { for (int j = 0; j < PG_MAX_SENDERS; j++) if (!s.senders[j].from[0]) { i = j; break; } }
  if (i < 0) return false;
  snprintf(s.senders[i].from, sizeof s.senders[i].from, "%s", from);
  s.senders[i].tune = (uint8_t)tune;
  return true;
}

// Tune choice: the message's own valid `tune` wins, then the per-sender one, then the priority default.
inline int pg_pick_tune(const PgSettings& s, int prio, const char* from, int msgTune) {
  if (msgTune >= 0 && msgTune < PG_TUNE_N) return msgTune;
  int i = from ? pg_sender_find(s, from) : -1;
  if (i >= 0 && s.senders[i].tune < PG_TUNE_N) return s.senders[i].tune;
  if (prio < 0 || prio > 3) prio = PG_NORMAL;
  return s.prioTune[prio] < PG_TUNE_N ? s.prioTune[prio] : 0;
}

// minuteOfDay < 0 = clock unknown (no quiet hours until a message brings the time).
inline bool pg_is_quiet(const PgSettings& s, int minuteOfDay) {
  if (!s.quietOn || minuteOfDay < 0 || s.quietFrom == s.quietTo) return false;
  int a = s.quietFrom * 60, b = s.quietTo * 60;
  return a < b ? (minuteOfDay >= a && minuteOfDay < b) : (minuteOfDay >= a || minuteOfDay < b);
}
// Sound yes/no: quiet hours silence everything except urgent. Volume 0 is always silent.
inline bool pg_should_sound(const PgSettings& s, int prio, int minuteOfDay) {
  if (s.volume == 0) return false;
  return prio >= PG_URGENT || !pg_is_quiet(s, minuteOfDay);
}
inline bool pg_repeat_due(int prio, bool unread, int secsSince, int repeatS) {
  return repeatS > 0 && prio >= PG_URGENT && unread && secsSince >= repeatS;
}

// ---- text helpers ---------------------------------------------------------------------------------------
// The built-in font is ASCII only: each non-ASCII sequence becomes one '?', control chars become spaces. Truncates.
inline void pg_sanitize(char* dst, int cap, const char* src) {
  int n = 0; bool lastHigh = false;
  for (; src && *src && n < cap - 1; src++) {
    unsigned char c = (unsigned char)*src;
    if (c >= 0x80) { if (!lastHigh) dst[n++] = '?'; lastHigh = true; continue; }
    lastHigh = false;
    dst[n++] = (c < 32) ? ' ' : (char)c;
  }
  dst[n] = 0;
}

// Word-wrap into at most maxLines lines of `cols` chars; fills start offsets and lengths, returns the line count.
inline int pg_wrap(const char* s, int cols, int* start, int* len, int maxLines) {
  int n = 0, i = 0, L = (int)strlen(s);
  while (i < L && n < maxLines) {
    while (i < L && s[i] == ' ') i++;
    if (i >= L) break;
    int end = i + cols;
    if (end >= L) end = L;
    else { int j = end; while (j > i && s[j] != ' ') j--; if (j > i) end = j; }
    start[n] = i; len[n] = end - i;
    while (len[n] > 0 && s[start[n] + len[n] - 1] == ' ') len[n]--;
    n++; i = end;
  }
  return n;
}

// ---- the log: 20 newest messages ------------------------------------------------------------------------
#define PG_LOG_N 20
struct PgMsg { char from[16]; char title[40]; char body[96]; uint8_t prio; uint8_t read; uint16_t pad; uint32_t ts; };
struct PgLog { PgMsg m[PG_LOG_N]; int n; };

inline void pg_log_clear(PgLog& l) { memset(&l, 0, sizeof l); }
// Newest goes to index 0, the oldest falls off the end.
inline void pg_log_push(PgLog& l, const PgMsg& m) {
  int keep = l.n < PG_LOG_N ? l.n : PG_LOG_N - 1;
  memmove(&l.m[1], &l.m[0], sizeof(PgMsg) * keep);
  l.m[0] = m; l.m[0].read = 0;
  l.n = keep + 1;
}
inline int pg_log_unread(const PgLog& l) { int c = 0; for (int i = 0; i < l.n; i++) if (!l.m[i].read) c++; return c; }
// Index of the oldest unread message, or -1.
inline int pg_log_oldest_unread(const PgLog& l) { for (int i = l.n - 1; i >= 0; i--) if (!l.m[i].read) return i; return -1; }
