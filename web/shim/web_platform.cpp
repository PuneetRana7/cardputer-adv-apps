// Browser platform layer: scheduler (setup/loop + FreeRTOS-style tasks as cooperative fibers), time, NVS, sound, sensors.
// All page-side work is in runtime/cardputer.js (window.CP); this file only calls into it.
#include <Arduino.h>
#include <M5Unified.h>
#include <M5Cardputer.h>
#include <Preferences.h>
#include <emscripten.h>
#include <emscripten/fiber.h>
#include <emscripten/html5.h>

m5::M5Unified M5 __attribute__((init_priority(101)));   // before the apps' static M5Canvas(&M5Cardputer.Display)
m5::M5_CARDPUTER M5Cardputer __attribute__((init_priority(102)));
HardwareSerial Serial;
EspClass ESP;

void setup();
void loop();

// ---- page <-> wasm glue (window.CP is created by runtime/cardputer.js before the module starts) ----
EM_JS(void, cp_fb_register, (void* ptr, int w, int h), { if (CP.fb) CP.fb(ptr, w, h, HEAPU8); });
EM_JS(int, cp_keys_read_js, (int* out, int max), {
  const k = CP.keys(); let n = 0;
  for (let i = 0; i < k.length && n < max; i++) { HEAP32[(out >> 2) + 2 * n] = k[i][0]; HEAP32[(out >> 2) + 2 * n + 1] = k[i][1]; n++; }
  return n;
});
EM_JS(int, cp_btn_state, (), { return CP.btn(); });
EM_JS(int, cp_imu_read, (float* ax, float* ay, float* az), {
  const a = CP.imu(); HEAPF32[ax >> 2] = a[0]; HEAPF32[ay >> 2] = a[1]; HEAPF32[az >> 2] = a[2]; return 1;
});
EM_JS(void, cp_time_now, (int* v), {
  const d = new Date(); const a = [d.getFullYear(), d.getMonth() + 1, d.getDate(), d.getHours(), d.getMinutes(), d.getSeconds(), d.getDay()];
  for (let i = 0; i < 7; i++) HEAP32[(v >> 2) + i] = a[i];
});
EM_JS(void, cp_snd_tone, (float f, uint32_t ms, int ch, int stop), { CP.snd.tone(f, ms, ch, stop); });
EM_JS(void, cp_snd_pcm, (const void* p, size_t n, uint32_t rate, int stereo, uint32_t rep, int ch, int stop, int kind), {
  let a;
  if (kind == 2) a = HEAP16.slice(p >> 1, (p >> 1) + n);
  else if (kind == 1) a = HEAPU8.slice(p, p + n);
  else a = HEAP8.slice(p, p + n);
  CP.snd.pcm(a, kind, rate, stereo, rep, ch, stop);
});
EM_JS(void, cp_snd_stop, (int ch), { CP.snd.stop(ch); });
EM_JS(void, cp_snd_volume, (int v, int ch), { CP.snd.volume(v, ch); });
EM_JS(double, cp_snd_ahead_ms, (int ch), { return CP.snd.ahead(ch); });
EM_JS(int, cp_snd_tone_active, (int ch), { return CP.snd.toneActive(ch) ? 1 : 0; });
EM_JS(int, cp_mic_start, (uint32_t rate), { return CP.mic.start(rate) ? 1 : 0; });
EM_JS(void, cp_mic_stop, (), { CP.mic.stop(); });
EM_JS(size_t, cp_mic_read, (int16_t* dst, size_t n, uint32_t rate), { return CP.mic.read(HEAP16, dst >> 1, n, rate); });
EM_JS(int, cp_serial_avail_js, (), { return CP.serial ? CP.serial.available() : 0; });
EM_JS(int, cp_serial_read_js, (), { return CP.serial ? CP.serial.read() : -1; });
EM_JS(int, cp_ls_get, (const char* ns, const char* key, void* buf, int max), {
  const v = CP.ls.get(UTF8ToString(ns), UTF8ToString(key)); if (!v) return -1;
  HEAPU8.set(v.subarray(0, Math.min(v.length, max)), buf); return v.length;
});
EM_JS(void, cp_ls_set, (const char* ns, const char* key, const void* data, int n), { CP.ls.set(UTF8ToString(ns), UTF8ToString(key), HEAPU8.slice(data, data + n)); });
EM_JS(void, cp_ls_remove, (const char* ns, const char* key), { CP.ls.remove(UTF8ToString(ns), UTF8ToString(key)); });
EM_JS(void, cp_ls_clear, (const char* ns), { CP.ls.clear(UTF8ToString(ns)); });

extern "C" int cp_keys_read(int* out, int max) { return cp_keys_read_js(out, max); }

// ---- time / random ----
unsigned long millis(void) { return (unsigned long)emscripten_get_now(); }
unsigned long micros(void) { return (unsigned long)(emscripten_get_now() * 1000.0); }
void delayMicroseconds(unsigned int) {}
uint32_t esp_random(void) { return (uint32_t)(emscripten_random() * 4294967296.0); }
long random(long mx) { return mx <= 0 ? 0 : (long)(emscripten_random() * mx); }
long random(long mn, long mx) { return mx <= mn ? mn : mn + random(mx - mn); }
void randomSeed(unsigned long) {}
int HardwareSerial::available() { return cp_serial_avail_js(); }
int HardwareSerial::read() { return cp_serial_read_js(); }
int HardwareSerial::peek() { return -1; }

