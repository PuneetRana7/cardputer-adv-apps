// Minimal JSON reader for the catalog and the app manifests (objects, arrays, strings, numbers, bools, null).
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

namespace lc {
namespace json {

enum Type : uint8_t { NUL, BOOL, NUM, STR, ARR, OBJ };

struct Val {
  Type t = NUL;
  bool b = false;
  double n = 0;
  std::string s;
  std::vector<std::string> keys;   // OBJ
  std::vector<Val> items;          // OBJ values / ARR elements

  const Val* get(const char* key) const {
    if (t != OBJ) return nullptr;
    for (size_t i = 0; i < keys.size(); i++) if (keys[i] == key) return &items[i];
    return nullptr;
  }
  std::string str(const char* key, const char* def = "") const { const Val* v = get(key); return v && v->t == STR ? v->s : def; }
  double num(const char* key, double def = 0) const { const Val* v = get(key); return v && v->t == NUM ? v->n : def; }
};

struct Parser {
  const char* p; const char* e; bool ok = true;
  void ws() { while (p < e && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) p++; }
  bool fail() { ok = false; return false; }
  static void utf8(std::string& o, uint32_t c) {
    if (c < 0x80) o += (char)c;
    else if (c < 0x800) { o += (char)(0xC0 | (c >> 6)); o += (char)(0x80 | (c & 63)); }
    else if (c < 0x10000) { o += (char)(0xE0 | (c >> 12)); o += (char)(0x80 | ((c >> 6) & 63)); o += (char)(0x80 | (c & 63)); }
    else { o += (char)(0xF0 | (c >> 18)); o += (char)(0x80 | ((c >> 12) & 63)); o += (char)(0x80 | ((c >> 6) & 63)); o += (char)(0x80 | (c & 63)); }
  }
  bool hex4(uint32_t& v) {
    if (e - p < 4) return false;
    v = 0;
    for (int i = 0; i < 4; i++) {
      char c = *p++; int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
      if (d < 0) return false;
      v = v * 16 + d;
    }
    return true;
  }
  bool string(std::string& o) {
    if (p >= e || *p != '"') return fail();
    p++;
    while (p < e && *p != '"') {
      unsigned char c = *p++;
      if (c < 0x20) return fail();
      if (c != '\\') { o += (char)c; continue; }
      if (p >= e) return fail();
      char x = *p++;
      switch (x) {
        case '"': o += '"'; break; case '\\': o += '\\'; break; case '/': o += '/'; break;
        case 'b': o += '\b'; break; case 'f': o += '\f'; break; case 'n': o += '\n'; break; case 'r': o += '\r'; break; case 't': o += '\t'; break;
        case 'u': {
          uint32_t u; if (!hex4(u)) return fail();
          if (u >= 0xD800 && u < 0xDC00 && e - p >= 6 && p[0] == '\\' && p[1] == 'u') {
            p += 2; uint32_t lo; if (!hex4(lo) || lo < 0xDC00 || lo > 0xDFFF) return fail();
            u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00);
          }
          utf8(o, u); break;
        }
        default: return fail();
      }
    }
    if (p >= e) return fail();
    p++;
    return true;
  }
  bool value(Val& v, int depth) {
    if (depth > 12) return fail();
    ws();
    if (p >= e) return fail();
    char c = *p;
    if (c == '{') {
      v.t = OBJ; p++; ws();
      if (p < e && *p == '}') { p++; return true; }
      for (;;) {
        ws(); std::string k; if (!string(k)) return false;
        ws(); if (p >= e || *p != ':') return fail(); p++;
        v.items.emplace_back(); v.keys.push_back(k);
        if (!value(v.items.back(), depth + 1)) return false;
        ws(); if (p >= e) return fail();
        if (*p == ',') { p++; continue; }
        if (*p == '}') { p++; return true; }
        return fail();
      }
    }
    if (c == '[') {
      v.t = ARR; p++; ws();
      if (p < e && *p == ']') { p++; return true; }
      for (;;) {
        v.items.emplace_back();
        if (!value(v.items.back(), depth + 1)) return false;
        ws(); if (p >= e) return fail();
        if (*p == ',') { p++; continue; }
        if (*p == ']') { p++; return true; }
        return fail();
      }
    }
    if (c == '"') { v.t = STR; return string(v.s); }
    if (e - p >= 4 && !strncmp(p, "true", 4)) { v.t = BOOL; v.b = true; p += 4; return true; }
    if (e - p >= 5 && !strncmp(p, "false", 5)) { v.t = BOOL; v.b = false; p += 5; return true; }
    if (e - p >= 4 && !strncmp(p, "null", 4)) { v.t = NUL; p += 4; return true; }
    if (c == '-' || (c >= '0' && c <= '9')) {
      char* end; std::string tmp(p, (size_t)(e - p > 40 ? 40 : e - p));
      v.n = strtod(tmp.c_str(), &end);
      if (end == tmp.c_str()) return fail();
      v.t = NUM; p += end - tmp.c_str(); return true;
    }
    return fail();
  }
};

inline bool parse(const std::string& text, Val& out) {
  Parser ps; ps.p = text.data(); ps.e = text.data() + text.size();
  if (!ps.value(out, 0)) return false;
  ps.ws();
  return ps.ok && ps.p == ps.e;
}

}  // namespace json
}  // namespace lc
