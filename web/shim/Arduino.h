// Minimal Arduino core for the browser build (Emscripten). Not the real Arduino: only what the Cardputer apps use.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>
#include <time.h>
#include <string>
#include <algorithm>
#include <vector>
#include <memory>

using std::min;
using std::max;
typedef bool boolean;
typedef uint8_t byte;
#define PROGMEM
#define PSTR(x) (x)
#define pgm_read_byte(a) (*(const uint8_t*)(a))
#define pgm_read_word(a) (*(const uint16_t*)(a))
#define pgm_read_dword(a) (*(const uint32_t*)(a))
#define pgm_read_float(a) (*(const float*)(a))
#define IRAM_ATTR
#define DRAM_ATTR
#define RTC_DATA_ATTR
#define F(x) (x)
#define HIGH 1
#define LOW 0
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#define LED_BUILTIN 0
#define constrain(a, lo, hi) ((a) < (lo) ? (lo) : ((a) > (hi) ? (hi) : (a)))
#define DEC 10
#define HEX 16
#define BIN 2

unsigned long millis(void);
unsigned long micros(void);
void delay(unsigned long ms);          // yields to the browser (and to other tasks)
void delayMicroseconds(unsigned int us);
static inline void yield(void) { delay(0); }
uint32_t esp_random(void);
long random(long max);
long random(long min, long max);
void randomSeed(unsigned long s);
static inline long map(long x, long a, long b, long c, long d) { return (x - a) * (d - c) / (b - a) + c; }
static inline void pinMode(int, int) {}
static inline void digitalWrite(int, int) {}
static inline int digitalRead(int) { return 0; }
static inline int analogRead(int) { return 0; }
static inline uint32_t getCpuFrequencyMhz() { return 240; }
static inline uint32_t xPortGetCoreID() { return 0; }

class String {
public:
    String() {}
    String(const char* s) : s_(s ? s : "") {}
    String(const std::string& s) : s_(s) {}
    String(char c) : s_(1, c) {}
    String(int v) : s_(std::to_string(v)) {}
    String(unsigned v) : s_(std::to_string(v)) {}
    String(long v) : s_(std::to_string(v)) {}
    String(unsigned long v) : s_(std::to_string(v)) {}
    String(float v, int d = 2) { char b[40]; snprintf(b, sizeof b, "%.*f", d, v); s_ = b; }
    String(double v, int d = 2) { char b[40]; snprintf(b, sizeof b, "%.*f", d, v); s_ = b; }
    unsigned length() const { return (unsigned)s_.size(); }
    const char* c_str() const { return s_.c_str(); }
    bool isEmpty() const { return s_.empty(); }
    char charAt(unsigned i) const { return i < s_.size() ? s_[i] : 0; }
    char operator[](unsigned i) const { return charAt(i); }
    char& operator[](unsigned i) { return s_[i]; }
    String& operator+=(const String& o) { s_ += o.s_; return *this; }
    String& operator+=(const char* o) { s_ += o; return *this; }
    String& operator+=(char c) { s_ += c; return *this; }
    String operator+(const String& o) const { return String(s_ + o.s_); }
    String operator+(const char* o) const { return String(s_ + o); }
    bool operator==(const String& o) const { return s_ == o.s_; }
    bool operator==(const char* o) const { return s_ == o; }
    bool operator!=(const String& o) const { return s_ != o.s_; }
    bool operator!=(const char* o) const { return s_ != o; }
    bool operator<(const String& o) const { return s_ < o.s_; }
    bool equals(const char* o) const { return s_ == o; }
    bool equalsIgnoreCase(const String& o) const {
        if (o.s_.size() != s_.size()) return false;
        for (size_t i = 0; i < s_.size(); i++) if (tolower(s_[i]) != tolower(o.s_[i])) return false;
        return true;
    }
    int indexOf(char c, unsigned from = 0) const { auto p = s_.find(c, from); return p == std::string::npos ? -1 : (int)p; }
    int indexOf(const String& t, unsigned from = 0) const { auto p = s_.find(t.s_, from); return p == std::string::npos ? -1 : (int)p; }
    int lastIndexOf(char c) const { auto p = s_.rfind(c); return p == std::string::npos ? -1 : (int)p; }
    String substring(unsigned a) const { return a >= s_.size() ? String() : String(s_.substr(a)); }
    String substring(unsigned a, unsigned b) const { return a >= s_.size() ? String() : String(s_.substr(a, b > a ? b - a : 0)); }
    bool startsWith(const String& p) const { return s_.compare(0, p.s_.size(), p.s_) == 0; }
    bool endsWith(const String& p) const { return s_.size() >= p.s_.size() && s_.compare(s_.size() - p.s_.size(), p.s_.size(), p.s_) == 0; }
    void trim() { size_t a = s_.find_first_not_of(" \t\r\n"); if (a == std::string::npos) { s_.clear(); return; } size_t b = s_.find_last_not_of(" \t\r\n"); s_ = s_.substr(a, b - a + 1); }
    void toLowerCase() { for (auto& c : s_) c = (char)tolower(c); }
    void toUpperCase() { for (auto& c : s_) c = (char)toupper(c); }
    void replace(const String& a, const String& b) { if (a.s_.empty()) return; size_t p = 0; while ((p = s_.find(a.s_, p)) != std::string::npos) { s_.replace(p, a.s_.size(), b.s_); p += b.s_.size(); } }
    void remove(unsigned i, unsigned n = 0xFFFFFFFF) { if (i < s_.size()) s_.erase(i, n); }
    void reserve(unsigned n) { s_.reserve(n); }
    bool concat(const char* p, unsigned n) { s_.append(p, n); return true; }
    bool concat(const char* p) { s_ += p; return true; }
    bool concat(char c) { s_ += c; return true; }
    bool concat(const String& o) { s_ += o.s_; return true; }
    long toInt() const { return strtol(s_.c_str(), nullptr, 10); }
    float toFloat() const { return strtof(s_.c_str(), nullptr); }
    operator const char*() const { return s_.c_str(); }
    const std::string& std() const { return s_; }
private:
    std::string s_;
};
static inline String operator+(const char* a, const String& b) { return String(a) + b; }

