// deathclock v0 (Cardputer ADV): a countdown you reset by typing numbers, on top of the deadhand mechanism.
// A big 60:00 countdown. Type the sequence on the keyboard and press Enter: the device signs a "pulse"
// (ed25519, signcheck format v1, kind "pulse", same as deadhand) and the clock restarts. A wrong entry just clears the line.
// Key: generated on the device at first boot, secret in NVS (plain, NO eFuse / flash encryption). Only `pubkey` is exposed.
// Pulse text: "ctr=<n> int=<seconds> grace=<seconds>"; ctr is a monotonic counter kept in NVS.
#include <M5Cardputer.h>
#include <shared_volume.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <Ed25519.h>
#include <SHA256.h>
#include <vector>
#include <NimBLEDevice.h>
#include "mbedtls/base64.h"
#include "esp_random.h"
#include "esp_mac.h"
#include "config.h"
#include "dc_logic.h"

#define SVC_UUID "5b1c0a40-6d1f-4c52-9a7e-3d0f8f4a21c1"
#define RX_UUID  "5b1c0a41-6d1f-4c52-9a7e-3d0f8f4a21c1"
#define TX_UUID  "5b1c0a42-6d1f-4c52-9a7e-3d0f8f4a21c1"

static const char* FWNAME = "deathclock v0";
static const int SEQ[] = DC_SEQUENCE;
static const int SEQ_N = sizeof(SEQ) / sizeof(SEQ[0]);

static NimBLECharacteristic* txChar = nullptr;
static volatile bool bleConnected = false, bleSubscribed = false, bleNeedReady = false;
static bool lastBleShown = false;
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static String bleRxBuf;
static std::vector<String> bleLines;

static uint8_t seed[32], pub[32];
static String pubB64, fpHex;
static uint32_t ctr = 0;

// host-provided state
static bool synced = false;             // got a hello with the time (needed to sign a pulse)
static long long hostNow = 0;           // unix seconds at syncMs
static unsigned long syncMs = 0;
static uint32_t interval = DC_INTERVAL_S, grace = 300;
static String label = DC_DEFAULT_ID;
static unsigned long startMs = 0;       // start of the current countdown (runs from boot, even without a host)
static bool viaSerial = false;

// UI
static DcInput input;
static unsigned long flashUntil = 0;
static const char* flashWord = nullptr;
static int lastRem = 1 << 30;
static unsigned long lastDraw = 0;
static bool sound = DC_SOUND;
static bool dirty = true;

static int remaining() { return (int)interval - (int)((millis() - startMs) / 1000); }
static void restart() { startMs = millis(); lastRem = (int)interval; }
static void beep(int hz, int ms) { if (sound) M5Cardputer.Speaker.tone(hz, ms); }

static String b64(const uint8_t* d, size_t n) {
  unsigned char out[128]; size_t ol = 0;
  mbedtls_base64_encode(out, sizeof(out), &ol, d, n);
  return String((const char*)out).substring(0, ol);
}
static String hexs(const uint8_t* d, size_t n) {
  String s; char t[3];
  for (size_t i = 0; i < n; i++) { snprintf(t, 3, "%02x", d[i]); s += t; }
  return s;
}

static void initKey() {
  Preferences p;
  p.begin("deathclock", false);
  if (p.getBytesLength("seed") == 32) p.getBytes("seed", seed, 32);
  else { esp_fill_random(seed, 32); p.putBytes("seed", seed, 32); }
  ctr = p.getUInt("ctr", 0);
  p.end();
  Ed25519::derivePublicKey(pub, seed);
  pubB64 = b64(pub, 32);
  SHA256 h; uint8_t dg[32];
  h.reset(); h.update(pub, 32); h.finalize(dg, 32);
  fpHex = hexs(dg, 8);
}

static long long unixNow() { return hostNow + (long long)((millis() - syncMs) / 1000); }



// ---- display: green CRT mono, big, strict ----
static uint16_t C_BG, C_HI, C_MID, C_DIM;

static void drawGlyph(M5GFX& d, int x, int y, int sz, uint32_t seedv, uint16_t col) {
  DcStroke st[5]; dc_glyph(seedv, st);
  auto px = [&](int g) { return x + (g % 3) * (sz / 2); };
  auto py = [&](int g) { return y + (g / 3) * (sz / 2); };
  for (auto& s : st) {
    if (s.kind == 0) d.drawLine(px(s.a), py(s.a), px(s.b), py(s.b), col);
    else if (s.kind == 1) d.drawCircle(px(s.a), py(s.a), sz / 6, col);
    else d.fillCircle(px(s.a), py(s.a), 2, col);
  }
  d.drawRect(x - 3, y - 3, sz + 6, sz + 6, C_DIM);
}

