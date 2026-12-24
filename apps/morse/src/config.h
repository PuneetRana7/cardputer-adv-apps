// morse: personal settings. Edit, rebuild, flash. WPM, tone, volume, transport and pair code are also in the on-device menu.
#pragma once

#define MC_BLE_NAME      "Cardputer-morse"
#define MC_DEFAULT_WPM   15          // 5..40
#define MC_DEFAULT_TONE  700         // sidetone, Hz
#define MC_DEFAULT_VOL   160         // 0..255
#define MC_DEFAULT_CODE  1234        // pair code 0000..9999: two boards with the same code hear each other
#define MC_BRIGHTNESS    140
#define MC_ESPNOW_CHANNEL 1          // both boards must use the same Wi-Fi channel
