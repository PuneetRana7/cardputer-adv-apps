// morse (Cardputer ADV): morse chat. Two boards over ESP-NOW (no router, paired by a 4-digit code), or one board and a phone/computer
// over BLE (Nordic UART service, works from any BLE terminal). Input: type text, or key with the side button BtnA.
#include <M5Cardputer.h>
#include <shared_volume.h>
#include <launcher_return.h>
#include <Preferences.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <NimBLEDevice.h>
#include "config.h"
#include "morse_logic.h"

#define NUS_SVC "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define NUS_RX  "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"   // the terminal writes here
#define NUS_TX  "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"   // we notify here

enum { T_NOW = 0, T_BLE = 1 };
struct Cfg { uint8_t wpm, vol, transport, keyMode; uint16_t tone, code; };
static Cfg cfg = {MC_DEFAULT_WPM, MC_DEFAULT_VOL, T_NOW, 0, MC_DEFAULT_TONE, MC_DEFAULT_CODE};

// ---- queues filled from radio callbacks, drained in loop() ----
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static char inQ[256]; static volatile int inHead = 0, inTail = 0;          // received characters
static void inPush(char c) { int n = (inHead + 1) % sizeof inQ; if (n != inTail) { inQ[inHead] = c; inHead = n; } }
static bool inPop(char* c) { if (inTail == inHead) return false; *c = inQ[inTail]; inTail = (inTail + 1) % sizeof inQ; return true; }
static McDedupe dedupe = {0, false};
static uint8_t txSeq = 0;
static volatile unsigned long lastRxMs = 0;

static NimBLECharacteristic* nusTx = nullptr;
static volatile bool bleConnected = false;