static void drawHeader(M5GFX& d, const char* r) {
  d.setTextSize(1); d.setTextColor(C_MID, C_BG);
  d.setCursor(4, 4); d.print("DEATHCLOCK");
  d.setCursor(236 - 6 * strlen(r), 4); d.print(r);
  d.drawFastHLine(0, 14, 240, C_DIM);
}

static void drawFailure(M5GFX& d, unsigned long now) {
  drawHeader(d, "STOPPED");
  uint32_t t = now / 400;
  for (int i = 0; i < 6; i++) drawGlyph(d, 10 + i * 38, 26, 24, t * 7 + i * 13 + 1, C_HI);
  for (int i = 0; i < 6; i++) drawGlyph(d, 10 + i * 38, 62, 24, t * 5 + i * 17 + 3, C_MID);
  d.setTextSize(2);
  bool on = (now / 600) & 1;
  d.setTextColor(on ? C_BG : C_HI, on ? C_HI : C_BG);
  d.fillRect(0, 98, 240, 20, on ? C_HI : C_BG);
  const char* m = "TIME IS UP";
  d.setCursor((240 - 12 * strlen(m)) / 2, 101); d.print(m);
}

static void draw() {
  auto& d = M5Cardputer.Display;
  unsigned long now = millis();
  d.fillScreen(C_BG);
  int rem = remaining();
  DcPhase ph = dc_phase(rem, DC_BEEP_BEGIN_S, DC_SIREN_BEGIN_S);
  if (ph == DC_ZERO && !(flashWord && now < flashUntil)) {
    drawFailure(d, now);
    d.setTextSize(1); d.setTextColor(C_DIM, C_BG);
    d.setCursor(4, 124); d.print("ENTER THE NUMBERS");
    return;
  }
  const char* link = bleConnected ? "BLE LINK" : (viaSerial ? "USB LINK" : "NO LINK");
  drawHeader(d, link);
  if (!sound) { d.setTextSize(1); d.setTextColor(C_DIM, C_BG); d.setCursor(100, 4); d.print("MUTE"); }

  // the clock
  char big[16]; dc_fmt_clock(rem, big, sizeof big);
  bool inv = (ph == DC_SIREN) && ((now / 500) & 1);
  uint16_t fg = inv ? C_BG : C_HI, bg = inv ? C_HI : C_BG;
  d.fillRect(0, 18, 240, 62, bg);
  d.setTextSize(6); d.setTextColor(fg, bg);
  d.setCursor((240 - 36 * (int)strlen(big)) / 2, 28); d.print(big);
  d.setTextSize(1); d.setTextColor(ph == DC_RUN ? C_MID : fg, bg);
  const char* lab = ph == DC_SIREN ? "ENTER THE NUMBERS NOW" : (ph == DC_WARN ? "WARNING" : "TIME TO NEXT ENTRY");
  d.setCursor((240 - 6 * strlen(lab)) / 2, 70); d.print(lab);

  // input line
  d.drawRect(0, 84, 240, 22, C_MID);
  d.setTextSize(2);
  if (flashWord && now < flashUntil) {
    d.setTextColor(C_BG, C_HI); d.fillRect(1, 85, 238, 20, C_HI);
    d.setCursor((240 - 12 * strlen(flashWord)) / 2, 88); d.print(flashWord);
  } else {
    d.setTextColor(C_HI, C_BG); d.setCursor(6, 88); d.print("> ");
    int show = input.len > 17 ? input.len - 17 : 0;       // keep the tail visible
    d.print(input.buf + show);
    if ((now / 500) & 1) d.print("_");
  }

  d.setTextSize(1); d.setTextColor(C_DIM, C_BG);
  if (DC_SHOW_HINT) {
    char hint[48] = ""; int o = 0;
    for (int i = 0; i < SEQ_N && o < 40; i++) o += snprintf(hint + o, sizeof hint - o, i ? " %d" : "%d", SEQ[i]);
    d.setCursor(4, 111); d.print(hint); d.print("  + ENTER");
  }
  d.setCursor(4, 123); d.printf("PULSE #%u  FP %s", (unsigned)ctr, fpHex.substring(0, 8).c_str());
  int w = (int)(240L * (rem > 0 ? rem : 0) / (int)interval);
  d.fillRect(0, 132, w, 3, ph == DC_RUN ? C_MID : C_HI);
}

