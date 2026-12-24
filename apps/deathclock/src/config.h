// deathclock: personal settings. Edit, rebuild, flash.
// The host-side interval must equal DC_INTERVAL_S: `deadhand run --interval 60m` (the host sends it in `hello`,
// which overrides this value on the device, so both always agree; this one is used while no host is connected).
#pragma once

#define DC_BLE_NAME        "Cardputer-deathclock"
#define DC_DEFAULT_ID      "deathclock"      // label inside every pulse; the host can override it (--id)

#define DC_INTERVAL_S      3600              // 60 minutes
#define DC_SEQUENCE        {3, 9, 14, 20, 27, 35}   // numbers to type, in order, then Enter
#define DC_SHOW_HINT       true              // show the sequence under the input line

#define DC_BRIGHTNESS      140               // 0..255
#define DC_SOUND           true              // false = silent device (BtnA toggles mute at runtime)
#define DC_VOLUME          160               // 0..255
#define DC_BEEP_BEGIN_S    240               // periodic beep from this many seconds left
#define DC_BEEP_PERIOD_S   20                // ... one beep every N seconds
#define DC_SIREN_BEGIN_S   60                // continuous siren from this many seconds left (last minute)
