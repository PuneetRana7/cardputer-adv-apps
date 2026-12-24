// pomodoro: defaults. Everything except the BLE name can be changed on the device (Settings screen) and is kept in NVS.
#pragma once

#define PM_BLE_NAME        "Cardputer-pomodoro"
#define PM_DEFAULT_WORK    25      // minutes
#define PM_DEFAULT_SHORT   5
#define PM_DEFAULT_LONG    15
#define PM_DEFAULT_EVERY   4       // long break after this many work sessions
#define PM_DEFAULT_VOLUME  90      // soft by default, 0..255
#define PM_BRIGHTNESS      140
#define PM_LONG_PRESS_MS   800     // BtnA hold = reset
#define PM_SD_DIR          "/pomodoro"