static void bleSend(const String& line) {
  if (!txChar || !bleConnected) return;
  String s = line + "\n";
  for (size_t i = 0; i < s.length(); i += 20) {
    txChar->setValue((const uint8_t*)s.c_str() + i, min((size_t)20, s.length() - i));
    txChar->notify(); delay(15);
  }
}
static void reply(const String& out) {
  Serial.print(out); Serial.print("\n"); Serial.flush();
  bleSend(out);
}
static void err(const char* code) {
  JsonDocument doc; doc["error"] = code;
  String o; serializeJson(doc, o); reply(o);
}
static String readyMsg() {
  JsonDocument o; o["ready"] = FWNAME; o["fp"] = fpHex; o["ctr"] = ctr; o["armed"] = true; o["synced"] = synced;
  String s; serializeJson(o, s); return s;
}

static bool okId(const String& s) {
  if (s.length() < 1 || s.length() > 64) return false;
  for (size_t i = 0; i < s.length(); i++) if (!(isalnum((unsigned char)s[i]) || strchr("._:@/-", s[i]))) return false;
  return true;
}

// Sign and send a pulse. Called ONLY after the full sequence was typed and Enter pressed.
static void pulse() {
  ctr++;
  { Preferences p; p.begin("deathclock", false); p.putUInt("ctr", ctr); p.end(); }   // persist before signing: never reuse a counter
  uint8_t nb[8]; esp_fill_random(nb, 8);
  String nonce = hexs(nb, 8);
  long long iat = unixNow(), exp = iat + 600;
  char text[64]; snprintf(text, sizeof text, "ctr=%u int=%u grace=%u", (unsigned)ctr, (unsigned)interval, (unsigned)grace);
  // canonical bytes: "signcheck/v1\n" + v1,kind,id,choice,nonce,iat,exp,text joined by \n
  String body = String("signcheck/v1\nv1\npulse\n") + label + "\nalive\n" + nonce + "\n" +
                String((long long)iat) + "\n" + String((long long)exp) + "\n" + text;
  uint8_t sig[64];
  Ed25519::sign(sig, seed, pub, body.c_str(), body.length());
  JsonDocument doc;
  JsonObject m = doc["msg"].to<JsonObject>();
  m["v"] = "v1"; m["kind"] = "pulse"; m["id"] = label; m["choice"] = "alive"; m["nonce"] = nonce;
  m["iat"] = iat; m["exp"] = exp; m["text"] = text;
  doc["sig"] = b64(sig, 64); doc["fp"] = fpHex;
  String o; serializeJson(doc, o); reply(o);
}

static void handleLine(const String& line) {
  JsonDocument doc;
  if (deserializeJson(doc, line)) { err("bad_json"); return; }
  String cmd = doc["cmd"] | "";
  if (cmd == "pubkey") {
    JsonDocument o; o["pubkey"] = pubB64; o["fp"] = fpHex; o["alg"] = "ed25519";
    String s; serializeJson(o, s); reply(s); return;
  }
  if (cmd == "hello") {
    if (!doc["now"].is<long long>() || doc["now"].as<long long>() < 1700000000LL) { err("bad_time"); return; }
    uint32_t iv = doc["interval"] | 0, gr = doc["grace"] | 0;
    if (iv < 30 || iv > 86400 || gr > 3600) { err("bad_interval"); return; }
    String id = doc["id"] | DC_DEFAULT_ID;
    if (!okId(id)) { err("bad_id"); return; }
    hostNow = doc["now"].as<long long>(); syncMs = millis(); synced = true;
    interval = iv; grace = gr; label = id;
    if (doc["arm"] | false) restart();
    reply(readyMsg()); draw(); return;
  }
  err("bad_cmd");
}

