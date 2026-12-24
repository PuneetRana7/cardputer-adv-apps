// Signature acceptance: signed app passes; unsigned, one-byte forgery, another key, edited manifest fields and bad .sig are refused.
#include <unity.h>
#include <string.h>
#include <vector>
#include "sha256.h"
#include "sign.h"
#include "pubkey.h"
using namespace lc;

void setUp() {}
void tearDown() {}

struct Key { uint8_t sk[64], pk[32]; };
static Key makeKey(uint8_t fill) {
  Key k; uint8_t seed[32]; memset(seed, fill, 32);
  crypto_ed25519_key_pair(k.sk, k.pk, seed);
  return k;
}
static std::vector<uint8_t> fakeBin(size_t n, uint8_t salt) {
  std::vector<uint8_t> b(n); uint32_t s = 0x1234567u + salt;
  for (auto& x : b) { s = s * 1664525u + 1013904223u; x = (uint8_t)(s >> 24); }
  return b;
}
static void shaOf(const std::vector<uint8_t>& b, uint8_t out[32]) { Sha256 h; h.update(b.data(), b.size()); h.final(out); }
static void signApp(const Key& k, const std::vector<uint8_t>& bin, const char* id, const char* ver, uint8_t sig[64]) {
  uint8_t sha[32]; shaOf(bin, sha);
  std::string m = signedMessage(id, ver, (uint32_t)bin.size(), sha);
  crypto_ed25519_sign(sig, k.sk, (const uint8_t*)m.data(), m.size());
}
static Verdict check(const Key& k, const uint8_t* sig, size_t sigLen, const std::vector<uint8_t>& bin, const char* id, const char* ver) {
  uint8_t sha[32]; shaOf(bin, sha);
  return verifyApp(k.pk, sig, sigLen, id, ver, (uint32_t)bin.size(), sha);
}

void test_sha256_known_vectors() {
  Sha256 h; uint8_t o[32];
  h.update("abc", 3); h.final(o);
  TEST_ASSERT_EQUAL_STRING("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", toHex(o, 32).c_str());
  Sha256 e; e.final(o);
  TEST_ASSERT_EQUAL_STRING("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", toHex(o, 32).c_str());
  // streaming in odd chunks equals one shot
  auto b = fakeBin(10000, 1); uint8_t a[32], c[32];
  shaOf(b, a);
  Sha256 s; size_t i = 0, st = 1;
  while (i < b.size()) { size_t n = st < b.size() - i ? st : b.size() - i; s.update(b.data() + i, n); i += n; st = st * 3 + 1; }
  s.final(c);
  TEST_ASSERT_EQUAL_MEMORY(a, c, 32);
}

void test_ed25519_rfc8032_vector() {
  // RFC 8032 test 1: empty message
  uint8_t seed[32], sk[64], pk[32], sig[64];
  fromHex("9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60", seed, 32);
  crypto_ed25519_key_pair(sk, pk, seed);
  TEST_ASSERT_EQUAL_STRING("d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a", toHex(pk, 32).c_str());
  crypto_ed25519_sign(sig, sk, nullptr, 0);
  TEST_ASSERT_EQUAL_STRING("e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b", toHex(sig, 64).c_str());
}

void test_signed_app_is_accepted() {
  Key k = makeKey(7); auto bin = fakeBin(100000, 2); uint8_t sig[64];
  signApp(k, bin, "coinflip", "1.0.0", sig);
  TEST_ASSERT_EQUAL(V_OK, check(k, sig, 64, bin, "coinflip", "1.0.0"));
}

void test_unsigned_app_is_refused() {
  Key k = makeKey(7); auto bin = fakeBin(5000, 3);
  TEST_ASSERT_EQUAL(V_NO_SIG, check(k, nullptr, 0, bin, "x", "1"));
  uint8_t zeros[64] = {0};
  TEST_ASSERT_EQUAL(V_BAD_SIG, check(k, zeros, 64, bin, "x", "1"));
  TEST_ASSERT_NOT_NULL(strstr(verdictText(V_NO_SIG, 1), "Unsigned"));
  TEST_ASSERT_NOT_NULL(strstr(verdictText(V_NO_SIG, 0), "без подписи"));
}

