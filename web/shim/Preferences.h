// NVS for the browser: Preferences backed by localStorage ("cp:<namespace>:<key>"), same API as Arduino-ESP32.
#pragma once
#include <Arduino.h>
class Preferences {
public:
    bool begin(const char* name, bool readOnly = false, const char* = nullptr);
    void end() { open_ = false; }
    bool clear();
    bool remove(const char* key);
    bool isKey(const char* key);
    size_t putBytes(const char* key, const void* v, size_t n);
    size_t getBytes(const char* key, void* buf, size_t max);
    size_t getBytesLength(const char* key);
    size_t putBool(const char* k, bool v) { return putBytes(k, &v, 1); }
    size_t putChar(const char* k, int8_t v) { return putBytes(k, &v, 1); }
    size_t putUChar(const char* k, uint8_t v) { return putBytes(k, &v, 1); }
    size_t putShort(const char* k, int16_t v) { return putBytes(k, &v, 2); }
    size_t putUShort(const char* k, uint16_t v) { return putBytes(k, &v, 2); }
    size_t putInt(const char* k, int32_t v) { return putBytes(k, &v, 4); }
    size_t putUInt(const char* k, uint32_t v) { return putBytes(k, &v, 4); }
    size_t putLong(const char* k, int32_t v) { return putBytes(k, &v, 4); }
    size_t putULong(const char* k, uint32_t v) { return putBytes(k, &v, 4); }
    size_t putLong64(const char* k, int64_t v) { return putBytes(k, &v, 8); }
    size_t putULong64(const char* k, uint64_t v) { return putBytes(k, &v, 8); }
    size_t putFloat(const char* k, float v) { return putBytes(k, &v, 4); }
    size_t putDouble(const char* k, double v) { return putBytes(k, &v, 8); }
    size_t putString(const char* k, const char* v) { return putBytes(k, v, strlen(v) + 1) ? strlen(v) : 0; }
    size_t putString(const char* k, const String& v) { return putString(k, v.c_str()); }
    bool getBool(const char* k, bool d = false) { return get<bool>(k, d); }
    int8_t getChar(const char* k, int8_t d = 0) { return get<int8_t>(k, d); }
    uint8_t getUChar(const char* k, uint8_t d = 0) { return get<uint8_t>(k, d); }
    int16_t getShort(const char* k, int16_t d = 0) { return get<int16_t>(k, d); }
    uint16_t getUShort(const char* k, uint16_t d = 0) { return get<uint16_t>(k, d); }
    int32_t getInt(const char* k, int32_t d = 0) { return get<int32_t>(k, d); }
    uint32_t getUInt(const char* k, uint32_t d = 0) { return get<uint32_t>(k, d); }
    int32_t getLong(const char* k, int32_t d = 0) { return get<int32_t>(k, d); }
    uint32_t getULong(const char* k, uint32_t d = 0) { return get<uint32_t>(k, d); }
    int64_t getLong64(const char* k, int64_t d = 0) { return get<int64_t>(k, d); }
    uint64_t getULong64(const char* k, uint64_t d = 0) { return get<uint64_t>(k, d); }
    float getFloat(const char* k, float d = 0) { return get<float>(k, d); }
    double getDouble(const char* k, double d = 0) { return get<double>(k, d); }
    String getString(const char* k, String d = String());
    size_t getString(const char* k, char* buf, size_t max) {
        size_t n = getBytes(k, buf, max ? max - 1 : 0); if (max) buf[n < max ? n : max - 1] = 0; return n;
    }
    size_t freeEntries() { return 500; }
private:
    template <class T> T get(const char* k, T d) { T v; return getBytes(k, &v, sizeof v) == sizeof v ? v : d; }
    std::string ns_;
    bool open_ = false;
};