class HardwareSerial {
public:
    void begin(unsigned long = 115200, uint32_t = 0, int = -1, int = -1) {}
    void end() {}
    void setTxBufferSize(size_t) {}
    void setRxBufferSize(size_t) {}
    void flush() {}
    explicit operator bool() const { return true; }
    int available();               // bytes the page fed to the "serial port" (cp_serial_feed)
    int read();
    int peek();
    size_t write(uint8_t c) { putchar(c); return 1; }
    size_t write(const uint8_t* b, size_t n) { for (size_t i = 0; i < n; i++) putchar(b[i]); return n; }
    size_t print(const char* s) { fputs(s, stdout); return strlen(s); }
    size_t print(const String& s) { return print(s.c_str()); }
    size_t print(char c) { putchar(c); return 1; }
    size_t print(int v, int base = 10) { return printNum((long)v, base); }
    size_t print(unsigned v, int base = 10) { return printNum((long)v, base); }
    size_t print(long v, int base = 10) { return printNum(v, base); }
    size_t print(unsigned long v, int base = 10) { return printNum((long)v, base); }
    size_t print(double v, int d = 2) { return (size_t)printf("%.*f", d, v); }
    size_t println() { putchar('\n'); fflush(stdout); return 1; }
    template <class T> size_t println(T v) { size_t n = print(v); println(); return n + 1; }
    template <class T> size_t println(T v, int b) { size_t n = print(v, b); println(); return n + 1; }
    size_t printf(const char* f, ...) __attribute__((format(printf, 2, 3))) {
        va_list a; va_start(a, f); int n = vprintf(f, a); va_end(a); return (size_t)n;
    }
private:
    size_t printNum(long v, int base) { if (base == 16) return (size_t)::printf("%lx", v); if (base == 2) { size_t n = 0; for (int i = 31; i >= 0; i--) { putchar(((v >> i) & 1) ? '1' : '0'); n++; } return n; } return (size_t)::printf("%ld", v); }
};
extern HardwareSerial Serial;

// FreeRTOS in the minimum: each task is a cooperative fiber, switched at delay()/vTaskDelay().
typedef void* TaskHandle_t;
typedef void (*TaskFunction_t)(void*);
typedef int BaseType_t;
typedef uint32_t TickType_t;
#define portTICK_PERIOD_MS 1
#define pdMS_TO_TICKS(ms) (ms)
#define pdPASS 1
#define pdTRUE 1
#define pdFALSE 0
struct portMUX_TYPE { int x; };
#define portMUX_INITIALIZER_UNLOCKED {0}
#define portENTER_CRITICAL(m) ((void)(m))
#define portEXIT_CRITICAL(m) ((void)(m))
BaseType_t xTaskCreatePinnedToCore(TaskFunction_t fn, const char* name, uint32_t stack, void* arg, int prio, TaskHandle_t* h, int core);
static inline BaseType_t xTaskCreate(TaskFunction_t fn, const char* name, uint32_t stack, void* arg, int prio, TaskHandle_t* h) { return xTaskCreatePinnedToCore(fn, name, stack, arg, prio, h, 0); }
static inline void vTaskDelay(uint32_t ticks) { delay(ticks); }
static inline void vTaskDelete(TaskHandle_t) {}
static inline uint32_t xTaskGetTickCount() { return (uint32_t)millis(); }
static inline uint32_t esp_get_free_heap_size() { return 200000; }
static inline uint32_t esp_get_minimum_free_heap_size() { return 200000; }
static inline void esp_restart() { }
struct EspClass {
    uint32_t getFreeHeap() { return 200000; }
    uint32_t getHeapSize() { return 300000; }
    uint32_t getFreePsram() { return 0; }
    uint32_t getChipRevision() { return 0; }
    uint64_t getEfuseMac() { return 0xC0FFEE000001ULL; }
    void restart() {}
    const char* getSdkVersion() { return "web"; }
    uint32_t getSketchSize() { return 1000000; }
    uint32_t getFlashChipSize() { return 8 * 1024 * 1024; }
};
extern EspClass ESP;
