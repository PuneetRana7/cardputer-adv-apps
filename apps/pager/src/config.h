// pager: personal settings. Edit, rebuild, flash.
#pragma once

#define PG_BLE_NAME      "Cardputer-pager"

// Wi-Fi + HTTP receiver. The network is the launcher's (Settings); PG_WIFI_SSID is only a fallback for a standalone flash.
// With no network at all the pager runs BLE only.
// The HTTP server also stays OFF while PG_HTTP_TOKEN is empty or still "change-me".
#define PG_WIFI_SSID     ""
#define PG_WIFI_PASS     ""
#define PG_HTTP_TOKEN    "change-me"
#define PG_HTTP_PORT     8080

#define PG_BRIGHTNESS    140      // 0..255
#define PG_VOLUME        160      // default volume 0..255 (changeable in the on-device menu)
#define PG_URGENT_REPEAT_S 30     // an unread urgent message repeats its tune every N seconds (0 = off)
