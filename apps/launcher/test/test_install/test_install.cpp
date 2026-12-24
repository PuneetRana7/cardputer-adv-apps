// catalog categories (parse, grouping, order) and the install queue plan (skip installed, card space).
#include <unity.h>
#include "install.h"
using namespace lc;

void setUp() {}
void tearDown() {}

static AppInfo app(const char* id, const char* en, const char* cat, uint32_t size = 100000) {
  AppInfo a; a.id = id; a.nameEn = en; a.nameRu = en; a.cat = cat; a.size = size; a.version = "1.0.0"; return a;
}
static std::string entry(const char* id, const char* cat) {
  return std::string("{\"id\":\"") + id + "\",\"name\":\"" + id + "\",\"version\":\"1.0.0\",\"size\":1000,\"sha256\":\"" + std::string(64, 'a') +
         "\",\"sig\":\"" + std::string(128, 'b') + "\"" + (cat ? std::string(",\"cat\":\"") + cat + "\"" : std::string()) + "}";
}

void test_parse_categories() {
  std::string doc = "{\"schema\":1,\"categories\":[{\"id\":\"music\",\"name\":{\"ru\":\"Звук\",\"en\":\"Sound\"}},{\"id\":\"games\"},"
                    "{\"id\":\"Bad Id\"},{\"id\":\"music\"},7],\"apps\":[" + entry("a", "games") + "," + entry("b", nullptr) + "," + entry("c", "../x") + "]}";
  std::vector<AppInfo> v; std::vector<Category> cs; int sk = -1;
  TEST_ASSERT_TRUE(parseCatalog(doc, v, &sk, &cs));
  TEST_ASSERT_EQUAL(3, (int)v.size()); TEST_ASSERT_EQUAL(0, sk);             // a bad category does not drop the app
  TEST_ASSERT_EQUAL_STRING("games", v[0].cat.c_str());
  TEST_ASSERT_EQUAL_STRING("", v[1].cat.c_str()); TEST_ASSERT_EQUAL_STRING("", v[2].cat.c_str());
  TEST_ASSERT_EQUAL(2, (int)cs.size());                                       // bad and repeated ones ignored
  TEST_ASSERT_EQUAL_STRING("music", cs[0].id.c_str()); TEST_ASSERT_EQUAL_STRING("Sound", cs[0].name(1).c_str());
  // an old catalog without categories still loads
  TEST_ASSERT_TRUE(parseCatalog("{\"schema\":1,\"apps\":[" + entry("a", nullptr) + "]}", v, &sk, &cs));
  TEST_ASSERT_EQUAL(1, (int)v.size()); TEST_ASSERT_EQUAL(0, (int)cs.size());
}

void test_group_order_and_names() {
  std::vector<AppInfo> v = {app("t", "Tuner", "music"), app("x", "Odd", ""), app("d", "Dino", "games"), app("z", "Zed", "weird"),
                            app("s", "Synth", "music"), app("p", "Pomodoro", "time")};
  // declared: time first, then music; games is not declared (built-in order and name); weird is unknown; "" -> other, last
  std::vector<Category> decl(2); decl[0].id = "time"; decl[0].nameRu = "Часы"; decl[1].id = "music";
  auto g = groupCategories(v, decl);
  TEST_ASSERT_EQUAL(5, (int)g.size());
  const char* ids[] = {"time", "music", "games", "weird", "other"};
  for (int i = 0; i < 5; i++) TEST_ASSERT_EQUAL_STRING(ids[i], g[i].id.c_str());
  TEST_ASSERT_EQUAL_STRING("Часы", g[0].name(0).c_str()); TEST_ASSERT_EQUAL_STRING("Time", g[0].name(1).c_str());   // EN from the built-in table
  TEST_ASSERT_EQUAL_STRING("Музыка и звук", g[1].name(0).c_str());
  TEST_ASSERT_EQUAL_STRING("weird", g[3].name(1).c_str());
  TEST_ASSERT_EQUAL_STRING("Другое", g[4].name(0).c_str());
  auto m = appsInCategory(v, "music", 1);                                      // sorted by name
  TEST_ASSERT_EQUAL(2, (int)m.size()); TEST_ASSERT_EQUAL(4, m[0]); TEST_ASSERT_EQUAL(0, m[1]);
  TEST_ASSERT_EQUAL(1, (int)appsInCategory(v, "other", 1).size());
  // every app is in exactly one category
  int total = 0; for (auto& c : g) total += (int)appsInCategory(v, c.id, 0).size();
  TEST_ASSERT_EQUAL((int)v.size(), total);
  TEST_ASSERT_EQUAL(0, (int)groupCategories({}, decl).size());                 // empty categories are hidden
}

void test_plan_skips_installed_and_counts() {
  std::vector<AppInfo> v = {app("a", "A", "g", 100000), app("b", "B", "g", 200000), app("c", "C", "g", 300000), app("d", "D", "m", 50000)};
  std::vector<UpdateState> st = {U_NEW, U_CURRENT, U_UPDATE, U_NEW};
  std::vector<uint32_t> old = {0, 200000, 250000, 0};
  InstallPlan p = planInstall(v, st, {0, 1, 2, 0, 99}, old);                   // duplicates and bad indices ignored
  TEST_ASSERT_EQUAL(2, (int)p.todo.size()); TEST_ASSERT_EQUAL(0, p.todo[0]); TEST_ASSERT_EQUAL(2, p.todo[1]);
  TEST_ASSERT_EQUAL(1, p.skipped); TEST_ASSERT_EQUAL(1, p.nNew); TEST_ASSERT_EQUAL(1, p.nUpd);
  TEST_ASSERT_EQUAL_UINT32(400000, (uint32_t)p.download);
  // a: 100000 -> 4 clusters + 2 (sig, json) = 196608 used; c: temp copy 300000 -> 10 clusters (327680) while the old one exists
  TEST_ASSERT_EQUAL_UINT32(196608 + 327680, (uint32_t)p.need);
  InstallPlan none = planInstall(v, std::vector<UpdateState>(4, U_CURRENT), {0, 1, 2, 3}, old);
  TEST_ASSERT_EQUAL(0, (int)none.todo.size()); TEST_ASSERT_EQUAL(4, none.skipped); TEST_ASSERT_EQUAL_UINT32(0, (uint32_t)none.need);
}

