// Catalog and manifest parsing, version comparison, update status.
#include <unity.h>
#include "catalog.h"
using namespace lc;

void setUp() {}
void tearDown() {}

static const char* SHA_A = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
static const char* SHA_B = "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855";
static std::string sig128() { return std::string(128, 'a'); }

static std::string entry(const char* id, const char* ver, const char* sha, const char* extra = "") {
  return std::string("{\"id\":\"") + id + "\",\"name\":{\"ru\":\"Имя \\u0041\",\"en\":\"Name\"},\"desc\":{\"ru\":\"Описание\",\"en\":\"Desc\"},\"version\":\"" + ver +
         "\",\"size\":1234,\"sha256\":\"" + sha + "\",\"sig\":\"" + sig128() + "\"" + extra + "}";
}
static std::string catalogOf(const std::string& body) { return "{\"schema\":1,\"apps\":[" + body + "]}"; }

void test_parse_catalog_ok() {
  std::vector<AppInfo> v; int skipped = -1;
  TEST_ASSERT_TRUE(parseCatalog(catalogOf(entry("coinflip", "1.2.0", SHA_A) + "," + entry("drums", "0.9", SHA_B, ",\"url\":\"https://x.example/d.bin\"")), v, &skipped));
  TEST_ASSERT_EQUAL(2, v.size());
  TEST_ASSERT_EQUAL(0, skipped);
  TEST_ASSERT_EQUAL_STRING("coinflip", v[0].id.c_str());
  TEST_ASSERT_EQUAL_STRING("Имя A", v[0].nameRu.c_str());
  TEST_ASSERT_EQUAL_STRING("Desc", v[0].descEn.c_str());
  TEST_ASSERT_EQUAL(1234, v[0].size);
  TEST_ASSERT_EQUAL_STRING("https://glintparty.com/cardputer/launcher/apps/coinflip.bin", v[0].url.c_str());
  TEST_ASSERT_EQUAL_STRING("https://x.example/d.bin", v[1].url.c_str());
}

void test_parse_catalog_skips_bad_entries() {
  std::string body = entry("good", "1", SHA_A) + "," + entry("Bad Id", "1", SHA_A) + "," + entry("../evil", "1", SHA_A) + "," +
                     entry("badver", "1.x", SHA_A) + "," + entry("badsha", "1", "abc") + "," + entry("good", "2", SHA_A) + "," +
                     entry("http", "1", SHA_A, ",\"url\":\"http://plain.example/a.bin\"") + ",{\"id\":\"nosize\"},42";
  std::vector<AppInfo> v; int skipped = 0;
  TEST_ASSERT_TRUE(parseCatalog(catalogOf(body), v, &skipped));
  TEST_ASSERT_EQUAL(1, v.size());
  TEST_ASSERT_EQUAL(8, skipped);
}

void test_parse_catalog_rejects_garbage() {
  std::vector<AppInfo> v;
  TEST_ASSERT_FALSE(parseCatalog("", v));
  TEST_ASSERT_FALSE(parseCatalog("<html>404</html>", v));
  TEST_ASSERT_FALSE(parseCatalog("{\"schema\":2,\"apps\":[]}", v));
  TEST_ASSERT_FALSE(parseCatalog("{\"schema\":1}", v));
  TEST_ASSERT_FALSE(parseCatalog("{\"schema\":1,\"apps\":[", v));
  TEST_ASSERT_FALSE(parseCatalog("{\"schema\":1,\"apps\":[]} trailing", v));
  TEST_ASSERT_TRUE(parseCatalog("{\"schema\":1,\"apps\":[]}", v));
  TEST_ASSERT_EQUAL(0, v.size());
}

