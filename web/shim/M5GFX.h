// M5GFX for the browser: the real LovyanGFX drawing code (sprites, fonts, text), no panels.
// M5Canvas = real LGFX_Sprite. The "display" is one more 240x135 sprite that the page reads straight from wasm memory.
#pragma once
#ifndef LGFX_SDL
#define LGFX_SDL
#endif
#ifdef setFont
#undef setFont
#endif
#define LGFX_USE_V1
#include "lgfx/v1/gitTagVersion.h"
#include "lgfx/v1/platforms/device.hpp"
#include "lgfx/v1/platforms/common.hpp"
#include "lgfx/v1/LGFXBase.hpp"
#include "lgfx/v1/LGFX_Sprite.hpp"
#include <vector>
#include <memory>

class M5GFX : public lgfx::LGFX_Sprite {
public:
    M5GFX() : lgfx::LGFX_Sprite() {}
    bool begin() {
        if (!_buf) { setColorDepth(16); createSprite(240, 135); fillScreen(0); _buf = true; }
        return true;
    }
    // the real panel is 135x240 turned by setRotation(1); here it already is 240x135
    void setRotation(uint_fast8_t) {}
    void setBrightness(uint8_t b) { brightness_ = b; }
    uint8_t getBrightness() const { return brightness_; }
    void sleep() {}
    void wakeup() {}
    void powerSave(bool) {}
    void powerSaveOn() {}
    void powerSaveOff() {}
    uint8_t brightness_ = 128;
private:
    bool _buf = false;
};

typedef lgfx::LGFX_Sprite M5Canvas;
using lgfx::textdatum_t;
using lgfx::top_left;
using lgfx::top_center;
using lgfx::top_right;
using lgfx::middle_left;
using lgfx::middle_center;
using lgfx::middle_right;
using lgfx::bottom_left;
using lgfx::bottom_center;
using lgfx::bottom_right;
using lgfx::baseline_left;
using lgfx::baseline_center;
using lgfx::baseline_right;

// old ILI9341-style colour names that M5GFX exposes globally
namespace ili9341_colors_web {
static constexpr int BLACK = 0x0000, NAVY = 0x000F, DARKGREEN = 0x03E0, DARKCYAN = 0x03EF, MAROON = 0x7800, PURPLE = 0x780F, OLIVE = 0x7BE0,
  LIGHTGREY = 0xC618, DARKGREY = 0x7BEF, BLUE = 0x001F, GREEN = 0x07E0, CYAN = 0x07FF, RED = 0xF800, MAGENTA = 0xF81F, YELLOW = 0xFFE0,
  WHITE = 0xFFFF, ORANGE = 0xFDA0, GREENYELLOW = 0xB7E0, PINK = 0xFE19;
}
using namespace ili9341_colors_web;
