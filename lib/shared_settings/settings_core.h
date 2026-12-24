// Shared settings: pure logic (no Arduino), unit-tested natively.
// Set in the launcher ("s" Settings), applied by every app at start:
//   Wi-Fi     NVS "launcher" / "ssid", "pass"   (the launcher's catalog network: one store, not a second copy)
//   volume    NVS "vol" / "lvl"                  (lib/shared_volume)
//   mic gain  NVS "settings" / "mic"             0..10, see micMag()
#pragma once
#include <stdint.h>

namespace settings {

constexpr int MIC_MAXL = 10;
constexpr int MIC_DEF = 6;          // default: 2.5x the old fixed gain
constexpr int MIC_OLD_LEVEL = 2;    // the level that equals the old fixed M5 default (magnification 16)

inline int clampMic(int l) { return l < 0 ? 0 : (l > MIC_MAXL ? MIC_MAXL : l); }

// M5Unified Mic magnification (software multiplier, the library clips to int16) for a level 0..10.
// 16 was the fixed value in the first versions. Roughly +2..3 dB per step, level 10 = 6x (+15.6 dB).
inline uint8_t micMag(int level) {
  static const uint8_t T[MIC_MAXL + 1] = {8, 12, 16, 20, 26, 32, 40, 48, 60, 76, 96};
  return T[clampMic(level)];
}
// percent of the old gain, for the settings screen ("x2.5")
inline int micPercent(int level) { return micMag(level) * 100 / 16; }

// Which Wi-Fi an app uses: the launcher's network when one is saved, otherwise the app's own (standalone firmware, old config).
// Returns 0 = none, 1 = shared, 2 = the app's own. Pointers are set to the chosen pair.
inline int pickWifi(const char* sharedSsid, const char* sharedPass, const char* ownSsid, const char* ownPass,
                    const char** ssid, const char** pass) {
  if (sharedSsid && sharedSsid[0]) { *ssid = sharedSsid; *pass = sharedPass ? sharedPass : ""; return 1; }
  if (ownSsid && ownSsid[0]) { *ssid = ownSsid; *pass = ownPass ? ownPass : ""; return 2; }
  *ssid = ""; *pass = ""; return 0;
}

}  // namespace settings
