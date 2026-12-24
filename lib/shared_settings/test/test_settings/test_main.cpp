#include <unity.h>
#include <string.h>
#include "settings_core.h"
using namespace settings;

void setUp() {}
void tearDown() {}

void test_mic_levels() {
  TEST_ASSERT_EQUAL(0, clampMic(-3));
  TEST_ASSERT_EQUAL(10, clampMic(42));
  TEST_ASSERT_EQUAL(16, micMag(MIC_OLD_LEVEL));        // the old fixed gain is still reachable
  TEST_ASSERT_TRUE(micMag(MIC_DEF) > 16);              // the default is louder than before
  TEST_ASSERT_EQUAL(250, micPercent(MIC_DEF));
  for (int l = 1; l <= MIC_MAXL; l++) TEST_ASSERT_TRUE(micMag(l) > micMag(l - 1));   // every step is louder
  TEST_ASSERT_TRUE(micMag(MIC_MAXL) <= 255);           // fits the uint8_t field of mic_config_t
  TEST_ASSERT_EQUAL(micMag(0), micMag(-1));
  TEST_ASSERT_EQUAL(micMag(10), micMag(11));
}

void test_wifi_shared_first() {
  const char *s, *p;
  TEST_ASSERT_EQUAL(1, pickWifi("Home", "pw", "Old", "oldpw", &s, &p));
  TEST_ASSERT_EQUAL_STRING("Home", s); TEST_ASSERT_EQUAL_STRING("pw", p);
}

void test_wifi_own_fallback_and_none() {
  const char *s, *p;
  TEST_ASSERT_EQUAL(2, pickWifi("", "", "Old", "oldpw", &s, &p));
  TEST_ASSERT_EQUAL_STRING("Old", s); TEST_ASSERT_EQUAL_STRING("oldpw", p);
  TEST_ASSERT_EQUAL(2, pickWifi(nullptr, nullptr, "Old", nullptr, &s, &p));
  TEST_ASSERT_EQUAL_STRING("", p);
  TEST_ASSERT_EQUAL(0, pickWifi("", "x", "", "y", &s, &p));
  TEST_ASSERT_EQUAL_STRING("", s);
  TEST_ASSERT_EQUAL(1, pickWifi("Open", "", "", "", &s, &p));   // open network: empty password is fine
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_mic_levels);
  RUN_TEST(test_wifi_shared_first);
  RUN_TEST(test_wifi_own_fallback_and_none);
  return UNITY_END();
}
