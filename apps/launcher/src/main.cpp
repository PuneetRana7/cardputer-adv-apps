// Cardputer ADV launcher (factory partition). Apps live on the microSD card:
//   /apps/<id>.bin  firmware     /apps/<id>.sig  Ed25519 signature (64 bytes)     /apps/<id>.json  manifest
// Enter on an app: SHA-256 of the .bin, signature check against the public key built into this firmware, then the .bin is
// written to ota_0 and the device restarts into it. Unsigned or altered files are refused with a message.
// The updater (key "u") joins Wi-Fi, reads https://glintparty.com/cardputer/launcher/catalog.json and downloads apps to the card;
// each download is checked (SHA-256 + signature) before it is moved to its final name. The catalog is browsed by category; "c" installs
// a whole category and "a" everything, one app after another with a summary at the end.
// Settings (key "s"): shared volume, microphone gain and Wi-Fi network for every app (lib/shared_settings).
// Self-update: the catalog's "launcher" entry is downloaded into ota_0 and checked, then this same image, started from ota_0
// as the "copier", rewrites factory (src/selfupdate.h has the scheme; EspDev below is its flash/NVS/boot side).
#include <M5Cardputer.h>
#include <shared_volume.h>
#include <shared_settings.h>
#include <Preferences.h>
#include <SD.h>
#include <SPI.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <esp_image_format.h>
#include <esp_system.h>
#include "app.h"
#include "sha256.h"
#include "pubkey.h"

using namespace lc;

#define CATALOG_URL "https://glintparty.com/cardputer/launcher/catalog.json"

struct CanvasGfx : gx::Gfx {
  M5Canvas& c;
  explicit CanvasGfx(M5Canvas& cv) : c(cv) {}
  void clear(uint16_t col) override { c.fillSprite(col); }
  void fillRect(int x, int y, int w, int h, uint16_t col) override { c.fillRect(x, y, w, h, col); }
  void drawRect(int x, int y, int w, int h, uint16_t col) override { c.drawRect(x, y, w, h, col); }
  void line(int x0, int y0, int x1, int y1, uint16_t col) override { c.drawLine(x0, y0, x1, y1, col); }
  void fillCircle(int x, int y, int r, uint16_t col) override { c.fillCircle(x, y, r, col); }
  void drawCircle(int x, int y, int r, uint16_t col) override { c.drawCircle(x, y, r, col); }
  void fillTri(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t col) override { c.fillTriangle(x0, y0, x1, y1, x2, y2, col); }
  void text(int x, int y, int size, uint16_t fg, uint16_t bg, const char* s) override {
    c.setTextSize(size);
    if (bg == gx::NOBG) c.setTextColor(fg); else c.setTextColor(fg, bg);
    c.setCursor(x, y); c.print(s);
  }
};

static M5Canvas cv(&M5Cardputer.Display);
static CanvasGfx gfx(cv);
static Preferences prefs;
static App app;
static bool wifiUp = false;

SET_LOOP_TASK_STACK_SIZE(16 * 1024);   // TLS handshake + JSON trees ran on the default 8 KB loop stack

static void redraw() { app.draw(gfx); cv.pushSprite(0, 0); }

// ---------------------------------------------------------------- SD

static std::string readText(const std::string& path, size_t cap = 4096) {
  File f = SD.open(path.c_str());
  if (!f) return "";
  std::string s;
  while (f.available() && s.size() < cap) s += (char)f.read();
  f.close();
  return s;
}

static void scanApps() {
  std::vector<Installed> v;
  app.sdOk = SD.cardType() != CARD_NONE;
  File dir = app.sdOk ? SD.open("/apps") : File();
  if (dir && dir.isDirectory()) {
    for (File e = dir.openNextFile(); e; e = dir.openNextFile()) {
      std::string n = e.name(); e.close();
      size_t sl = n.rfind('/'); if (sl != std::string::npos) n = n.substr(sl + 1);
      if (n.size() < 6 || n.compare(n.size() - 4, 4, ".bin") != 0 || n[0] == '.') continue;
      std::string id = n.substr(0, n.size() - 4);
      if (!validId(id)) continue;
      Installed it; it.info.id = id; it.hasBin = true;
      std::string base = "/apps/" + id;
      File b = SD.open((base + ".bin").c_str()); it.binSize = b ? (uint32_t)b.size() : 0; if (b) b.close();
      it.hasSig = SD.exists((base + ".sig").c_str());
      std::string mj = readText(base + ".json");
      AppInfo m;
      if (!mj.empty() && parseManifest(mj, m) && m.id == id) { it.info = m; it.hasManifest = true; }
      v.push_back(it);
    }
    dir.close();
  }
  app.setApps(v);
}

