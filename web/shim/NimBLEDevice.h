// BLE is not available in the browser build: the NimBLE API as no-ops so the apps compile unchanged.
#pragma once
#include <Arduino.h>
namespace NIMBLE_PROPERTY { enum { READ = 1, READ_ENC = 2, READ_AUTHEN = 4, WRITE = 8, WRITE_NR = 16, NOTIFY = 32, INDICATE = 64 }; }
class NimBLECharacteristic;
class NimBLEServer;
class NimBLEServerCallbacks { public: virtual ~NimBLEServerCallbacks() {} virtual void onConnect(NimBLEServer*) {} virtual void onDisconnect(NimBLEServer*) {} };
class NimBLECharacteristicCallbacks { public: virtual ~NimBLECharacteristicCallbacks() {} virtual void onWrite(NimBLECharacteristic*) {} virtual void onRead(NimBLECharacteristic*) {} };
class NimBLECharacteristic {
public:
    void setValue(const uint8_t* d, size_t n) { v_.assign((const char*)d, n); }
    void setValue(const std::string& s) { v_ = s; }
    void setValue(const char* s) { v_ = s; }
    std::string getValue() { return v_; }
    bool notify(bool = true) { return false; }
    void setCallbacks(NimBLECharacteristicCallbacks*) {}
private:
    std::string v_;
};
class NimBLEService {
public:
    NimBLECharacteristic* createCharacteristic(const char*, uint32_t = 0) { return new NimBLECharacteristic(); }
    bool start() { return true; }
};
class NimBLEServer {
public:
    NimBLEService* createService(const char*) { return new NimBLEService(); }
    void advertiseOnDisconnect(bool) {}
    unsigned getConnectedCount() { return 0; }
    void setCallbacks(NimBLEServerCallbacks*) {}
};
class NimBLEAdvertising {
public:
    void addServiceUUID(const char*) {}
    void setScanResponse(bool) {}
    bool start(uint32_t = 0) { return true; }
    bool stop() { return true; }
};
class NimBLEDevice {
public:
    static bool init(const std::string&) { return true; }
    static void deinit(bool = false) {}
    static NimBLEServer* createServer() { static NimBLEServer s; return &s; }
    static NimBLEAdvertising* getAdvertising() { static NimBLEAdvertising a; return &a; }
    static void setPower(int) {}
    static bool startAdvertising() { return true; }
    static bool stopAdvertising() { return true; }
    static std::string getAddress() { return "web"; }
};
