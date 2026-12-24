// The signed test catalog built by tools/build-catalog.sh is accepted by the launcher check (embedded kPubKey), a flipped bit
// and a missing signature are refused. Catalog dir: $LAUNCHER_CATALOG or dist/launcher-catalog of this repository; skipped if absent.
#include <unity.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include "sha256.h"
#include "sign.h"
#include "catalog.h"
#include "install.h"
#include "pubkey.h"
#include "selfupdate.h"
using namespace lc;

void setUp() {}
void tearDown() {}

static std::string dir() {
  const char* e = getenv("LAUNCHER_CATALOG");
  return e ? e : "../../dist/launcher-catalog";
}
static bool readFile(const std::string& p, std::vector<uint8_t>& out) {
  FILE* f = fopen(p.c_str(), "rb"); if (!f) return false;
  out.clear(); uint8_t buf[65536]; size_t n;
  while ((n = fread(buf, 1, sizeof buf, f)) > 0) out.insert(out.end(), buf, buf + n);
  fclose(f); return true;
}
static void shaOf(const std::vector<uint8_t>& b, uint8_t o[32]) { Sha256 h; h.update(b.data(), b.size()); h.final(o); }

void test_every_catalog_app_is_accepted_and_tampering_refused() {
  std::vector<uint8_t> cj;
  if (!readFile(dir() + "/catalog.json", cj)) TEST_IGNORE_MESSAGE("no launcher-catalog (run tools/build-catalog.sh)");
  std::vector<AppInfo> apps; int skipped = 0;
  TEST_ASSERT_TRUE(parseCatalog(std::string(cj.begin(), cj.end()), apps, &skipped));
  TEST_ASSERT_EQUAL(0, skipped);
  TEST_ASSERT_TRUE(apps.size() >= 1);
  for (const AppInfo& a : apps) {
    TEST_MESSAGE(a.id.c_str());
    std::vector<uint8_t> bin, sigf, man;
    TEST_ASSERT_TRUE(readFile(dir() + "/apps/" + a.id + ".bin", bin));
    TEST_ASSERT_TRUE(readFile(dir() + "/apps/" + a.id + ".sig", sigf));
    TEST_ASSERT_TRUE(readFile(dir() + "/apps/" + a.id + ".json", man));
    AppInfo m; TEST_ASSERT_TRUE(parseManifest(std::string(man.begin(), man.end()), m));   // SD manifest, as the launcher reads it
    TEST_ASSERT_EQUAL_UINT32(bin.size(), m.size);
    TEST_ASSERT_EQUAL_UINT32(bin.size(), a.size);
    uint8_t sha[32]; shaOf(bin, sha);
    TEST_ASSERT_EQUAL_STRING(m.sha256.c_str(), toHex(sha, 32).c_str());
    TEST_ASSERT_EQUAL_STRING(a.sha256.c_str(), m.sha256.c_str());
    TEST_ASSERT_EQUAL_STRING(a.sig.c_str(), toHex(sigf.data(), sigf.size()).c_str());   // catalog sig == .sig file
    // accepted
    TEST_ASSERT_EQUAL(V_OK, verifyApp(kPubKey, sigf.data(), sigf.size(), m.id, m.version, (uint32_t)bin.size(), sha));
    // one flipped bit (middle of the file): hash changes, signature refused
    auto bad = bin; bad[bad.size() / 2] ^= 1; uint8_t sha2[32]; shaOf(bad, sha2);
    TEST_ASSERT_EQUAL(V_BAD_SIG, verifyApp(kPubKey, sigf.data(), sigf.size(), m.id, m.version, (uint32_t)bad.size(), sha2));
    // no signature
    TEST_ASSERT_EQUAL(V_NO_SIG, verifyApp(kPubKey, nullptr, 0, m.id, m.version, (uint32_t)bin.size(), sha));
    // a flipped bit in the signature
    auto s2 = sigf; s2[10] ^= 1;
    TEST_ASSERT_EQUAL(V_BAD_SIG, verifyApp(kPubKey, s2.data(), s2.size(), m.id, m.version, (uint32_t)bin.size(), sha));
    // the image really is an ESP32 app image (magic 0xE9)
    TEST_ASSERT_EQUAL_HEX8(0xE9, bin[0]);
  }
}

