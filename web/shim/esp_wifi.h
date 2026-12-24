#pragma once
#include <esp_now.h>
typedef enum { WIFI_SECOND_CHAN_NONE = 0, WIFI_SECOND_CHAN_ABOVE, WIFI_SECOND_CHAN_BELOW } wifi_second_chan_t;
#define WIFI_IF_STA 0
static inline esp_err_t esp_wifi_set_channel(uint8_t, wifi_second_chan_t) { return ESP_OK; }
static inline esp_err_t esp_wifi_set_ps(int) { return ESP_OK; }