void test_manifest_roundtrip() {
  AppInfo a; a.id = "coinflip"; a.nameRu = "Монетка \"q\""; a.nameEn = "Coin"; a.descRu = "Орёл"; a.descEn = "Heads"; a.version = "1.0.3"; a.size = 99; a.sha256 = SHA_A;
  AppInfo b;
  TEST_ASSERT_TRUE(parseManifest(manifestJson(a), b));
  TEST_ASSERT_EQUAL_STRING(a.id.c_str(), b.id.c_str());
  TEST_ASSERT_EQUAL_STRING(a.nameRu.c_str(), b.nameRu.c_str());
  TEST_ASSERT_EQUAL_STRING(a.version.c_str(), b.version.c_str());
  TEST_ASSERT_EQUAL_STRING(SHA_A, b.sha256.c_str());
  TEST_ASSERT_EQUAL(99, b.size);
  // a manifest without sha256 is fine (hand-copied app), a manifest with a broken one is not
  TEST_ASSERT_TRUE(parseManifest("{\"id\":\"x\",\"version\":\"1\",\"size\":5}", b));
  TEST_ASSERT_EQUAL_STRING("", b.sha256.c_str());
  TEST_ASSERT_FALSE(parseManifest("{\"id\":\"x\",\"version\":\"1\",\"size\":5,\"sha256\":\"zz\"}", b));
  TEST_ASSERT_FALSE(parseManifest("{\"id\":\"x\",\"version\":\"1\"}", b));
}

void test_names_fall_back() {
  AppInfo a; a.id = "x"; a.nameEn = "Only EN";
  TEST_ASSERT_EQUAL_STRING("Only EN", a.name(0).c_str());
  a.nameEn.clear(); TEST_ASSERT_EQUAL_STRING("x", a.name(1).c_str());
}

void test_version_compare() {
  TEST_ASSERT_TRUE(cmpVersion("1.0.1", "1.0.0") > 0);
  TEST_ASSERT_TRUE(cmpVersion("1.0.9", "1.0.10") < 0);       // numeric, not text
  TEST_ASSERT_TRUE(cmpVersion("2", "1.9.9") > 0);
  TEST_ASSERT_EQUAL(0, cmpVersion("1.2", "1.2.0"));
  TEST_ASSERT_EQUAL(0, cmpVersion("1.2.3.0", "1.2.3"));
  TEST_ASSERT_TRUE(cmpVersion("1.2.3.4", "1.2.3") > 0);
  TEST_ASSERT_TRUE(validVersion("0.1.12"));
  TEST_ASSERT_FALSE(validVersion("")); TEST_ASSERT_FALSE(validVersion("1..2")); TEST_ASSERT_FALSE(validVersion("1.2.")); TEST_ASSERT_FALSE(validVersion("v1"));
  TEST_ASSERT_FALSE(validVersion("1.2.3.4.5")); TEST_ASSERT_FALSE(validVersion("1.0-beta"));
}

void test_update_state() {
  AppInfo cat; cat.id = "a"; cat.version = "1.1.0"; cat.sha256 = SHA_A;
  TEST_ASSERT_EQUAL(U_NEW, updateState(cat, nullptr));
  AppInfo inst = cat; inst.version = "1.0.0"; inst.sha256 = SHA_B;
  TEST_ASSERT_EQUAL(U_UPDATE, updateState(cat, &inst));          // newer version
  inst.version = "1.1.0"; inst.sha256 = SHA_A;
  TEST_ASSERT_EQUAL(U_CURRENT, updateState(cat, &inst));         // same version, same sha
  inst.sha256 = SHA_B;
  TEST_ASSERT_EQUAL(U_UPDATE, updateState(cat, &inst));          // same version, rebuilt file
  inst.sha256 = "";
  TEST_ASSERT_EQUAL(U_CURRENT, updateState(cat, &inst));         // hand-copied app, sha unknown: version decides
  inst.version = "1.2.0"; inst.sha256 = SHA_B;
  TEST_ASSERT_EQUAL(U_CURRENT, updateState(cat, &inst));         // card is newer: never offer a rollback
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_parse_catalog_ok);
  RUN_TEST(test_parse_catalog_skips_bad_entries);
  RUN_TEST(test_parse_catalog_rejects_garbage);
  RUN_TEST(test_manifest_roundtrip);
  RUN_TEST(test_names_fall_back);
  RUN_TEST(test_version_compare);
  RUN_TEST(test_update_state);
  return UNITY_END();
}
