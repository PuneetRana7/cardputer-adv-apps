// Shared settings for every Cardputer ADV firmware. Values are set on the launcher's Settings screen ("s")
// and live in NVS, which every firmware on the device shares (it survives flashing another app).
//   settings::wifi(ssid, pass)        the launcher's Wi-Fi (the same one the catalog updater uses); false when none is saved
//   settings::wifiOr(ssid, pass, own, ownPass)   shared network first, the app's own as a fallback (standalone firmware)
//   settings::setWifi / forgetWifi    write the shared network (the launcher, or an app's own "Wi-Fi" prompt)
//   settings::micLevel / setMicLevel  microphone gain 0..10
//   settings::applyMic()              call right before M5Cardputer.Mic.begin(): sets the gain from the settings
//   volume: lib/shared_volume (vol::level / vol::setLevel), the launcher shows it on the same screen
// platformio.ini: -I${PROJECT_DIR}/../../lib/shared_settings
#pragma once
#include <M5Cardputer.h>
#include <Preferences.h>
#include "settings_core.h"

namespace settings {

inline bool wifi(String& ssid, String& pass) {
  Preferences p; ssid = ""; pass = "";
  if (!p.begin("launcher", true)) return false;   // read-only: fails (no data) when the namespace was never written
  ssid = p.getString("ssid", ""); pass = p.getString("pass", ""); p.end();
  return ssid.length() > 0;
}

// 0 none, 1 shared (the launcher's), 2 the app's own (ownSsid/ownPass)
inline int wifiOr(String& ssid, String& pass, const String& ownSsid, const String& ownPass) {
  String s, p; wifi(s, p);
  const char *rs, *rp;
  int r = pickWifi(s.c_str(), p.c_str(), ownSsid.c_str(), ownPass.c_str(), &rs, &rp);
  ssid = rs; pass = rp; return r;
}

inline void setWifi(const String& ssid, const String& pass) {
  Preferences p; if (!p.begin("launcher", false)) return;
  p.putString("ssid", ssid); p.putString("pass", pass); p.end();
}
inline void forgetWifi() { setWifi("", ""); }

inline int micLevel() {
  Preferences p; if (!p.begin("settings", true)) return MIC_DEF;
  int v = p.getUChar("mic", (uint8_t)MIC_DEF); p.end(); return clampMic(v);
}
inline void setMicLevel(int l) {
  Preferences p; if (!p.begin("settings", false)) return;
  p.putUChar("mic", (uint8_t)clampMic(l)); p.end();
}

inline void applyMic(int level) {
  auto c = M5Cardputer.Mic.config();
  c.magnification = micMag(level);
  M5Cardputer.Mic.config(c);
}
inline void applyMic() { applyMic(micLevel()); }

}  // namespace settings
