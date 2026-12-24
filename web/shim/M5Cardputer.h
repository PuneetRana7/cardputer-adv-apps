// M5Cardputer for the browser: Display/Speaker/... are the M5Unified shims, the keyboard is the real Keyboard_Class fed by the page.
#pragma once
#include "Keyboard.h"
#include <M5Unified.h>

namespace m5 {
class M5_CARDPUTER {
public:
    void begin(bool enableKeyboard = true) { begin(M5Unified::config(), enableKeyboard); }
    void begin(m5::M5Unified::config_t cfg, bool enableKeyboard = true) {
        M5.begin(cfg);
        _enableKeyboard = enableKeyboard;
        if (enableKeyboard) Keyboard.begin();
    }
    void update(void) {
        M5.update();
        if (_enableKeyboard) { Keyboard.updateKeyList(); Keyboard.updateKeysState(); }
    }
    M5GFX& Display = M5.Display;
    M5GFX& Lcd = Display;
    Power_Class& Power = M5.Power;
    Speaker_Class& Speaker = M5.Speaker;
    Mic_Class& Mic = M5.Mic;
    Button_Class& BtnA = M5.BtnA;
    Keyboard_Class Keyboard;
private:
    bool _enableKeyboard = true;
};
}  // namespace m5
extern m5::M5_CARDPUTER M5Cardputer;
