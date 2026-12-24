// Shared volume for every Cardputer ADV firmware (one copy).
//   Fn + "-"  quieter,  Fn + "="  louder  (works on any screen, key never reaches the app); a quiet click confirms
//   the launcher's Settings screen ("s") sets the same level
//   level 0..10 in NVS namespace "vol" / key "lvl": the same for every firmware, survives reflashing
// Use in an app:
//   vol::update();            instead of M5Cardputer.update() at the top of loop()
//   vol::overlay();           at the end of loop() (draws the 1 s bar on top of the app)
//   vol::apply(base);         instead of Speaker.setVolume(base)  (base = the app's own 0..255)
//   vol::expired()            true once when the bar disappeared: apps that redraw only on demand repaint then
#pragma once
#include <M5Cardputer.h>
#include <Preferences.h>
#include <vector>
#include <type_traits>
#include "vol_core.h"

namespace vol {

struct NvsStore : Store {
  int load(int def) override {
    Preferences p; if (!p.begin("vol", false)) return def;
    int v = p.getUChar("lvl", (uint8_t)def); p.end(); return v;
  }
  void save(int l) override {
    Preferences p; if (!p.begin("vol", false)) return;
    p.putUChar("lvl", (uint8_t)l); p.end();
  }
};

struct Ctx {
  State s; NvsStore nvs; bool loaded = false; int base = 255; bool held = false; bool shown = false; bool expiredFlag = false;
  bool clickOn = false; uint8_t chVol = 255;
};
inline Ctx& ctx() { static Ctx c; return c; }
inline void ensure() { Ctx& c = ctx(); if (!c.loaded) { c.loaded = true; c.s.load(c.nvs); } }

inline int level() { ensure(); return ctx().s.level; }

// the app's own volume (0..255) goes through the shared level; call wherever Speaker.setVolume was called
inline void apply(int base) {
  ensure(); Ctx& c = ctx(); c.base = base;
  M5Cardputer.Speaker.setVolume(scale(base, c.s.level));
}

// quiet click on its own channel (CLICK_CH turned down to CLICK_CH_VOL); the channel volume is restored when it ends
inline void click() {
  Ctx& c = ctx(); auto& sp = M5Cardputer.Speaker;
  if (c.s.level <= 0 || !sp.isEnabled()) return;
  if (!c.clickOn) { c.chVol = sp.getChannelVolume(CLICK_CH); c.clickOn = true; }
  sp.setChannelVolume(CLICK_CH, CLICK_CH_VOL);
  sp.tone(clickFreq(c.s.level), CLICK_MS, CLICK_CH, false);
}
inline void clickDone() {
  Ctx& c = ctx(); auto& sp = M5Cardputer.Speaker;
  if (c.clickOn && !sp.isPlaying(CLICK_CH)) { sp.setChannelVolume(CLICK_CH, c.chVol); c.clickOn = false; }
}

// from an app's settings screen (no bar): level 0..10, clicks, saved soon after
inline void setLevel(int l) {
  ensure(); Ctx& c = ctx();
  c.s.set(l, millis()); apply(c.base); click();
}

// drop-in for M5Cardputer.update(): also handles Fn + "-" / Fn + "="
inline void update() {
  M5Cardputer.update();
  ensure(); Ctx& c = ctx();
  auto& kb = M5Cardputer.Keyboard;
  auto& list = const_cast<std::remove_cv<std::remove_reference<decltype(kb.keyList())>::type>::type&>(kb.keyList());
  bool fn = kb.keysState().fn, any = false, up = false;
  for (size_t i = 0; i < list.size(); i++) {
    char v = kb.getKeyValue(list[i]).value_first;
    if (v == '-' || v == '=') { any = true; up = (v == '='); }
  }
  if (any && (fn || c.held)) {
    if (!c.held) {
      c.held = true;
      c.s.change(up ? +1 : -1, millis());
      apply(c.base); click();
    }
    for (size_t i = list.size(); i-- > 0;) {
      char v = kb.getKeyValue(list[i]).value_first;
      if (v == '-' || v == '=') list.erase(list.begin() + i);   // the app must not see the key
    }
    kb.updateKeysState();
  } else if (!any) {
    c.held = false;
  }
  clickDone();
  c.s.flush(c.nvs, millis());
}

// the 1 s bar at the bottom of the screen; call after the app has drawn its frame
inline void overlay() {
  ensure(); Ctx& c = ctx(); uint32_t now = millis();
  if (c.s.takeExpired(now, c.shown)) c.expiredFlag = true;
  if (!c.s.visible(now)) return;
  auto& d = M5Cardputer.Display;
  int W = d.width(), H = d.height(), h = 18, y = H - h;
  d.fillRect(0, y, W, h, TFT_BLACK);
  d.drawRect(0, y, W, h, TFT_WHITE);
  d.setTextSize(1); d.setTextColor(TFT_WHITE, TFT_BLACK); d.setTextDatum(top_left);
  d.drawString("VOL", 6, y + 5);
  int x0 = 36, bw = (W - x0 - 34) / MAXL;
  for (int i = 0; i < MAXL; i++) {
    uint16_t col = i < barFill(c.s.level) ? (c.s.level == 0 ? TFT_DARKGREY : TFT_ORANGE) : 0x2104;
    d.fillRect(x0 + i * bw, y + 4, bw - 2, h - 8, col);
  }
  char n[8]; snprintf(n, sizeof n, "%d", c.s.level);
  d.drawString(n, W - 24, y + 5);
}

inline bool expired() { Ctx& c = ctx(); bool e = c.expiredFlag; c.expiredFlag = false; return e; }

}  // namespace vol
