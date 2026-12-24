// Make an app return to the launcher. Add to the app:
//   #include <launcher_return.h>            (platformio.ini: -I${PROJECT_DIR}/../launcher/return)
//   setup():  launcher::armReturn();         first thing after M5Cardputer.begin()
//   loop():   launcher::poll();              right after M5Cardputer.update() / vol::update()
//
// The way out: BtnA (G0) held 1.5 s (or holdMs). A short press stays the app's; the Esc key is always the app's.
//
// How it works: the launcher starts an app from the ota_0 partition by pointing otadata at it. armReturn() erases
// otadata again, so ANY next reset (BtnA held 1.5 s -> poll(), power switch, crash, watchdog) boots the factory
// partition = the launcher. An app that was not started by the launcher (no factory partition) is left alone.
#pragma once
#include <M5Cardputer.h>
#include <esp_partition.h>
#include <esp_system.h>

namespace launcher {

inline bool present() {
  static int8_t p = -1;   // the partition table does not change while running
  if (p < 0) p = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, nullptr) != nullptr;
  return p == 1;
}

inline void armReturn() {
  if (!present()) return;
  const esp_partition_t* od = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_OTA, nullptr);
  if (od) esp_partition_erase_range(od, 0, od->size);
}

inline void leave() {
  armReturn();   // in case something re-armed the app meanwhile
  M5Cardputer.Display.fillScreen(0);
  esp_restart();
}

// BtnA (G0) held for holdMs -> restart into the launcher. Short presses stay free for the app.
inline void poll(uint32_t holdMs = 1500) {
  if (M5Cardputer.BtnA.pressedFor(holdMs)) leave();
}

}  // namespace launcher