// free card space for the install plan (only in the updater: the first call may walk the FAT on a big card)
static void refreshFree() {
  if (!app.sdOk) { app.sdFree = -1; return; }
  uint64_t tot = SD.totalBytes(), used = SD.usedBytes();
  app.sdFree = tot >= used && tot ? (int64_t)(tot - used) : -1;
}

// ---------------------------------------------------------------- verify + write to ota_0

static bool sdSha(const std::string& path, uint8_t out[32], uint32_t& size, int p0, int p1, const char* label) {
  File f = SD.open(path.c_str());
  if (!f) return false;
  Sha256 h; static uint8_t buf[4096]; uint32_t total = f.size(), done = 0, lastDraw = 0;
  while (done < total) {
    int n = f.read(buf, sizeof buf);
    if (n <= 0) { f.close(); return false; }
    h.update(buf, n); done += n;
    if (millis() - lastDraw > 120) { lastDraw = millis(); app.progress(p0 + (int)((int64_t)(p1 - p0) * done / total), label); redraw(); }
  }
  f.close(); h.final(out); size = total;
  return true;
}

static Verdict launchApp(const Installed& it) {
  if (!app.sdOk) return V_NO_SD;
  if (!it.hasBin) return V_NO_BIN;
  std::string base = "/apps/" + it.info.id;
  // 1. the signature file must exist and be 64 bytes
  File sf = SD.open((base + ".sig").c_str());
  if (!sf) return V_NO_SIG;
  uint8_t sig[65]; size_t sigLen = sf.read(sig, sizeof sig); sf.close();
  if (sigLen == 0) return V_NO_SIG;
  if (!it.hasManifest) return V_NO_MANIFEST;
  // 2. hash the whole file, then check the signature BEFORE anything is written to flash
  app.busy(app.T("Запуск", "Launching"), it.info.name(app.lang), 0);
  uint8_t sha1[32]; uint32_t size = 0;
  if (!sdSha(base + ".bin", sha1, size, 0, 40, app.T("Проверка подписи...", "Checking signature..."))) return V_IO;
  if (size != it.info.size) return V_SIZE_MISMATCH;
  Verdict v = verifyApp(kPubKey, sig, sigLen, it.info.id, it.info.version, size, sha1);
  if (v != V_OK) return v;
  const esp_partition_t* part = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, nullptr);
  if (!part) return V_IO;
  if (size > part->size) return V_TOO_BIG;
  // 3. write to ota_0 (hashing again, so a card that changes under us is noticed)
  app.progress(40, app.T("Подготовка памяти...", "Preparing flash...")); redraw();
  esp_ota_handle_t h;
  if (esp_ota_begin(part, size, &h) != ESP_OK) return V_IO;
  File f = SD.open((base + ".bin").c_str());
  if (!f) { esp_ota_abort(h); return V_IO; }
  Sha256 s2; static uint8_t buf[4096]; uint32_t done = 0, lastDraw = 0;
  while (done < size) {
    int n = f.read(buf, sizeof buf);
    if (n <= 0) { f.close(); esp_ota_abort(h); return V_IO; }
    s2.update(buf, n);
    if (esp_ota_write(h, buf, n) != ESP_OK) { f.close(); esp_ota_abort(h); return V_BAD_IMAGE; }
    done += n;
    if (millis() - lastDraw > 120) { lastDraw = millis(); app.progress(45 + (int)(50LL * done / size), app.T("Запись в память...", "Writing to flash...")); redraw(); }
  }
  f.close();
  uint8_t sha2[32]; s2.final(sha2);
  if (memcmp(sha1, sha2, 32) != 0) { esp_ota_abort(h); return V_HASH_CHANGED; }
  if (esp_ota_end(h) != ESP_OK) return V_BAD_IMAGE;
  if (esp_ota_set_boot_partition(part) != ESP_OK) return V_IO;
  app.progress(100, app.T("Запуск...", "Starting...")); redraw();
  delay(400);
  esp_restart();
  return V_OK;
}