void test_plan_peak_space_with_updates_that_shrink() {
  // a big update first frees space for the next one: the peak is the first file in full, not the sum
  std::vector<AppInfo> v = {app("a", "A", "g", 1000000), app("b", "B", "g", 1000000)};
  std::vector<UpdateState> st = {U_UPDATE, U_UPDATE};
  InstallPlan p = planInstall(v, st, {0, 1}, {1000000, 1000000});
  TEST_ASSERT_EQUAL_UINT32((uint32_t)onCard(1000000), (uint32_t)p.need);
}

void test_batch_tally() {
  Batch b; b.begin("Games", 3, 2);
  TEST_ASSERT_TRUE(b.active); TEST_ASSERT_EQUAL(0, b.overall(0)); TEST_ASSERT_EQUAL(16, b.overall(50));
  b.result(true, "A", ""); b.result(false, "B", "HTTP 404");
  TEST_ASSERT_EQUAL(1, b.ok); TEST_ASSERT_EQUAL(1, b.failed); TEST_ASSERT_EQUAL(1, b.notStarted());
  TEST_ASSERT_EQUAL_STRING("B: HTTP 404", b.errors[0].c_str());
  b.result(true, "C", ""); TEST_ASSERT_EQUAL(100, b.overall(70)); TEST_ASSERT_EQUAL(2, b.skipped);
  TEST_ASSERT_EQUAL_STRING("1.5 MB", bytesStr(1572864).c_str()); TEST_ASSERT_EQUAL_STRING("3.1 GB", bytesStr(3328599654ULL).c_str());
}

// measurement of a queue, connection reuse by host, read-buffer choice
void test_batch_timing_and_bytes() {
  Batch b; b.begin("x", 3, 0);
  TEST_ASSERT_EQUAL_UINT32(0, b.ms());
  b.mark(1000); b.mark(5000);                      // only the first start counts
  b.fileDone(3000, 100 * 1024);
  b.mark(3100); b.fileDone(11000, 400 * 1024);
  b.fileDone(11500, 0);                            // a failed file stores nothing but the time still runs
  TEST_ASSERT_EQUAL_UINT32(10500, b.ms());
  TEST_ASSERT_EQUAL_UINT64(500 * 1024, b.bytes);
  TEST_ASSERT_EQUAL_UINT32(47, b.kbPerSec());      // 500 KB / 10.5 s = 47.6, rounded down
  Batch w; w.begin("w", 1, 0); w.mark(0xFFFFFF00u); w.fileDone(0x00000100u, 1024);   // millis() wrapped
  TEST_ASSERT_EQUAL_UINT32(0x200u, w.ms());
}
void test_duration_text() {
  TEST_ASSERT_EQUAL_STRING("45 s", durationStr(44800, 1).c_str());
  TEST_ASSERT_EQUAL_STRING("2 min 05 s", durationStr(125000, 1).c_str());
  TEST_ASSERT_EQUAL_STRING("2 мин 05 с", durationStr(125000, 0).c_str());
}
void test_host_of_url() {
  TEST_ASSERT_EQUAL_STRING("glintparty.com", hostOf("https://glintparty.com/cardputer/launcher/apps/a.bin").c_str());
  TEST_ASSERT_EQUAL_STRING("h.io:8443", hostOf("https://h.io:8443").c_str());
  TEST_ASSERT_EQUAL_STRING("", hostOf("http://glintparty.com/a.bin").c_str());
  TEST_ASSERT_EQUAL_STRING("", hostOf("https://user@evil.com/a").c_str());
  TEST_ASSERT_EQUAL_STRING("", hostOf("").c_str());
}
void test_choose_buf() {
  TEST_ASSERT_EQUAL_UINT32(32768, chooseBuf(100000, 24576, 32768, 2048));   // plenty of heap: the wanted size
  TEST_ASSERT_EQUAL_UINT32(16384, chooseBuf(40960 + 1000, 24576, 32768, 2048));   // 16.4 KB free beyond the reserve -> 16 KB
  TEST_ASSERT_EQUAL_UINT32(2048, chooseBuf(26000, 24576, 32768, 2048));     // barely above the reserve: the small fallback
  TEST_ASSERT_EQUAL_UINT32(2048, chooseBuf(1000, 24576, 32768, 2048));      // less than the reserve
  TEST_ASSERT_EQUAL_UINT32(2048, chooseBuf(0, 0, 32768, 2048));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_parse_categories);
  RUN_TEST(test_group_order_and_names);
  RUN_TEST(test_plan_skips_installed_and_counts);
  RUN_TEST(test_plan_peak_space_with_updates_that_shrink);
  RUN_TEST(test_batch_tally);
  RUN_TEST(test_batch_timing_and_bytes);
  RUN_TEST(test_duration_text);
  RUN_TEST(test_host_of_url);
  RUN_TEST(test_choose_buf);
  return UNITY_END();
}
