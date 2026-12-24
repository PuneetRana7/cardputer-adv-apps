// Version strings "1", "1.2", "1.2.10", "1.2.3.4" (digits and dots only) and their comparison.
#pragma once
#include <stdint.h>
#include <string>

namespace lc {

// true when `v` is 1..4 numeric parts of 1..6 digits each
inline bool validVersion(const std::string& v) {
  if (v.empty() || v.size() > 31) return false;
  int parts = 1, digits = 0;
  for (char c : v) {
    if (c == '.') { if (!digits) return false; parts++; digits = 0; }
    else if (c >= '0' && c <= '9') { if (++digits > 6) return false; }
    else return false;
  }
  return digits > 0 && parts <= 4;
}

// <0 if a<b, 0 if equal, >0 if a>b. Missing parts count as 0 ("1.2" == "1.2.0"). Invalid strings compare as 0.0.0.0.
inline int cmpVersion(const std::string& a, const std::string& b) {
  auto parse = [](const std::string& s, int out[4]) {
    for (int i = 0; i < 4; i++) out[i] = 0;
    if (!validVersion(s)) return;
    int i = 0, cur = 0;
    for (char c : s) { if (c == '.') { out[i++] = cur; cur = 0; } else cur = cur * 10 + (c - '0'); }
    out[i] = cur;
  };
  int x[4], y[4]; parse(a, x); parse(b, y);
  for (int i = 0; i < 4; i++) if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1;
  return 0;
}

}  // namespace lc