// a catalog built with categories puts every app into a declared category (none falls into "other")
void test_catalog_categories() {
  std::vector<uint8_t> cj;
  if (!readFile(dir() + "/catalog.json", cj)) TEST_IGNORE_MESSAGE("no launcher-catalog (run tools/build-catalog.sh)");
  std::vector<AppInfo> apps; std::vector<Category> decl; int skipped = 0;
  TEST_ASSERT_TRUE(parseCatalog(std::string(cj.begin(), cj.end()), apps, &skipped, &decl));
  if (decl.empty()) TEST_IGNORE_MESSAGE("catalog without categories (built by an older script)");
  auto g = groupCategories(apps, decl);
  size_t total = 0;
  for (const Category& c : g) {
    TEST_ASSERT_TRUE_MESSAGE(c.id != "other", "an app has no declared category");
    auto idx = appsInCategory(apps, c.id, 1);
    std::string line = c.id + " (" + c.name(0) + " / " + c.name(1) + "): ";
    for (int i : idx) line += apps[i].id + " ";
    TEST_MESSAGE(line.c_str());
    total += idx.size();
  }
  TEST_ASSERT_EQUAL(apps.size(), total);
}

// the "launcher" entry (self-update) is accepted by the key built into the launcher; tampering and the app domain are refused
void test_catalog_launcher_entry() {
  std::vector<uint8_t> cj, bin, sigf;
  if (!readFile(dir() + "/catalog.json", cj)) TEST_IGNORE_MESSAGE("no launcher-catalog (run tools/build-catalog.sh)");
  LauncherInfo li;
  if (!parseLauncher(std::string(cj.begin(), cj.end()), li)) TEST_IGNORE_MESSAGE("catalog without a launcher entry (built by an older script or with --no-launcher)");
  TEST_ASSERT_TRUE(readFile(dir() + "/launcher.bin", bin));
  TEST_ASSERT_TRUE(readFile(dir() + "/launcher.sig", sigf));
  TEST_ASSERT_EQUAL_UINT32(bin.size(), li.size);
  TEST_ASSERT_TRUE(bin.size() <= kFactorySize);
  TEST_ASSERT_EQUAL_HEX8(0xE9, bin[0]);   // the app image, not the merged factory package (that starts with the bootloader at 0)
  uint8_t sha[32]; shaOf(bin, sha);
  TEST_ASSERT_EQUAL_STRING(li.sha256.c_str(), toHex(sha, 32).c_str());
  TEST_ASSERT_EQUAL_STRING(li.sig.c_str(), toHex(sigf.data(), sigf.size()).c_str());
  uint8_t sig[64]; TEST_ASSERT_TRUE(fromHex(li.sig, sig, 64));
  TEST_ASSERT_TRUE(verifyLauncher(kPubKey, sig, li.version, li.size, sha));
  auto bad = bin; bad[bad.size() / 2] ^= 1; uint8_t sha2[32]; shaOf(bad, sha2);
  TEST_ASSERT_FALSE(verifyLauncher(kPubKey, sig, li.version, li.size, sha2));
  TEST_ASSERT_FALSE(verifyLauncher(kPubKey, sig, "99.0.0", li.size, sha));
  TEST_ASSERT_EQUAL(V_BAD_SIG, verifyApp(kPubKey, sig, 64, "launcher", li.version, li.size, sha));   // not usable as an app signature
  std::string m = "launcher " + li.version + ", " + std::to_string(li.size) + " bytes, sig OK";
  TEST_MESSAGE(m.c_str());
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_every_catalog_app_is_accepted_and_tampering_refused);
  RUN_TEST(test_catalog_categories);
  RUN_TEST(test_catalog_launcher_entry);
  return UNITY_END();
}