// ---- radios ----
static const uint8_t BCAST[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
static void onFrame(const uint8_t* data, int len) {
  uint8_t seq; char text[MC_MAX_TEXT + 1];
  if (!mc_unpack(data, len, mc_tag(cfg.code), &seq, text, sizeof text)) return;
  portENTER_CRITICAL(&mux);
  if (mc_fresh(dedupe, seq)) { for (char* p = text; *p; p++) inPush(*p); inPush('\n'); lastRxMs = millis(); }
  portEXIT_CRITICAL(&mux);
}
#if ESP_ARDUINO_VERSION_MAJOR >= 3
static void espnowCb(const esp_now_recv_info_t*, const uint8_t* d, int n) { onFrame(d, n); }
#else
static void espnowCb(const uint8_t*, const uint8_t* d, int n) { onFrame(d, n); }
#endif
static bool nowOk = false;
static void espnowInit() {
  WiFi.mode(WIFI_STA); WiFi.disconnect();
  esp_wifi_set_channel(MC_ESPNOW_CHANNEL, WIFI_SECOND_CHAN_NONE);
  if (esp_now_init() != ESP_OK) return;
  esp_now_register_recv_cb(espnowCb);
  esp_now_peer_info_t peer = {}; memcpy(peer.peer_addr, BCAST, 6); peer.channel = MC_ESPNOW_CHANNEL; peer.encrypt = false;
  nowOk = esp_now_add_peer(&peer) == ESP_OK;
}
static void nowSend(const char* text) {
  uint8_t buf[6 + MC_MAX_TEXT]; txSeq++;
  int n = mc_pack(buf, mc_tag(cfg.code), txSeq, text);
  for (int i = 0; i < 2; i++) { esp_now_send(BCAST, buf, n); delay(25); }   // twice: broadcast has no ack; the receiver dedupes
}

class SrvCb : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer*) override { bleConnected = true; }
  void onDisconnect(NimBLEServer*) override { bleConnected = false; NimBLEDevice::startAdvertising(); }
};
class RxCb : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c) override {
    std::string v = c->getValue();
    portENTER_CRITICAL(&mux);
    if (cfg.transport == T_BLE) { for (char ch : v) inPush(ch == '\r' ? '\n' : ch); lastRxMs = millis(); }
    portEXIT_CRITICAL(&mux);
  }
};
static void bleInit() {
  NimBLEDevice::init(MC_BLE_NAME);
  NimBLEServer* srv = NimBLEDevice::createServer(); srv->setCallbacks(new SrvCb());
  NimBLEService* svc = srv->createService(NUS_SVC);
  NimBLECharacteristic* rx = svc->createCharacteristic(NUS_RX, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
  rx->setCallbacks(new RxCb());
  nusTx = svc->createCharacteristic(NUS_TX, NIMBLE_PROPERTY::NOTIFY);
  svc->start();
  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  adv->addServiceUUID(NUS_SVC); adv->setScanResponse(true); adv->start();
}
static void bleSend(const char* text) {
  if (!nusTx || !bleConnected) return;
  String s = String(text) + "\n";
  for (size_t i = 0; i < s.length(); i += 20) { nusTx->setValue((const uint8_t*)s.c_str() + i, min((size_t)20, s.length() - i)); nusTx->notify(); delay(15); }
}

// ---- state ----
static char compose[64] = "";
static char rxText[41] = "", ticker[21] = "";
static McKey key;
static bool keyDown = false; static unsigned long keyDownAt = 0, keyUpAt = 0;
static bool menuOn = false; static int menuSel = 0; static int codeTyped = 0;
static bool dirty = true; static unsigned long lastDraw = 0, txFlashUntil = 0;

// ---- player: queued characters become tones; own text echoes, received text is also decoded onto the screen ----
struct PItem { char c; bool own; };
static PItem pq[300]; static int pqH = 0, pqT = 0;
static void pqPush(char c, bool own) { int n = (pqH + 1) % 300; if (n != pqT) { pq[pqH] = {c, own}; pqH = n; } }
static McEvt ev[16]; static int evN = 0, evI = 0; static bool curOwn = false; static char curCh = 0; static bool playing = false;
static unsigned long evEnd = 0;

static void playerTick() {
  if (keyDown) return;
  if (playing && millis() < evEnd) return;
  if (playing && evI >= evN) {                                 // character finished
    playing = false;
    if (!curOwn && curCh != '\n' && curCh) mc_tail_push(rxText, sizeof rxText, (char)toupper(curCh));
    mc_tail_push(ticker, sizeof ticker, ' ');
    dirty = true;
  }
  if (!playing) {
    PItem it;
    while (true) {
      if (pqT == pqH) { M5Cardputer.Speaker.stop(); return; }
      it = pq[pqT]; pqT = (pqT + 1) % 300;
      if (it.c == '\n') { if (!it.own) mc_tail_push(rxText, sizeof rxText, ' '); continue; }
      evN = mc_encode_char(it.c, ev, 16);
      if (evN > 0) break;                                       // unknown characters are skipped
    }
    curOwn = it.own; curCh = it.c; evI = 0; playing = true; evEnd = 0;
  }
  McEvt& e = ev[evI++];
  int ms = e.units * mc_unit_ms(cfg.wpm);
  if (e.on) { vol::apply(cfg.vol); M5Cardputer.Speaker.tone(cfg.tone, ms); mc_tail_push(ticker, sizeof ticker, e.units == 1 ? '.' : '-'); dirty = true; }
  evEnd = millis() + ms;
}

static void transmit(const char* text) {
  if (!text[0]) return;
  if (cfg.transport == T_NOW) { if (nowOk) nowSend(text); } else bleSend(text);
  for (const char* p = text; *p; p++) pqPush(*p, true);
  txFlashUntil = millis() + 400;
}

// ---- persistence ----
static void loadCfg() { Preferences p; p.begin("morse", true); if (p.getBytesLength("cfg") == sizeof cfg) p.getBytes("cfg", &cfg, sizeof cfg); p.end();
  if (cfg.wpm < 5 || cfg.wpm > 40) cfg.wpm = MC_DEFAULT_WPM; if (cfg.transport > 1) cfg.transport = 0; if (cfg.code > 9999) cfg.code = MC_DEFAULT_CODE; }
static void saveCfg() { Preferences p; p.begin("morse", false); p.putBytes("cfg", &cfg, sizeof cfg); p.end(); }

// ---- UI: amber mono ----
static uint16_t C_BG, C_FG, C_DIM, C_HI;
static const char* MENU_NAME[] = {"WPM", "TONE", "VOLUME", "LINK", "PAIR CODE", "INPUT"};
#define MENU_N 6
static void menuValue(int i, char* o, size_t n) {
  switch (i) {
    case 0: snprintf(o, n, "%d", cfg.wpm); break;
    case 1: snprintf(o, n, "%d HZ", cfg.tone); break;
    case 2: snprintf(o, n, "%d/10", vol::level()); break;
    case 3: snprintf(o, n, "%s", cfg.transport == T_NOW ? "ESP-NOW" : "BLE NUS"); break;
    case 4: snprintf(o, n, "%04d", cfg.code); break;
    default: snprintf(o, n, "%s", cfg.keyMode ? "KEY" : "TEXT");
  }
}
static void menuChange(int i, int dir) {
  switch (i) {
    case 0: { int v = cfg.wpm + dir; cfg.wpm = v < 5 ? 5 : (v > 40 ? 40 : v); mk_init(key, cfg.wpm); break; }
    case 1: { int v = cfg.tone + dir * 50; cfg.tone = v < 300 ? 300 : (v > 1500 ? 1500 : v); M5Cardputer.Speaker.tone(cfg.tone, 120); break; }
    case 2: vol::setLevel(vol::level() + dir); break;   // shared level, same as Fn + - / =
    case 3: cfg.transport = !cfg.transport; break;
    case 4: cfg.code = (cfg.code + 10000 + dir) % 10000; break;
    default: cfg.keyMode = !cfg.keyMode;
  }
  saveCfg(); dirty = true;
}

static void draw() {
  auto& d = M5Cardputer.Display;
  d.fillScreen(C_BG);
  d.fillRect(0, 0, 240, 16, C_FG); d.setTextSize(1); d.setTextColor(C_BG, C_FG);
  char h[40];
  if (cfg.transport == T_NOW) snprintf(h, sizeof h, "MORSE  ESP-NOW #%04d%s", cfg.code, nowOk ? "" : " ERR");
  else snprintf(h, sizeof h, "MORSE  BLE NUS %s", bleConnected ? "LINKED" : "WAITING");
  d.setCursor(4, 4); d.print(h);
  d.setCursor(240 - 6 * 11, 4); d.printf("%2dWPM %s", cfg.wpm, cfg.keyMode ? "KEY " : "TEXT");
  if (menuOn) {
    d.setTextSize(2);
    for (int r = 0; r < MENU_N; r++) {
      int y = 20 + r * 18; char v[16]; menuValue(r, v, sizeof v); bool sel = r == menuSel;
      if (sel) d.fillRect(0, y - 1, 240, 17, C_HI);
      d.setTextColor(sel ? C_BG : C_FG, sel ? C_HI : C_BG);
      d.setCursor(6, y); d.print(MENU_NAME[r]); d.setCursor(234 - 12 * strlen(v), y); d.print(v);
    }
    d.setTextSize(1); d.setTextColor(C_DIM, C_BG); d.setCursor(4, 128); d.print(";. ITEM  ,/ CHANGE  ` BACK");
    return;
  }
  // received: ticker of dots and dashes, then decoded text
  d.setTextSize(1); d.setTextColor(C_DIM, C_BG); d.setCursor(4, 20); d.print(millis() - lastRxMs < 4000 ? "RX" : "--");
  d.setTextSize(2); d.setTextColor(C_HI, C_BG); d.setCursor(4, 30);
  d.print(ticker);
  d.setTextColor(C_FG, C_BG);
  int L = strlen(rxText);
  char l1[21], l2[21];
  int split = L > 20 ? L - 20 : 0;
  snprintf(l1, sizeof l1, "%.*s", split > 20 ? 20 : split, rxText);
  snprintf(l2, sizeof l2, "%s", rxText + split);
  d.setCursor(4, 54); d.print(l1); d.setCursor(4, 74); d.print(l2);
  // compose line
  d.drawRect(0, 98, 240, 22, C_FG);
  d.setTextColor(millis() < txFlashUntil ? C_HI : C_FG, C_BG); d.setCursor(6, 102); d.print("> ");
  int cl = strlen(compose); d.print(compose + (cl > 17 ? cl - 17 : 0)); if ((millis() / 500) & 1) d.print("_");
  d.setTextSize(1); d.setTextColor(C_DIM, C_BG); d.setCursor(4, 125);
  d.print(cfg.keyMode ? "BTN=KEY  ENTER SEND  TAB=TEXT" : "TYPE  ENTER SEND  TAB=KEY");
}

static void handleKey() {
  bool pressed = M5Cardputer.BtnA.isPressed();
  if (cfg.keyMode && !menuOn) {
    if (pressed && !keyDown) { keyDown = true; keyDownAt = millis(); vol::apply(cfg.vol); M5Cardputer.Speaker.tone(cfg.tone, 60000); }
    if (!pressed && keyDown) {
      keyDown = false; keyUpAt = millis(); M5Cardputer.Speaker.stop();
      mk_press(key, (int)(keyUpAt - keyDownAt)); dirty = true;
      char s[2] = {0, 0}; s[0] = (keyUpAt - keyDownAt) >= 2UL * key.unit ? '-' : '.'; mc_tail_push(ticker, sizeof ticker, s[0]);
    }
    if (!keyDown) {
      char c; int r = mk_poll(key, (int)(millis() - keyUpAt), &c);
      if (r && strlen(compose) < sizeof compose - 2) { int n = strlen(compose); if (!(r == 2 && n == 0)) { compose[n] = c; compose[n + 1] = 0; } dirty = true; }
    }
  } else if (keyDown) { keyDown = false; M5Cardputer.Speaker.stop(); }
}

static void handleKeyboard() {
  if (!(M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed())) return;
  auto ks = M5Cardputer.Keyboard.keysState(); dirty = true;
  if (ks.tab) { cfg.keyMode = !cfg.keyMode; saveCfg(); return; }
  for (char c : ks.word) {
    if (c == '`') { menuOn = !menuOn; continue; }
    if (menuOn) {
      if (c == ';') menuSel = (menuSel + MENU_N - 1) % MENU_N;
      else if (c == '.') menuSel = (menuSel + 1) % MENU_N;
      else if (c == ',') menuChange(menuSel, -1);
      else if (c == '/') menuChange(menuSel, +1);
      else if (menuSel == 4 && c >= '0' && c <= '9') { cfg.code = (cfg.code * 10 + (c - '0')) % 10000; saveCfg(); }
    } else if (!cfg.keyMode) {
      int n = strlen(compose);
      if (n < (int)sizeof compose - 1 && c >= ' ' && c < 127) { compose[n] = c; compose[n + 1] = 0; }
    }
  }
  if (!menuOn) {
    if (ks.del) { int n = strlen(compose); if (n) compose[n - 1] = 0; }
    if (ks.enter) { transmit(compose); compose[0] = 0; }
  }
}

void setup() {
  auto c = M5.config();
  M5Cardputer.begin(c, true);
  launcher::armReturn();   // under the launcher: next reset returns to it
  M5Cardputer.Display.setRotation(1);
  M5Cardputer.Display.setBrightness(MC_BRIGHTNESS);
  auto& d = M5Cardputer.Display;
  C_BG = BLACK; C_FG = d.color565(255, 176, 0); C_HI = d.color565(255, 222, 120); C_DIM = d.color565(140, 96, 0);
  Serial.begin(115200);
  loadCfg(); mk_init(key, cfg.wpm);
  cfg.vol = MC_DEFAULT_VOL;   // the volume row is the shared level now; this stays the base the level scales
  vol::apply(cfg.vol);
  espnowInit();
  bleInit();
  draw();
}

static void appLoop();
void loop() { appLoop(); launcher::poll(3000); vol::overlay(); }
static void appLoop() {
  vol::update();
  char c;
  while (true) {
    portENTER_CRITICAL(&mux); bool got = inPop(&c); portEXIT_CRITICAL(&mux);
    if (!got) break;
    pqPush(c, false);
  }
  handleKeyboard();
  handleKey();
  playerTick();
  if (dirty || vol::expired() || millis() - lastDraw > 500) { dirty = false; lastDraw = millis(); draw(); }
}
