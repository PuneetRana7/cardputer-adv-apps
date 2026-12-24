// ESP-NOW is not available in the browser.
#pragma once
#include <Arduino.h>
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL -1
typedef struct { uint8_t peer_addr[6]; uint8_t channel; bool encrypt; int ifidx; uint8_t lmk[16]; void* priv; } esp_now_peer_info_t;
typedef struct { const uint8_t* src_addr; const uint8_t* des_addr; void* rx_ctrl; } esp_now_recv_info_t;
typedef void (*esp_now_recv_cb_t)(const esp_now_recv_info_t*, const uint8_t*, int);
static inline esp_err_t esp_now_init() { return ESP_FAIL; }
static inline esp_err_t esp_now_deinit() { return ESP_OK; }
static inline esp_err_t esp_now_register_recv_cb(esp_now_recv_cb_t) { return ESP_OK; }
static inline esp_err_t esp_now_add_peer(const esp_now_peer_info_t*) { return ESP_FAIL; }
static inline esp_err_t esp_now_send(const uint8_t*, const uint8_t*, size_t) { return ESP_FAIL; }
