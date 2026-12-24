// No radio in the browser: WiFi never connects (apps fall back to their offline path).
#pragma once
#include <Arduino.h>
typedef enum { WIFI_OFF = 0, WIFI_STA, WIFI_AP, WIFI_AP_STA } wifi_mode_t;
typedef enum { WL_NO_SHIELD = 255, WL_IDLE_STATUS = 0, WL_NO_SSID_AVAIL, WL_SCAN_COMPLETED, WL_CONNECTED, WL_CONNECT_FAILED, WL_CONNECTION_LOST, WL_DISCONNECTED } wl_status_t;
struct IPAddress { String toString() const { return "0.0.0.0"; } };
class WiFiClass {
public:
    bool mode(wifi_mode_t) { return true; }
    wl_status_t begin(const char* = nullptr, const char* = nullptr) { return WL_DISCONNECTED; }
    wl_status_t status() { return WL_DISCONNECTED; }
    bool disconnect(bool = false, bool = false) { return true; }
    bool softAP(const char*, const char* = nullptr, int = 1, int = 0, int = 4) { return false; }
    bool softAPdisconnect(bool = false) { return true; }
    IPAddress softAPIP() { return {}; }
    IPAddress localIP() { return {}; }
    String SSID() { return ""; }
    int RSSI() { return 0; }
    uint8_t* macAddress(uint8_t* m) { for (int i = 0; i < 6; i++) m[i] = (uint8_t)(0xA0 + i); return m; }
    String macAddress() { return "A0:A1:A2:A3:A4:A5"; }
    void setSleep(bool) {}
    void setTxPower(int) {}
};
extern WiFiClass WiFi;
static inline void configTime(long, int, const char*, const char* = nullptr, const char* = nullptr) {}