// ---------------------------------------------------------------- self-update: flash, NVS job, boot partition

struct EspDev : Dev {
  bool show = false;   // draw progress (the display is up)
  uint32_t lastDraw = 0;
  static const esp_partition_t* part(Part p) {
    return esp_partition_find_first(ESP_PARTITION_TYPE_APP, p == P_FACTORY ? ESP_PARTITION_SUBTYPE_APP_FACTORY : ESP_PARTITION_SUBTYPE_APP_OTA_0, nullptr);
  }
  Part running() override {
    const esp_partition_t* r = esp_ota_get_running_partition();
    return r && r->subtype == ESP_PARTITION_SUBTYPE_APP_OTA_0 ? P_OTA0 : P_FACTORY;
  }
  bool read(Part p, uint32_t off, uint8_t* buf, uint32_t n) override { auto* q = part(p); return q && esp_partition_read(q, off, buf, n) == ESP_OK; }
  bool erase(Part p, uint32_t off, uint32_t n) override { auto* q = part(p); return q && off + n <= q->size && esp_partition_erase_range(q, off, n) == ESP_OK; }
  bool write(Part p, uint32_t off, const uint8_t* buf, uint32_t n) override { auto* q = part(p); return q && esp_partition_write(q, off, buf, n) == ESP_OK; }
  bool loadJob(Job& j) override {
    Preferences pr; if (!pr.begin("lupd", true)) return false;
    bool ok = pr.getBytesLength("job") == sizeof(Job) && pr.getBytes("job", &j, sizeof(Job)) == sizeof(Job);
    pr.end(); return ok;
  }
  bool saveJob(const Job& j) override {
    Preferences pr; if (!pr.begin("lupd", false)) return false;
    bool ok = pr.putBytes("job", &j, sizeof(Job)) == sizeof(Job);
    pr.end(); return ok;
  }
  void clearJob() override { Preferences pr; if (pr.begin("lupd", false)) { pr.remove("job"); pr.end(); } }
  bool bootOta0() override { auto* q = part(P_OTA0); return q && esp_ota_set_boot_partition(q) == ESP_OK; }
  void bootFactory() override {
    const esp_partition_t* od = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_OTA, nullptr);
    if (od) esp_partition_erase_range(od, 0, od->size);
  }
  bool imageValid(Part p) override {
    auto* q = part(p); if (!q) return false;
    esp_partition_pos_t pos = {q->address, q->size}; esp_image_metadata_t md;
    return esp_image_verify(ESP_IMAGE_VERIFY_SILENT, &pos, &md) == ESP_OK;
  }
  void progress(int pct, int what) override {
    if (!show || (millis() - lastDraw < 120 && pct < 100)) return;
    lastDraw = millis();
    if (app.copier) app.copierScreen(app.copierVer, pct, what);
    else app.progress(pct, what == PW_DOWNLOAD ? app.T("Загрузка ", "Download ") + std::to_string(pct) + "%" :
                           what == PW_ERASE ? std::string(app.T("Подготовка памяти...", "Preparing flash...")) :
                           std::string(app.T("Проверка SHA-256 и подписи...", "Checking SHA-256 and signature...")));
    redraw();
  }
};
static EspDev dev;

// ---------------------------------------------------------------- Wi-Fi + HTTP

static void wifiOff() { if (wifiUp) { WiFi.disconnect(true); WiFi.mode(WIFI_OFF); wifiUp = false; } }

static void doScan() {
  WiFi.mode(WIFI_STA); wifiUp = true; WiFi.disconnect();
  int n = WiFi.scanNetworks();
  std::vector<Net> v;
  for (int i = 0; i < n && v.size() < 20; i++) {
    Net nt; nt.ssid = WiFi.SSID(i).c_str(); nt.rssi = WiFi.RSSI(i); nt.secure = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
    bool dup = false;
    for (auto& x : v) if (x.ssid == nt.ssid) dup = true;
    if (!dup && !nt.ssid.empty()) v.push_back(nt);
  }
  WiFi.scanDelete();
  std::sort(v.begin(), v.end(), [](const Net& a, const Net& b) { return a.rssi > b.rssi; });
  app.onScan(v);
}

