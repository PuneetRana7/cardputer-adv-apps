// Catalog (catalog.json from the server) and app manifests (/apps/<id>.json on the card): parsing and update status.
//   {"schema":1,"apps":[{"id":"coinflip","name":{"ru":"..","en":".."},"desc":{"ru":"..","en":".."},
//     "version":"1.0.0","size":123456,"sha256":"<64 hex>","sig":"<128 hex>","url":"https://.../coinflip.bin","cat":"games"}],
//    "categories":[{"id":"games","name":{"ru":"Игры","en":"Games"}}]}
// "cat" and "categories" are optional: an app without a category goes to "other", the order and names of the categories
// come from "categories" (missing ones fall back to the names built into the launcher, see install.h).
#pragma once
#include <stdint.h>
#include <string>
#include <vector>
#include "json.h"
#include "hex.h"
#include "version.h"

namespace lc {

constexpr uint32_t kMaxAppSize = 0x380000;   // ota_0 size, see partitions.csv

struct AppInfo {
  std::string id, nameRu, nameEn, descRu, descEn, version, sha256, sig, url;
  std::string cat;              // category id from the catalog ("" = other); not part of the signature
  uint32_t size = 0;
  const std::string& name(int lang) const { return lang ? (nameEn.empty() ? id : nameEn) : (nameRu.empty() ? (nameEn.empty() ? id : nameEn) : nameRu); }
  const std::string& desc(int lang) const { return lang ? (descEn.empty() ? descRu : descEn) : (descRu.empty() ? descEn : descRu); }
};

// ids end up in file names: lowercase letters, digits, '-' and '_', 1..24 chars
inline bool validId(const std::string& id) {
  if (id.empty() || id.size() > 24) return false;
  for (char c : id) if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_')) return false;
  return true;
}
inline bool validSha(const std::string& s) { uint8_t b[32]; return s.size() == 64 && fromHex(s, b, 32) && s == toHex(b, 32); }

inline std::string loc(const json::Val& o, const char* key, const char* lang) {
  const json::Val* v = o.get(key);
  if (!v) return "";
  if (v->t == json::STR) return v->s;
  return v->str(lang);
}

// one app object; `needSig` for catalog entries. Returns false when something is missing or malformed.
inline bool parseApp(const json::Val& o, bool needSig, AppInfo& a) {
  if (o.t != json::OBJ) return false;
  a = AppInfo();
  a.id = o.str("id"); a.version = o.str("version"); a.sha256 = o.str("sha256"); a.sig = o.str("sig"); a.url = o.str("url");
  a.nameRu = loc(o, "name", "ru"); a.nameEn = loc(o, "name", "en");
  a.descRu = loc(o, "desc", "ru"); a.descEn = loc(o, "desc", "en");
  a.cat = o.str("cat");
  if (!a.cat.empty() && !validId(a.cat)) a.cat.clear();   // a strange category is not a reason to drop the app
  double sz = o.num("size", -1);
  if (!validId(a.id) || !validVersion(a.version) || sz <= 0 || sz > kMaxAppSize) return false;
  a.size = (uint32_t)sz;
  if (!a.sha256.empty() || needSig) { if (!validSha(a.sha256)) return false; }
  if (needSig) { uint8_t s[64]; if (!fromHex(a.sig, s, 64)) return false; }
  else if (!a.sig.empty()) { uint8_t s[64]; if (!fromHex(a.sig, s, 64)) return false; }
  if (!a.url.empty() && a.url.compare(0, 8, "https://") != 0) return false;
  return true;
}

struct Category {
  std::string id, nameRu, nameEn;
  const std::string& name(int lang) const { return lang ? (nameEn.empty() ? (nameRu.empty() ? id : nameRu) : nameEn) : (nameRu.empty() ? (nameEn.empty() ? id : nameEn) : nameRu); }
};

// catalog: invalid entries are skipped and counted in `skipped`; a broken document or wrong schema fails the whole load.
// `cats` (optional) receives the declared categories in their order; bad or repeated ones are ignored.
inline bool parseCatalog(const json::Val& root, std::vector<AppInfo>& out, int* skipped, std::vector<Category>* cats);
inline bool parseCatalog(const std::string& text, std::vector<AppInfo>& out, int* skipped = nullptr, std::vector<Category>* cats = nullptr) {
  json::Val root;
  if (!json::parse(text, root)) return false;
  return parseCatalog(root, out, skipped, cats);
}
// same, from an already parsed document (the launcher parses the catalog text once and reads the "launcher" entry from the same tree)
inline bool parseCatalog(const json::Val& root, std::vector<AppInfo>& out, int* skipped, std::vector<Category>* cats) {
  out.clear(); if (skipped) *skipped = 0; if (cats) cats->clear();
  if (root.t != json::OBJ) return false;
  if (root.num("schema", 1) != 1) return false;
  const json::Val* apps = root.get("apps");
  if (!apps || apps->t != json::ARR) return false;
  for (const json::Val& v : apps->items) {
    AppInfo a;
    bool ok = parseApp(v, true, a);
    if (ok) for (const AppInfo& b : out) if (b.id == a.id) ok = false;   // duplicate id
    if (!ok) { if (skipped) (*skipped)++; continue; }
    if (a.url.empty()) a.url = "https://glintparty.com/cardputer/launcher/apps/" + a.id + ".bin";
    out.push_back(a);
  }
  const json::Val* cv = root.get("categories");
  if (cats && cv && cv->t == json::ARR)
    for (const json::Val& v : cv->items) {
      if (v.t != json::OBJ) continue;
      Category c; c.id = v.str("id"); c.nameRu = loc(v, "name", "ru"); c.nameEn = loc(v, "name", "en");
      if (!validId(c.id)) continue;
      bool dup = false; for (auto& d : *cats) if (d.id == c.id) dup = true;
      if (!dup) cats->push_back(c);
    }
  return true;
}

inline bool parseManifest(const std::string& text, AppInfo& a) {
  json::Val root;
  return json::parse(text, root) && parseApp(root, false, a);
}

inline std::string manifestJson(const AppInfo& a) {
  auto esc = [](const std::string& s) {
    std::string o;
    for (char c : s) { if (c == '"' || c == '\\') { o += '\\'; o += c; } else if ((unsigned char)c < 0x20) o += ' '; else o += c; }
    return o;
  };
  return "{\"id\":\"" + esc(a.id) + "\",\"name\":{\"ru\":\"" + esc(a.nameRu) + "\",\"en\":\"" + esc(a.nameEn) + "\"},\"desc\":{\"ru\":\"" +
         esc(a.descRu) + "\",\"en\":\"" + esc(a.descEn) + "\"},\"version\":\"" + esc(a.version) + "\",\"size\":" + std::to_string(a.size) +
         ",\"sha256\":\"" + esc(a.sha256) + "\"}\n";
}

enum UpdateState : uint8_t { U_NEW, U_UPDATE, U_CURRENT };

// `installed` is null when the app is not on the card. A newer version, or the same version with another sha256
// (a rebuild), is an update; an older catalog version is never offered (no rollback).
inline UpdateState updateState(const AppInfo& cat, const AppInfo* installed) {
  if (!installed) return U_NEW;
  int c = cmpVersion(cat.version, installed->version);
  if (c > 0) return U_UPDATE;
  if (c == 0 && !installed->sha256.empty() && installed->sha256 != cat.sha256) return U_UPDATE;
  return U_CURRENT;
}

}  // namespace lc
