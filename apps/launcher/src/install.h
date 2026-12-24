// Catalog browsing by category and the "install a category / install everything" queue. Pure logic, no I/O:
// grouping, the install plan (what to download, what is skipped, how much card space it needs) and the batch tally.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string>
#include <vector>
#include <algorithm>
#include "catalog.h"

namespace lc {

// Names for the category ids used by tools/build-catalog.sh; a catalog may rename them or add others through "categories".
struct BuiltinCat { const char* id; const char* ru; const char* en; };
static const BuiltinCat kBuiltinCats[] = {
  {"games", "Игры", "Games"},          {"luck", "Азарт и случай", "Luck & chance"}, {"learn", "Учёба и мозг", "Learning"},
  {"music", "Музыка и звук", "Music & sound"}, {"time", "Время", "Time"},          {"tools", "Утилиты", "Tools"},
  {"other", "Другое", "Other"},
};

inline std::string catOf(const AppInfo& a) { return a.cat.empty() ? std::string("other") : a.cat; }

inline Category namedCategory(const std::string& id, const std::vector<Category>& declared) {
  for (const Category& c : declared) if (c.id == id) {
    Category r = c;
    for (const BuiltinCat& b : kBuiltinCats) if (id == b.id) { if (r.nameRu.empty()) r.nameRu = b.ru; if (r.nameEn.empty()) r.nameEn = b.en; }
    return r;
  }
  Category r; r.id = id;
  for (const BuiltinCat& b : kBuiltinCats) if (id == b.id) { r.nameRu = b.ru; r.nameEn = b.en; }
  return r;
}

// Categories that have at least one app: the catalog's "categories" order first, then the built-in order, then unknown ids in the
// order they first appear; "other" (apps without a category) is always last.
inline std::vector<Category> groupCategories(const std::vector<AppInfo>& apps, const std::vector<Category>& declared) {
  std::vector<std::string> order;
  auto add = [&](const std::string& id) {
    if (id == "other" || std::find(order.begin(), order.end(), id) != order.end()) return;
    for (const AppInfo& a : apps) if (catOf(a) == id) { order.push_back(id); return; }
  };
  for (const Category& c : declared) add(c.id);
  for (const BuiltinCat& b : kBuiltinCats) add(b.id);
  for (const AppInfo& a : apps) add(catOf(a));
  for (const AppInfo& a : apps) if (catOf(a) == "other") { order.push_back("other"); break; }
  std::vector<Category> out;
  for (const std::string& id : order) out.push_back(namedCategory(id, declared));
  return out;
}

// catalog indices of the apps in a category, sorted by the name in the current language
inline std::vector<int> appsInCategory(const std::vector<AppInfo>& apps, const std::string& catId, int lang) {
  std::vector<int> v;
  for (int i = 0; i < (int)apps.size(); i++) if (catOf(apps[i]) == catId) v.push_back(i);
  std::stable_sort(v.begin(), v.end(), [&](int a, int b) { return apps[a].name(lang) < apps[b].name(lang); });
  return v;
}

// Card space: FAT allocates whole clusters, so sizes are rounded up to 32 KB; a new app also gets its .sig and .json (one cluster each).
constexpr uint32_t kCluster = 32768;
inline uint64_t onCard(uint64_t bytes) { return (bytes + kCluster - 1) / kCluster * kCluster; }

struct InstallPlan {
  std::vector<int> todo;      // catalog indices to download, in this order
  int skipped = 0;            // already on the card in the same version
  int nNew = 0, nUpd = 0;
  uint64_t download = 0;      // bytes to download
  uint64_t need = 0;          // free card space needed at the worst moment of the queue
};

// `scope`: catalog indices (a category or everything); `state[i]`: U_NEW/U_UPDATE/U_CURRENT of catalog entry i;
// `oldSize[i]`: bytes of the .bin on the card now (0 if none). Each download goes to a temporary file while the old .bin still
// exists and replaces it afterwards, so the peak need is: the space taken by the earlier ones + the current file in full.
inline InstallPlan planInstall(const std::vector<AppInfo>& cat, const std::vector<UpdateState>& state, const std::vector<int>& scope,
                               const std::vector<uint32_t>& oldSize) {
  InstallPlan p; int64_t used = 0;
  for (int i : scope) {
    if (i < 0 || i >= (int)cat.size() || i >= (int)state.size()) continue;
    if (std::find(p.todo.begin(), p.todo.end(), i) != p.todo.end()) continue;
    if (state[i] == U_CURRENT) { p.skipped++; continue; }
    p.todo.push_back(i);
    if (state[i] == U_NEW) p.nNew++; else p.nUpd++;
    uint64_t old = i < (int)oldSize.size() ? oldSize[i] : 0;
    uint64_t add = onCard(cat[i].size) + (old ? 0 : 2 * kCluster);
    p.download += cat[i].size;
    int64_t peak = used + (int64_t)add;
    if (peak > (int64_t)p.need) p.need = (uint64_t)peak;
    used += (int64_t)add - (int64_t)onCard(old);
  }
  return p;
}

// Tally of a running "install category / install all" queue.
struct Batch {
  bool active = false, cancel = false;
  int total = 0, done = 0, ok = 0, failed = 0, skipped = 0;
  std::string title;                       // what was asked: category name or "everything"
  std::vector<std::string> errors;         // "<app name>: <reason>", in order
  // measurement for the summary: wall time from the first download start to the end of the last one, bytes of the files that were stored
  bool timed = false; uint32_t t0 = 0, t1 = 0; uint64_t bytes = 0;
  void begin(const std::string& t, int n, int skip) { *this = Batch(); active = true; title = t; total = n; skipped = skip; }
  void mark(uint32_t nowMs) { if (!timed) { timed = true; t0 = t1 = nowMs; } }                       // a download is about to start
  void fileDone(uint32_t nowMs, uint32_t storedBytes) { if (!timed) mark(nowMs); t1 = nowMs; bytes += storedBytes; }   // wrap-safe: unsigned math
  uint32_t ms() const { return timed ? t1 - t0 : 0; }
  uint32_t kbPerSec() const { return ms() ? (uint32_t)(bytes * 1000 / 1024 / ms()) : 0; }
  void result(bool good, const std::string& name, const std::string& err) {
    done++;
    if (good) ok++; else { failed++; errors.push_back(name + ": " + err); }
  }
  int notStarted() const { return total - done; }
  // overall progress 0..100 with the current file at `cur` percent
  int overall(int cur) const {
    if (total <= 0) return 0;
    if (cur < 0) cur = 0; if (cur > 100) cur = 100;
    int p = (int)((done * 100LL + (done < total ? cur : 0)) / total);
    return p > 100 ? 100 : p;
  }
};

inline std::string bytesStr(uint64_t b) {
  char t[24];
  if (b >= 1024ULL * 1024 * 1024) snprintf(t, sizeof t, "%.1f GB", b / 1073741824.0);
  else if (b >= 1024 * 1024) snprintf(t, sizeof t, "%.1f MB", b / 1048576.0);
  else snprintf(t, sizeof t, "%u KB", (unsigned)((b + 1023) / 1024));
  return t;
}

// "45 s", "2 min 05 s"
inline std::string durationStr(uint32_t ms, int lang) {
  char t[32]; uint32_t s = (ms + 500) / 1000;
  if (s < 60) snprintf(t, sizeof t, lang ? "%u s" : "%u с", (unsigned)s);
  else snprintf(t, sizeof t, lang ? "%u min %02u s" : "%u мин %02u с", (unsigned)(s / 60), (unsigned)(s % 60));
  return t;
}

// host part of an https:// URL ("" when it is not one): connections are kept open and reused only between files of the same host
inline std::string hostOf(const std::string& url) {
  if (url.compare(0, 8, "https://") != 0) return "";
  size_t e = url.find_first_of("/?#", 8);
  std::string h = url.substr(8, e == std::string::npos ? std::string::npos : e - 8);
  return h.find('@') == std::string::npos ? h : "";
}

// Read buffer for a download: as big as is safe, never more than `want`, never eating into the heap the open TLS session still needs.
// `maxBlock` = largest free block now, `reserve` = bytes to leave free for the TLS records and the rest; below `minimum` -> `minimum`.
inline uint32_t chooseBuf(uint32_t maxBlock, uint32_t reserve, uint32_t want, uint32_t minimum) {
  if (maxBlock <= reserve + minimum) return minimum;
  uint32_t room = maxBlock - reserve;
  uint32_t n = room < want ? room : want;
  return n / 1024 * 1024 < minimum ? minimum : n / 1024 * 1024;
}

}  // namespace lc