static void doConnect() {
  WiFi.mode(WIFI_STA); wifiUp = true;
  WiFi.begin(app.ssid.c_str(), app.pass.c_str());
  Serial.printf("[upd] connect to \"%s\", heap free %u\n", app.ssid.c_str(), (unsigned)ESP.getFreeHeap());
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) {
    app.progress(-1, app.T("Подключение: ", "Connecting: ") + app.ssid + " " + std::to_string((millis() - t0) / 1000) + "s");
    redraw(); delay(200);
  }
  Serial.printf("[upd] connect %s after %u ms\n", WiFi.status() == WL_CONNECTED ? "ok" : "FAILED", (unsigned)(millis() - t0));
  if (WiFi.status() == WL_CONNECTED) { app.onConnect(true, ""); return; }
  WiFi.disconnect(); app.onConnect(false, "");
}

static void doFetchCatalog() {
  std::string text;
  {   // client, connection and the String are gone before the catalog is parsed: the TLS buffers do not share the heap with the JSON tree
    WiFiClientSecure cl; cl.setInsecure();   // integrity comes from the Ed25519 signature, not from TLS (see README)
    HTTPClient http; http.setTimeout(10000); http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    Serial.printf("[upd] fetch start, heap free %u, max block %u\n", (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());
    if (!http.begin(cl, CATALOG_URL)) { app.onCatalog(false, "", "URL"); return; }
    int code = http.GET();
    Serial.printf("[upd] GET -> %d, size %d, heap free %u\n", code, http.getSize(), (unsigned)ESP.getFreeHeap());
    if (code != 200) { http.end(); app.onCatalog(false, "", std::string("HTTP ") + std::to_string(code)); return; }
    int len = http.getSize();
    if (len > 65536) { http.end(); app.onCatalog(false, "", app.T("Каталог слишком большой.", "The catalog is too big.")); return; }
    { String body = http.getString(); text.assign(body.c_str(), body.length()); }
    http.end();
  }
  Serial.printf("[upd] body %u bytes, heap free %u\n", (unsigned)text.size(), (unsigned)ESP.getFreeHeap());
  if (text.size() > 65536) { app.onCatalog(false, "", app.T("Каталог слишком большой.", "The catalog is too big.")); return; }
  app.onCatalog(true, text, "");
  Serial.printf("[upd] parsed: apps %u, launcher offer %d (%s), heap free %u\n", (unsigned)app.cat.size(), (int)app.lOffer, app.lnew.version.c_str(), (unsigned)ESP.getFreeHeap());
}

// Esc (or BtnA) during a queued download: finish this app, then stop the queue
static void pollCancel() {
  if (!app.batch.active) return;
  vol::update();
  auto& kb = M5Cardputer.Keyboard;
  if (M5Cardputer.BtnA.wasPressed()) app.batch.cancel = true;
  if (kb.isChange() && kb.isPressed()) for (char c : kb.keysState().word) if (c == '`') app.batch.cancel = true;
}

// ---- one TLS session for the whole install queue: the handshake (~1-3 s on this chip) is paid once per host, not per file.
// HTTPClient keeps the socket open between requests (setReuse) when the server allows keep-alive; if it dropped the line meanwhile,
// the next GET fails or the body breaks off, the session is closed and the file is tried again on a fresh connection.
static WiFiClientSecure* netCl = nullptr;
static HTTPClient* netHttp = nullptr;
static std::string netHost;

static void netClose() {
  if (netHttp) { netHttp->end(); delete netHttp; netHttp = nullptr; }
  if (netCl) { netCl->stop(); delete netCl; netCl = nullptr; }
  netHost.clear();
}

// true = the open session is reused (same host), false = a new one was made
static bool netOpen(const std::string& url) {
  std::string h = hostOf(url);
  if (netHttp && netCl && !h.empty() && h == netHost) return true;
  netClose();
  netCl = new WiFiClientSecure(); netCl->setInsecure();   // integrity comes from SHA-256 + Ed25519, not from TLS (see README)
  netHttp = new HTTPClient(); netHttp->setReuse(true); netHttp->setTimeout(15000); netHttp->setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  netHost = h;
  return false;
}

static uint8_t dlSmall[2048];

// One attempt. `retry` is set when the failure is the network's (a retry on a fresh connection may help), not the file's.
static std::string tryDownload(const AppInfo& c, bool& retry, bool& reused) {
  retry = false;
  std::string tmp = "/apps/.dl-" + c.id + ".bin";
  SD.remove(tmp.c_str());
  reused = netOpen(c.url);
  if (!netHttp->begin(*netCl, c.url.c_str())) return app.T("Неверный адрес загрузки.", "Bad download address.");
  int code = netHttp->GET();
  if (code <= 0) { retry = true; return std::string("HTTP ") + std::to_string(code); }
  if (code != 200) { return std::string("HTTP ") + std::to_string(code); }
  File f = SD.open(tmp.c_str(), FILE_WRITE);
  if (!f) return verdictText(V_IO, app.lang);
  // read buffer: PSRAM if the board has it, else the biggest piece of heap that still leaves room for the open TLS session
  uint8_t* buf = nullptr; uint32_t bufN = sizeof dlSmall; bool heapBuf = false;
  if (psramFound()) { buf = (uint8_t*)ps_malloc(32768); if (buf) { bufN = 32768; heapBuf = true; } }
  if (!buf) {
    uint32_t want = chooseBuf((uint32_t)ESP.getMaxAllocHeap(), 24 * 1024, 32 * 1024, sizeof dlSmall);
    if (want > sizeof dlSmall) { buf = (uint8_t*)malloc(want); if (buf) { bufN = want; heapBuf = true; } }
  }
  if (!buf) buf = dlSmall;
  Sha256 h; uint32_t got = 0, fill = 0, lastDraw = 0, lastData = millis(), lastFlush = millis();
  WiFiClient* st = netHttp->getStreamPtr();
  bool fail = false, storeFail = false;
  while (got + fill < c.size && (netHttp->connected() || st->available())) {
    int av = st->available();
    if (av > 0 && fill < bufN) {
      int want = av < (int)(bufN - fill) ? av : (int)(bufN - fill);
      int n = st->readBytes(buf + fill, want);
      if (n > 0) {
        lastData = millis();
        if (got + fill + n > c.size) { fail = true; storeFail = true; break; }   // longer than announced
        fill += n;
      }
    } else if (av <= 0 && millis() - lastData > 15000) { fail = true; break; }
    // one big write per buffer: far fewer SD transactions than a write per TCP chunk
    bool last = got + fill == c.size;
    if (fill && (fill == bufN || last || (av <= 0 && millis() - lastFlush > 40))) {
      if (f.write(buf, fill) != fill) { fail = true; storeFail = true; break; }
      h.update(buf, fill); got += fill; fill = 0; lastFlush = millis();
    } else if (av <= 0) delay(1);
    if (millis() - lastDraw > 150) { lastDraw = millis(); pollCancel(); app.progress((int)(100LL * (got + fill) / c.size), std::to_string((got + fill) / 1024) + " / " + std::to_string(c.size / 1024) + " KB"); redraw(); }
  }
  if (!fail && fill) {   // loop ended on a closed connection with data still buffered
    if (f.write(buf, fill) != fill) { fail = true; storeFail = true; } else { h.update(buf, fill); got += fill; fill = 0; }
  }
  f.close();
  if (heapBuf) free(buf);
  if (fail || got != c.size) {
    SD.remove(tmp.c_str());
    retry = !storeFail;   // a broken-off or stalled body is the connection's fault; an over-long body or a card write error is not
    return app.T("Загрузка прервалась или размер не совпал.", "Download interrupted or the size does not match.");
  }
  netHttp->end();   // keeps the socket for the next file (setReuse); the body has been read in full
  uint8_t sha[32]; h.final(sha);
  if (toHex(sha, 32) != c.sha256) { SD.remove(tmp.c_str()); return app.T("Контрольная сумма SHA-256 не совпала. Файл удалён.", "SHA-256 mismatch. The file was deleted."); }
  uint8_t sg[64]; fromHex(c.sig, sg, 64);
  Verdict v = verifyApp(kPubKey, sg, 64, c.id, c.version, c.size, sha);
  if (v != V_OK) { SD.remove(tmp.c_str()); return std::string(verdictText(v, app.lang)) + " " + app.T("Файл удалён, на карту не записан.", "The file was deleted, not stored."); }
  // verified: move into place (signature and manifest last, so a half-installed app never looks complete)
  std::string base = "/apps/" + c.id;
  SD.remove((base + ".bin").c_str());
  if (!SD.rename(tmp.c_str(), (base + ".bin").c_str())) return verdictText(V_IO, app.lang);
  File sf = SD.open((base + ".sig").c_str(), FILE_WRITE); if (sf) { sf.write(sg, 64); sf.close(); }
  AppInfo m = c; m.sig.clear();
  std::string mj = manifestJson(m);
  SD.remove((base + ".json").c_str());
  File mf = SD.open((base + ".json").c_str(), FILE_WRITE); if (mf) { mf.write((const uint8_t*)mj.data(), mj.size()); mf.close(); }
  Serial.printf("[upd] stored %s: buffer %u B%s, heap free %u, max block %u\n", c.id.c_str(), (unsigned)bufN, heapBuf ? "" : " (static)",
                (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());
  return "";
}

// download -> /apps/.dl-<id>.bin, check size, SHA-256 (computed while the bytes arrive: the file is not read back from the card),
// signature, then rename and write .sig and .json. The app counts as installed only after the signature has matched.
static std::string doDownload(const AppInfo& c) {
  SD.mkdir("/apps");
  std::string err; uint32_t t0 = millis();
  for (int attempt = 0; attempt < 3; attempt++) {
    bool retry = false, reused = false;
    err = tryDownload(c, retry, reused);
    Serial.printf("[upd] %s %u B: %s in %u ms, %s connection, attempt %d\n", c.id.c_str(), (unsigned)c.size, err.empty() ? "ok" : "FAILED",
                  (unsigned)(millis() - t0), reused ? "reused" : "new", attempt + 1);
    if (err.empty() || !retry || app.batch.cancel) break;
    netClose();   // the line is dead or stale: start over on a new connection
  }
  if (!err.empty()) netClose();
  return err;
}

// the launcher image, streamed; the request is sent on the first read (after ota_0 has been erased)
struct HttpSource : Source {
  const std::string url; WiFiClientSecure cl; HTTPClient http; WiFiClient* st = nullptr; bool started = false;
  uint32_t expect;
  HttpSource(const std::string& u, uint32_t n) : url(u), expect(n) {}
  ~HttpSource() { http.end(); }
  int read(uint8_t* buf, int n) override {
    if (!started) {
      started = true; cl.setInsecure();   // integrity comes from SHA-256 + Ed25519, not from TLS
      http.setTimeout(15000); http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
      if (!http.begin(cl, url.c_str()) || http.GET() != 200) return -1;
      int len = http.getSize(); if (len >= 0 && (uint32_t)len != expect) return -1;
      st = http.getStreamPtr();
    }
    if (!st) return -1;
    uint32_t t0 = millis();
    while (millis() - t0 < 15000) {
      int av = st->available();
      if (av > 0) return st->readBytes(buf, av < n ? av : n);
      if (!http.connected()) return -1;
      delay(2);
    }
    return -1;
  }
};

static void doLauncherUpdate() {
  dev.show = true;
  UpdErr e;
  { HttpSource src(app.lnew.url, app.lnew.size); e = stageLauncher(dev, src, app.lnew, kPubKey); }
  if (e != UE_OK) { app.onLauncherUpdate(e); return; }
  wifiOff();
  app.progress(100, app.T("Проверено. Перезапуск...", "Verified. Restarting...")); redraw();
  delay(500);
  esp_restart();
}

// ---------------------------------------------------------------- input + main loop

static Input readInput() {
  Input in;
  auto& kb = M5Cardputer.Keyboard;
  if (M5Cardputer.BtnA.wasPressed()) in.btn = true;
  if (kb.isChange() && kb.isPressed()) {
    auto ks = kb.keysState();
    if (ks.enter) in.ok = true;
    if (ks.del) in.del = true;
    if (ks.tab) in.tab = true;
    for (char c : ks.word) {
      if (c == '`') in.back = true;     // Esc key
      else in.text += c;
    }
    if (app.scr == App::PASS) { in.back = false; for (char c : ks.word) if (c == '`') in.text += c; }
  }
  return in;
}

static void saveState() {
  if (app.langDirty) { app.langDirty = false; prefs.putUChar("lang", (uint8_t)app.lang); }
  if (app.saveCreds) {   // the shared network: apps read it through settings::wifi() (same NVS "launcher" ssid/pass as before)
    app.saveCreds = false;
    settings::setWifi(app.savedSsid.c_str(), app.savedPass.c_str());
  }
  if (app.volDirty) { app.volDirty = false; vol::setLevel(app.volLevel); }   // clicks at the new level, saved by vol::update()
  if (app.micDirty) { app.micDirty = false; settings::setMicLevel(app.micLevel); }
}

static void runAction() {
  Act a = app.act; int arg = app.actArg;
  app.act = A_NONE;
  switch (a) {
    case A_LAUNCH: {
      Installed it = app.apps[arg];
      Verdict v = launchApp(it);
      if (v != V_OK) app.showMsg(true, app.T("Запуск отклонён", "Launch refused"), verdictText(v, app.lang), App::LIST);
      break;
    }
    case A_SCAN: doScan(); break;
    case A_CONNECT: doConnect(); break;
    case A_FETCH: netClose(); doFetchCatalog(); refreshFree(); break;
    case A_DOWNLOAD: {
      AppInfo c = app.cat[arg];
      bool inBatch = app.batch.active;
      if (inBatch) app.batch.mark(millis());
      std::string err = doDownload(c);
      if (inBatch) app.batch.fileDone(millis(), err.empty() ? c.size : 0);
      scanApps(); refreshFree();
      app.onDownload(err.empty(), err);
      if (!app.batch.active) {   // a single download, or the queue just ended: the TLS session is not needed any more
        netClose();
        if (inBatch) Serial.printf("[upd] queue \"%s\" done: ok %d, failed %d, skipped %d, %u KB in %u ms (%u KB/s), heap free %u\n", app.batch.title.c_str(),
                                  app.batch.ok, app.batch.failed, app.batch.skipped, (unsigned)(app.batch.bytes / 1024), (unsigned)app.batch.ms(),
                                  (unsigned)app.batch.kbPerSec(), (unsigned)ESP.getFreeHeap());
      }
      break;
    }
    case A_LEAVE_UPDATER: netClose(); wifiOff(); break;
    case A_LAUNCHER_UPDATE: netClose(); doLauncherUpdate(); break;
    default: break;
  }
}

// The copier: this image runs from ota_0 with a COPY job and rewrites factory. Never returns.
static void runCopier(const std::string& ver) {
  dev.show = true; app.copierScreen(ver, 0, PW_CHECK); redraw();
  CopyResult r = copyFactory(dev);
  if (r == C_FAILED) {
    app.copier = false;
    app.showMsg(true, app.T("Ошибка записи", "Write error"), app.T("Не удалось записать лаунчер. Пробую ещё раз...", "Could not write the launcher. Trying again..."), App::MSG);
    redraw(); delay(3000);
  } else { app.copierScreen(ver, 100, PW_VERIFY); redraw(); delay(300); }
  esp_restart();
}

// Quiet power-on check: saved Wi-Fi -> catalog -> offer the launcher update once. Any failure is a normal start, no error on screen.
// A short "Checking for updates..." line is shown (at most ~14 s) so a frozen-looking start is explained.
static bool prevCrashed = false;   // set in setup() from esp_reset_reason()
static void bootCheck() {
  bool have = !app.savedSsid.empty();
  if (bootCheckDecision(have, app.scr != App::LIST, true, true, nullptr, app.runVersion, prevCrashed) == BC_SKIP) return;
  app.busy(app.T("Лаунчер", "Launcher"), app.T("Проверка обновлений...", "Checking for updates...")); app.quietBusy = true; redraw();
  WiFi.mode(WIFI_STA); wifiUp = true; WiFi.begin(app.savedSsid.c_str(), app.savedPass.c_str());
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 8000) delay(100);
  bool conn = WiFi.status() == WL_CONNECTED, got = false; LauncherInfo li; bool parsed = false;
  if (conn) {
    WiFiClientSecure cl; cl.setInsecure();
    HTTPClient http; http.setTimeout(6000); http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    if (http.begin(cl, CATALOG_URL) && http.GET() == 200 && http.getSize() <= 65536) {
      String body = http.getString(); got = body.length() <= 65536; if (got) parsed = parseLauncher(body.c_str(), li);
    }
    http.end();
  }
  BootCheck r = bootCheckDecision(true, false, conn, got, parsed ? &li : nullptr, app.runVersion);
  Serial.printf("[upd] boot check: connected %d, catalog %d, launcher entry %d (%s) -> %s, heap free %u\n", (int)conn, (int)got, (int)parsed,
                li.version.c_str(), r == BC_OFFER ? "offer" : "no offer", (unsigned)ESP.getFreeHeap());
  app.scr = App::LIST;
  if (r == BC_OFFER) app.onBootOffer(li); else wifiOff();
}

static const char* resetName(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON: return "POWERON"; case ESP_RST_SW: return "SW"; case ESP_RST_PANIC: return "PANIC";
    case ESP_RST_INT_WDT: return "INT_WDT"; case ESP_RST_TASK_WDT: return "TASK_WDT"; case ESP_RST_WDT: return "WDT";
    case ESP_RST_BROWNOUT: return "BROWNOUT"; case ESP_RST_DEEPSLEEP: return "DEEPSLEEP"; case ESP_RST_EXT: return "EXT"; default: return "UNKNOWN";
  }
}