void test_one_byte_forgery_is_refused() {
  Key k = makeKey(7); auto bin = fakeBin(70000, 4); uint8_t sig[64];
  signApp(k, bin, "app", "2.1.0", sig);
  // flip one bit in every region of the file: first, middle, last byte
  size_t pos[3] = {0, bin.size() / 2, bin.size() - 1};
  for (size_t p : pos) {
    auto bad = bin; bad[p] ^= 1;
    TEST_ASSERT_EQUAL(V_BAD_SIG, check(k, sig, 64, bad, "app", "2.1.0"));
  }
  // one byte appended or removed
  auto longer = bin; longer.push_back(0);
  TEST_ASSERT_EQUAL(V_BAD_SIG, check(k, sig, 64, longer, "app", "2.1.0"));
  auto shorter = bin; shorter.pop_back();
  TEST_ASSERT_EQUAL(V_BAD_SIG, check(k, sig, 64, shorter, "app", "2.1.0"));
  // one byte of the signature itself
  for (int i = 0; i < 64; i += 21) { uint8_t s2[64]; memcpy(s2, sig, 64); s2[i] ^= 0x80; TEST_ASSERT_EQUAL(V_BAD_SIG, check(k, s2, 64, bin, "app", "2.1.0")); }
}

void test_other_key_is_refused() {
  Key mine = makeKey(7), theirs = makeKey(9); auto bin = fakeBin(30000, 5); uint8_t sig[64];
  signApp(theirs, bin, "app", "1.0.0", sig);
  TEST_ASSERT_EQUAL(V_BAD_SIG, check(mine, sig, 64, bin, "app", "1.0.0"));
  TEST_ASSERT_EQUAL(V_OK, check(theirs, sig, 64, bin, "app", "1.0.0"));
}

void test_manifest_fields_are_bound() {
  Key k = makeKey(7); auto bin = fakeBin(20000, 6); uint8_t sig[64];
  signApp(k, bin, "app", "1.0.0", sig);
  TEST_ASSERT_EQUAL(V_BAD_SIG, check(k, sig, 64, bin, "app", "1.0.1"));    // version edited (rollback/upgrade trick)
  TEST_ASSERT_EQUAL(V_BAD_SIG, check(k, sig, 64, bin, "other", "1.0.0"));  // another app's id
  uint8_t sha[32]; shaOf(bin, sha);
  TEST_ASSERT_EQUAL(V_BAD_SIG, verifyApp(k.pk, sig, 64, "app", "1.0.0", (uint32_t)bin.size() + 1, sha));  // size edited
}

void test_bad_sig_length() {
  Key k = makeKey(7); auto bin = fakeBin(1000, 8); uint8_t sig[64] = {1};
  TEST_ASSERT_EQUAL(V_SIG_FORMAT, check(k, sig, 63, bin, "a", "1"));
  TEST_ASSERT_EQUAL(V_SIG_FORMAT, check(k, sig, 65, bin, "a", "1"));
}

void test_embedded_public_key_is_a_valid_point() {
  // the key compiled into the launcher must not be all zeros and must reject a random signature
  uint8_t z[32] = {0};
  TEST_ASSERT_TRUE(memcmp(kPubKey, z, 32) != 0);
  uint8_t sig[64]; for (int i = 0; i < 64; i++) sig[i] = (uint8_t)(i * 7 + 1);
  uint8_t sha[32] = {0};
  TEST_ASSERT_EQUAL(V_BAD_SIG, verifyApp(kPubKey, sig, 64, "a", "1", 10, sha));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_sha256_known_vectors);
  RUN_TEST(test_ed25519_rfc8032_vector);
  RUN_TEST(test_signed_app_is_accepted);
  RUN_TEST(test_unsigned_app_is_refused);
  RUN_TEST(test_one_byte_forgery_is_refused);
  RUN_TEST(test_other_key_is_refused);
  RUN_TEST(test_manifest_fields_are_bound);
  RUN_TEST(test_bad_sig_length);
  RUN_TEST(test_embedded_public_key_is_a_valid_point);
  return UNITY_END();
}