// ---- scheduler: every context (the Arduino setup/loop, each task) is a fiber; only this loop returns control to the browser ----
namespace {
struct Task {
  emscripten_fiber_t fib;
  void* cstack; void* astack;
  TaskFunction_t fn; void* arg;
  double wake; bool done;
};
std::vector<Task*> g_tasks;
Task* g_cur = nullptr;
emscripten_fiber_t g_sched;
alignas(16) char g_sched_astack[1 << 16];

void taskEntry(void* p) {
  Task* t = (Task*)p;
  t->fn(t->arg);
  t->done = true;
  emscripten_fiber_swap(&t->fib, &g_sched);
}
void arduinoMain(void*) {
  setup();
  for (;;) { loop(); delay(1); }
}
Task* spawn(TaskFunction_t fn, void* arg, size_t cstack) {
  Task* t = new Task();
  t->fn = fn; t->arg = arg; t->done = false; t->wake = emscripten_get_now();
  t->cstack = aligned_alloc(16, cstack);
  size_t as = 1 << 17;
  t->astack = aligned_alloc(16, as);
  emscripten_fiber_init(&t->fib, taskEntry, t, t->cstack, cstack, t->astack, as);
  g_tasks.push_back(t);
  return t;
}
void present() { cp_fb_register(M5.Display.getBuffer(), M5.Display.width(), M5.Display.height()); }
}  // namespace

void delay(unsigned long ms) {
  if (!g_cur) { emscripten_sleep((unsigned)ms); return; }
  g_cur->wake = emscripten_get_now() + (double)ms;
  emscripten_fiber_swap(&g_cur->fib, &g_sched);
}

BaseType_t xTaskCreatePinnedToCore(TaskFunction_t fn, const char*, uint32_t stack, void* arg, int, TaskHandle_t* h, int) {
  size_t cs = (size_t)stack * 4; if (cs < (1 << 18)) cs = 1 << 18;
  Task* t = spawn(fn, arg, cs);
  if (h) *h = t;
  return pdPASS;
}

int main() {
  emscripten_fiber_init_from_current_context(&g_sched, g_sched_astack, sizeof g_sched_astack);
  spawn(arduinoMain, nullptr, 1 << 20);
  double lastYield = emscripten_get_now();
  size_t rr = 0;
  for (;;) {
    double now = emscripten_get_now();
    Task* pick = nullptr; double minWake = 1e300;
    size_t n = g_tasks.size();
    for (size_t i = 0; i < n; i++) {
      size_t idx = (rr + i) % n; Task* x = g_tasks[idx];
      if (x->done) continue;
      if (x->wake <= now) { pick = x; rr = idx + 1; break; }
      if (x->wake < minWake) minWake = x->wake;
    }
    if (pick) {
      g_cur = pick;
      emscripten_fiber_swap(&g_sched, &pick->fib);
      g_cur = nullptr;
      if (emscripten_get_now() - lastYield > 6) { present(); emscripten_sleep(0); lastYield = emscripten_get_now(); }
    } else {
      present();
      double w = minWake - now; emscripten_sleep(w < 1 ? 1 : (unsigned)w);
      lastYield = emscripten_get_now();
    }
  }
  return 0;
}

// ---- NVS ----
bool Preferences::begin(const char* name, bool, const char*) { ns_ = name; open_ = true; return true; }
bool Preferences::clear() { cp_ls_clear(ns_.c_str()); return true; }
bool Preferences::remove(const char* key) { cp_ls_remove(ns_.c_str(), key); return true; }
bool Preferences::isKey(const char* key) { return cp_ls_get(ns_.c_str(), key, nullptr, 0) >= 0; }
size_t Preferences::putBytes(const char* key, const void* v, size_t n) { if (!open_) return 0; cp_ls_set(ns_.c_str(), key, v, (int)n); return n; }
size_t Preferences::getBytesLength(const char* key) { int n = open_ ? cp_ls_get(ns_.c_str(), key, nullptr, 0) : -1; return n < 0 ? 0 : (size_t)n; }
size_t Preferences::getBytes(const char* key, void* buf, size_t max) {
  if (!open_) return 0;
  int n = cp_ls_get(ns_.c_str(), key, buf, (int)max);
  if (n < 0) return 0;
  return (size_t)n < max ? (size_t)n : max;
}
String Preferences::getString(const char* key, String def) {
  int n = open_ ? cp_ls_get(ns_.c_str(), key, nullptr, 0) : -1;
  if (n <= 0) return def;
  std::string s(n, 0); cp_ls_get(ns_.c_str(), key, &s[0], n);
  if (!s.empty() && s.back() == 0) s.pop_back();
  return String(s);
}

#include <WiFi.h>
#include <SD.h>
WiFiClass WiFi;
SPIClass SPI;
SDClass SD;

#include <sys/time.h>
extern "C" int settimeofday(const struct timeval*, const struct timezone*) { return 0; }   // the browser clock is not settable
