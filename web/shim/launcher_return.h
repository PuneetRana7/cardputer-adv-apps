// Browser stand-in for lib/launcher_return: there is no launcher in the page, so the hooks do nothing
// (BtnA never leaves the app here).
#pragma once
#include <M5Cardputer.h>
namespace launcher {
inline bool present() { return false; }
inline void armReturn() {}
inline void leave() {}
inline void poll(uint32_t = 1500) {}
}