void setup() {
  esp_reset_reason_t rr = esp_reset_reason();
  Serial.begin(115200);
  Serial.printf("\n[boot] launcher %s, reset reason %s (%d), heap free %u\n", LAUNCHER_VERSION, resetName(rr), (int)rr, (unsigned)ESP.getFreeHeap());
  // self-update first, before anything that could crash: a copier boot is counted in NVS (selfupdate.h onBoot)
  Boot boot = onBoot(dev, kPubKey);
  if (boot.next == B_RESTART) esp_restart();
  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true);
  M5Cardputer.Display.setRotation(1);
  vol::apply(140);
  cv.setColorDepth(16);
  cv.createSprite(gx::W, gx::H);
  prefs.begin("launcher", false);
  app.lang = prefs.getUChar("lang", 1) ? 1 : 0;
  { String s, p; settings::wifi(s, p); app.savedSsid = s.c_str(); app.savedPass = p.c_str(); }
  app.volLevel = vol::level();
  app.micLevel = settings::micLevel();
  if (boot.next == B_COPY) runCopier(boot.version);
  if (boot.next == B_STUCK) {   // a launcher in ota_0 with a broken factory and no job: starting an app would overwrite the only launcher
    app.showMsg(true, app.T("Лаунчер повреждён", "Launcher damaged"), app.T("Прошейте лаунчер заново через веб-установщик. Приложения на карте не пропадут.",
                "Flash the launcher again with the web installer. The apps on the card are kept."), App::MSG);
    for (;;) { redraw(); delay(1000); }
  }
  // we run from the factory partition: make sure no stale otadata points at an app
  if (dev.running() == P_FACTORY) dev.bootFactory();
  app.bootNote(boot.note, boot.version);
  prevCrashed = rr == ESP_RST_PANIC || rr == ESP_RST_INT_WDT || rr == ESP_RST_TASK_WDT || rr == ESP_RST_WDT || rr == ESP_RST_BROWNOUT;
  if (prevCrashed) {
    std::string why = rr == ESP_RST_BROWNOUT ? app.T("питание просело (brownout)", "power dip (brownout)") :
                      rr == ESP_RST_PANIC ? app.T("сбой программы (panic)", "program crash (panic)") : app.T("зависание (watchdog)", "hang (watchdog)");
    app.showMsg(true, app.T("Прошлый запуск", "Last run"), std::string(app.T("Устройство перезагрузилось: ", "The device restarted: ")) + why + " [" + resetName(rr) + "]. " + app.T("Enter - закрыть.", "Enter to close."), App::LIST);
  }
  SPI.begin(40, 39, 14, 12);
  app.sdOk = SD.begin(12, SPI, 25000000);
  scanApps();
  bootCheck();
}

void loop() {
  vol::update();
  if (!app.volDirty) app.volLevel = vol::level();   // Fn + - / = also moves the Settings bar
  Input in = readInput();
  app.update(in);
  saveState();
  redraw();
  vol::overlay();
  if (app.act != A_NONE) { runAction(); saveState(); }
  delay(5);
}