class SrvCb : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer*) override { bleConnected = true; }
  void onDisconnect(NimBLEServer*) override { bleConnected = false; bleSubscribed = false; NimBLEDevice::startAdvertising(); }
};
class RxCb : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c) override {
    std::string v = c->getValue();
    portENTER_CRITICAL(&mux);
    for (char ch : v) {
      if (ch == '\n') { if (bleRxBuf.length()) bleLines.push_back(bleRxBuf); bleRxBuf = ""; }
      else if (bleRxBuf.length() < 1024) bleRxBuf += ch;
    }
    portEXIT_CRITICAL(&mux);
  }
};
class TxCb : public NimBLECharacteristicCallbacks {
  void onSubscribe(NimBLECharacteristic*, ble_gap_conn_desc*, uint16_t subValue) override {
    bleSubscribed = subValue & 1; if (bleSubscribed) bleNeedReady = true;
  }
};
static void bleInit() {
  // Own BT identity (random base MAC kept in NVS) so a stale bond to this board's factory address cannot interfere.
  {
    uint8_t mac[6]; Preferences p; p.begin("deathclock", false);
    if (p.getBytesLength("basemac") == 6) p.getBytes("basemac", mac, 6);
    else { esp_fill_random(mac, 6); mac[0] = (mac[0] & 0xFE) | 0x02; p.putBytes("basemac", mac, 6); }
    p.end();
    esp_base_mac_addr_set(mac);
  }
  NimBLEDevice::init(DC_BLE_NAME);
  NimBLEServer* srv = NimBLEDevice::createServer();
  srv->setCallbacks(new SrvCb());
  NimBLEService* svc = srv->createService(SVC_UUID);
  NimBLECharacteristic* rx = svc->createCharacteristic(RX_UUID, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
  rx->setCallbacks(new RxCb());
  txChar = svc->createCharacteristic(TX_UUID, NIMBLE_PROPERTY::NOTIFY);
  txChar->setCallbacks(new TxCb());
  svc->start();
  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  adv->addServiceUUID(SVC_UUID); adv->setScanResponse(true); adv->start();
}


// ---- timer sounds: periodic beep in the last 4 minutes, siren in the last minute ----
static void tickSound() {
  int rem = remaining();
  if (rem != lastRem) {
    if (dc_beep_due(rem, DC_BEEP_BEGIN_S, DC_SIREN_BEGIN_S, DC_BEEP_PERIOD_S)) beep(1400, 120);
    if (lastRem > 0 && rem <= 0) beep(300, 1500);
    lastRem = rem;
  }
  if (sound && dc_phase(rem, DC_BEEP_BEGIN_S, DC_SIREN_BEGIN_S) == DC_SIREN && !M5Cardputer.Speaker.isPlaying())
    M5Cardputer.Speaker.tone(dc_siren_hz(millis()), 350);
}

static void submit() {
  if (dc_seq_match(input.buf, SEQ, SEQ_N)) {
    if (synced) { pulse(); flashWord = "EXECUTED"; }
    else flashWord = "NO HOST";                 // cannot sign without host time; the clock still restarts
    restart();
    flashUntil = millis() + 1500;
    beep(1800, 80);
  } else {
    flashWord = "ERROR"; flashUntil = millis() + 700;
    beep(250, 250);
  }
  dc_input_clear(input);
}

void setup() {
  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true);
  M5Cardputer.Display.setRotation(1);
  M5Cardputer.Display.setBrightness(DC_BRIGHTNESS);
  vol::apply(DC_VOLUME);
  auto& d = M5Cardputer.Display;
  C_BG = d.color565(2, 8, 2); C_HI = d.color565(150, 255, 150); C_MID = d.color565(60, 170, 60); C_DIM = d.color565(30, 90, 30);
  Serial.begin(115200);
  delay(300);
  dc_input_clear(input);
  initKey();
  bleInit();
  restart();
  Serial.println(readyMsg());
  draw();
}

static void appLoop();
void loop() { appLoop(); vol::overlay(); }
static void appLoop() {
  vol::update();
  static String rx;
  while (Serial.available()) {
    char c = Serial.read();
    viaSerial = true;
    if (c == '\n') { if (rx.length()) handleLine(rx); rx = ""; }
    else if (rx.length() < 1024) rx += c;
  }
  if (bleNeedReady) { bleNeedReady = false; delay(100); bleSend(readyMsg()); }
  while (true) {
    String l;
    portENTER_CRITICAL(&mux);
    if (!bleLines.empty()) { l = bleLines.front(); bleLines.erase(bleLines.begin()); }
    portEXIT_CRITICAL(&mux);
    if (!l.length()) break;
    handleLine(l);
  }
  if (bleConnected != lastBleShown) { lastBleShown = bleConnected; dirty = true; }

  // The ONLY way to produce a signature: type the whole sequence and press Enter. BtnA only toggles mute.
  if (M5Cardputer.BtnA.wasPressed()) { sound = !sound; if (!sound) M5Cardputer.Speaker.stop(); dirty = true; }
  if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
    auto ks = M5Cardputer.Keyboard.keysState();
    for (char c : ks.word) {
      if (c == '`') dc_input_clear(input);                 // Esc key
      else dc_input_push(input, c);
    }
    if (ks.del) dc_input_back(input);
    if (ks.enter) submit();
    dirty = true;
  }

  tickSound();
  bool fast = dc_phase(remaining(), DC_BEEP_BEGIN_S, DC_SIREN_BEGIN_S) != DC_RUN || remaining() <= 0;
  if (dirty || vol::expired() || millis() - lastDraw > (fast ? 250 : 500)) { dirty = false; lastDraw = millis(); draw(); }
}
