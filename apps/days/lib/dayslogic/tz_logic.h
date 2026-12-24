// POSIX TZ strings (with DST rules) and a built-in table of cities. No Arduino dependencies.
// Supported: "EST5EDT,M3.2.0,M11.1.0", "CET-1CEST,M3.5.0,M10.5.0/3", "<-03>3", "<+0545>-5:45",
// southern-hemisphere rules (start after end), rule times like /24 or /-1. Not supported: Jn and n day rules.
#pragma once
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <stdio.h>
#include "civil.h"

namespace tz {

struct Rule { int m, w, d; int secs; };           // Mm.w.d/time (time in seconds after local midnight)
struct Tz { bool ok = false; int stdOff = 0, dstOff = 0; bool hasDst = false; Rule start, end; };  // offsets: seconds EAST of UTC

inline bool skipName(const char*& p) {
  if (*p == '<') { while (*p && *p != '>') p++; if (*p != '>') return false; p++; return true; }
  int n = 0; while (isalpha((unsigned char)*p)) { p++; n++; } return n >= 3;
}
// [+-]hh[:mm[:ss]] -> seconds
inline bool parseHms(const char*& p, int* out) {
  int sign = 1; if (*p == '+') p++; else if (*p == '-') { sign = -1; p++; }
  if (!isdigit((unsigned char)*p)) return false;
  int v[3] = {0, 0, 0}, k = 0;
  while (k < 3) { v[k++] = (int)strtol(p, (char**)&p, 10); if (*p == ':' && k < 3) p++; else break; }
  *out = sign * (v[0] * 3600 + v[1] * 60 + v[2]); return true;
}
inline bool parseRule(const char*& p, Rule* r) {
  if (*p != 'M') return false; p++;
  r->m = (int)strtol(p, (char**)&p, 10); if (*p++ != '.') return false;
  r->w = (int)strtol(p, (char**)&p, 10); if (*p++ != '.') return false;
  r->d = (int)strtol(p, (char**)&p, 10);
  r->secs = 7200;
  if (*p == '/') { p++; if (!parseHms(p, &r->secs)) return false; }
  return r->m >= 1 && r->m <= 12 && r->w >= 1 && r->w <= 5 && r->d >= 0 && r->d <= 6;
}
inline Tz parse(const char* s) {
  Tz t; const char* p = s;
  if (!skipName(p)) return t;
  int off; if (!parseHms(p, &off)) return t;
  t.stdOff = -off;
  if (*p) {
    if (!skipName(p)) return t;
    t.dstOff = t.stdOff + 3600;
    if (*p && *p != ',') { if (!parseHms(p, &off)) return t; t.dstOff = -off; }
    if (*p != ',') return t;
    p++; if (!parseRule(p, &t.start)) return t;
    if (*p++ != ',') return t;
    if (!parseRule(p, &t.end)) return t;
    if (*p) return t;
    t.hasDst = true;
  }
  t.ok = true; return t;
}

// local naive seconds of the rule's moment in year y
inline int64_t ruleLocal(const Rule& r, int y) {
  int32_t first = cv::daysFromCivil(y, r.m, 1);
  int dom = 1 + (r.d - cv::weekday(first) + 7) % 7 + (r.w - 1) * 7;
  while (dom > cv::daysInMonth(y, r.m)) dom -= 7;
  return (int64_t)(first + dom - 1) * 86400 + r.secs;
}

// UTC offset (seconds east) at the UTC instant `utc`; *dst tells whether DST is in effect.
inline int offsetAt(const Tz& t, int64_t utc, bool* dst = nullptr) {
  bool d = false;
  if (t.hasDst) {
    int y, m, dd; cv::civilFromDays((int32_t)cv::floorDiv(utc + t.stdOff, 86400), &y, &m, &dd);
    int64_t s = ruleLocal(t.start, y) - t.stdOff;   // start: expressed in standard time
    int64_t e = ruleLocal(t.end, y) - t.dstOff;     // end: expressed in daylight time
    d = s < e ? (utc >= s && utc < e) : (utc >= s || utc < e);
  }
  if (dst) *dst = d;
  return d ? t.dstOff : t.stdOff;
}

// local naive seconds -> UTC (ambiguous hour in autumn resolves to the first, DST, occurrence)
inline int64_t localToUtc(const Tz& t, int64_t local) {
  int64_t a = local - t.stdOff, b = local - (t.hasDst ? t.dstOff : t.stdOff);
  if (offsetAt(t, b) == (t.hasDst ? t.dstOff : t.stdOff)) return b;
  return a;
}

struct City { const char* name; const char* tz; };
static const City CITIES[] = {
  {"UTC", "UTC0"}, {"REYKJAVIK", "GMT0"}, {"LONDON", "GMT0BST,M3.5.0/1,M10.5.0"}, {"DUBLIN", "GMT0IST,M3.5.0/1,M10.5.0"},
  {"LISBON", "WET0WEST,M3.5.0/1,M10.5.0"}, {"MADRID", "CET-1CEST,M3.5.0,M10.5.0/3"}, {"PARIS", "CET-1CEST,M3.5.0,M10.5.0/3"},
  {"BERLIN", "CET-1CEST,M3.5.0,M10.5.0/3"}, {"ROME", "CET-1CEST,M3.5.0,M10.5.0/3"}, {"AMSTERDAM", "CET-1CEST,M3.5.0,M10.5.0/3"},
  {"WARSAW", "CET-1CEST,M3.5.0,M10.5.0/3"}, {"STOCKHOLM", "CET-1CEST,M3.5.0,M10.5.0/3"}, {"ATHENS", "EET-2EEST,M3.5.0/3,M10.5.0/4"},
  {"HELSINKI", "EET-2EEST,M3.5.0/3,M10.5.0/4"}, {"KYIV", "EET-2EEST,M3.5.0/3,M10.5.0/4"}, {"CAIRO", "EET-2EEST,M4.5.5/0,M10.5.4/24"},
  {"ISTANBUL", "<+03>-3"}, {"MOSCOW", "MSK-3"}, {"NAIROBI", "EAT-3"}, {"LAGOS", "WAT-1"}, {"JOHANNESBURG", "SAST-2"},
  {"DUBAI", "<+04>-4"}, {"TEHRAN", "<+0330>-3:30"}, {"KARACHI", "PKT-5"}, {"DELHI", "IST-5:30"}, {"KATHMANDU", "<+0545>-5:45"},
  {"DHAKA", "<+06>-6"}, {"BANGKOK", "<+07>-7"}, {"JAKARTA", "WIB-7"}, {"SINGAPORE", "<+08>-8"}, {"HONG KONG", "HKT-8"},
  {"SHANGHAI", "CST-8"}, {"SEOUL", "KST-9"}, {"TOKYO", "JST-9"}, {"BRISBANE", "AEST-10"}, {"SYDNEY", "AEST-10AEDT,M10.1.0,M4.1.0/3"},
  {"AUCKLAND", "NZST-12NZDT,M9.5.0,M4.1.0/3"}, {"HONOLULU", "HST10"}, {"ANCHORAGE", "AKST9AKDT,M3.2.0,M11.1.0"},
  {"LOS ANGELES", "PST8PDT,M3.2.0,M11.1.0"}, {"DENVER", "MST7MDT,M3.2.0,M11.1.0"}, {"PHOENIX", "MST7"},
  {"CHICAGO", "CST6CDT,M3.2.0,M11.1.0"}, {"MEXICO CITY", "CST6"}, {"NEW YORK", "EST5EDT,M3.2.0,M11.1.0"},
  {"TORONTO", "EST5EDT,M3.2.0,M11.1.0"}, {"BOGOTA", "<-05>5"}, {"SANTIAGO", "<-04>4<-03>,M9.1.6/24,M4.1.6/24"},
  {"SAO PAULO", "<-03>3"}, {"BUENOS AIRES", "<-03>3"},
};
static const int N_CITIES = sizeof(CITIES) / sizeof(CITIES[0]);

inline bool prefixCI(const char* s, const char* pre) {
  while (*pre) { if (toupper((unsigned char)*s) != toupper((unsigned char)*pre)) return false; s++; pre++; }
  return true;
}
// first city whose name starts with `q` (case-insensitive), or -1
inline int findCity(const char* q) { if (!*q) return -1; for (int i = 0; i < N_CITIES; i++) if (prefixCI(CITIES[i].name, q)) return i; return -1; }

// "+5H", "-3H30", "0H" : difference city - home in seconds
inline void fmtDiff(int secs, char* out, int n) {
  int a = secs < 0 ? -secs : secs, h = a / 3600, m = a % 3600 / 60;
  if (secs == 0) snprintf(out, n, "0H");
  else if (m) snprintf(out, n, "%c%dH%02d", secs < 0 ? '-' : '+', h, m);
  else snprintf(out, n, "%c%dH", secs < 0 ? '-' : '+', h);
}
inline bool isDay(int hour) { return hour >= 6 && hour < 18; }

}  // namespace tz
