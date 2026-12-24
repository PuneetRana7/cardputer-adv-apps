// The microSD card is not there in the browser: SD.begin() fails, apps take their "no card" path.
#pragma once
#include <Arduino.h>
#include <SPI.h>
#define FILE_READ "r"
#define FILE_WRITE "w"
#define FILE_APPEND "a"
class File {
public:
    explicit operator bool() const { return false; }
    size_t read(uint8_t*, size_t) { return 0; }
    int read() { return -1; }
    int available() { return 0; }
    size_t write(const uint8_t*, size_t) { return 0; }
    size_t write(uint8_t) { return 0; }
    size_t print(const char*) { return 0; }
    size_t println(const char* = "") { return 0; }
    size_t printf(const char*, ...) { return 0; }
    String readStringUntil(char) { return ""; }
    String readString() { return ""; }
    bool seek(uint32_t) { return false; }
    size_t size() const { return 0; }
    size_t position() const { return 0; }
    void flush() {}
    void close() {}
    bool isDirectory() const { return false; }
    const char* name() const { return ""; }
    File openNextFile() { return File(); }
};
class SDClass {
public:
    bool begin(int = -1, SPIClass& = SPI, uint32_t = 0, const char* = "/sd", uint8_t = 5, bool = false) { return false; }
    void end() {}
    File open(const char*, const char* = FILE_READ, bool = false) { return File(); }
    File open(const String& p, const char* m = FILE_READ) { return open(p.c_str(), m); }
    bool exists(const char*) { return false; }
    bool exists(const String&) { return false; }
    bool mkdir(const char*) { return false; }
    bool remove(const char*) { return false; }
    bool remove(const String&) { return false; }
    bool rmdir(const char*) { return false; }
    uint64_t cardSize() { return 0; }
    uint64_t totalBytes() { return 0; }
    uint64_t usedBytes() { return 0; }
};
extern SDClass SD;
