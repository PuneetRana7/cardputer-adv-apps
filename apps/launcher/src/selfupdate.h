// Launcher self-update over Wi-Fi. Pure logic: the flash, NVS and boot partition are behind `Dev`, so the same code runs on
// the device (main.cpp) and in the host tests, where power is cut after every single flash/NVS operation.
//
// Scheme (the launcher lives in `factory`, apps run from `ota_0`; see README "Self-update"):
//   1. factory (old launcher): download the new launcher image into ota_0, hash it while writing, read it back, check SHA-256 and the
//      Ed25519 signature (own domain "cardputer-launcher-v1", so an app signature can never pass as a launcher one), then write the job
//      to NVS (state COPY + size, sha256, sig, version) and point otadata at ota_0. Restart.
//   2. ota_0 (the NEW launcher image, started as "copier"): only with a COPY job whose sha256 + signature match ota_0 itself. Erases
//      factory, writes it from ota_0 with the first 4 KB (image magic) LAST, reads factory back and compares the sha256. Then job = DONE,
//      otadata erased. Restart.
//   3. factory (new launcher): DONE -> "updated to vY", job cleared.
// Power cut anywhere: before step 1 ends otadata is blank -> old factory boots (intact). During step 2 otadata points at ota_0, which
// holds the complete signed image -> the copier runs again. A half-written factory has no image magic, so even with a blank otadata the
// bootloader cannot boot it and falls back to ota_0 (bootloader_utility_load_boot_image tries the other app partitions).
#pragma once
#include <stdint.h>
#include <string.h>
#include <string>
#include <monocypher.h>
#include <monocypher-ed25519.h>
#include "json.h"
#include "hex.h"
#include "sha256.h"
#include "version.h"
#include "sign.h"

namespace lc {

constexpr uint32_t kFactorySize = 0x180000;   // factory partition, see partitions.csv
constexpr const char* kLauncherDomain = "cardputer-launcher-v1";
constexpr const char* kLauncherUrl = "https://glintparty.com/cardputer/launcher/launcher.bin";

// ---------------------------------------------------------------- catalog entry + decision

// catalog.json, top level (ignored by older launchers):
//   "launcher":{"version":"1.1.0","size":1220000,"sha256":"<64 hex>","sig":"<128 hex>","url":"https://.../launcher-1.1.0.bin"}
struct LauncherInfo { std::string version, sha256, sig, url; uint32_t size = 0; };

inline bool parseLauncher(const json::Val& root, LauncherInfo& li);
inline bool parseLauncher(const std::string& text, LauncherInfo& li) {
  json::Val root;
  return json::parse(text, root) && parseLauncher(root, li);
}
inline bool parseLauncher(const json::Val& root, LauncherInfo& li) {
  li = LauncherInfo();
  if (root.t != json::OBJ) return false;
  const json::Val* o = root.get("launcher");
  if (!o || o->t != json::OBJ) return false;
  li.version = o->str("version"); li.sha256 = o->str("sha256"); li.sig = o->str("sig"); li.url = o->str("url");
  double sz = o->num("size", -1);
  uint8_t b[64];
  if (!validVersion(li.version) || sz < 4096 || sz > kFactorySize) return false;
  if (li.sha256.size() != 64 || !fromHex(li.sha256, b, 32) || li.sha256 != toHex(b, 32)) return false;
  if (!fromHex(li.sig, b, 64)) return false;
  if (li.url.empty()) li.url = kLauncherUrl;
  if (li.url.compare(0, 8, "https://") != 0) return false;
  li.size = (uint32_t)sz;
  return true;
}

// offer the update only for a strictly newer version (no rollback, no "same version, other build": the launcher cannot cheaply hash itself)
inline bool shouldOfferLauncher(const LauncherInfo* li, const std::string& running) {
  return li && validVersion(li->version) && li->size && cmpVersion(li->version, running) > 0;
}

// Quiet check at power-on: what to do after each step. Only BC_OFFER shows anything; every failure is a silent normal start.
enum BootCheck : uint8_t { BC_SKIP, BC_NONE, BC_OFFER };
inline BootCheck bootCheckDecision(bool haveWifi, bool noteShown, bool connected, bool fetched, const LauncherInfo* li, const std::string& running,
                                    bool prevCrashed = false) {
  if (!haveWifi || noteShown) return BC_SKIP;          // nothing saved, or a boot message is already on screen
  if (prevCrashed) return BC_SKIP;                     // the last run died (panic / watchdog / brownout): no network work, or a crash in it would loop
  if (!connected || !fetched) return BC_NONE;          // no network / catalog not loaded
  return shouldOfferLauncher(li, running) ? BC_OFFER : BC_NONE;   // li is null when the entry is missing or malformed
}

inline std::string launcherSignedMessage(const std::string& version, uint32_t size, const uint8_t sha[32]) {
  return std::string(kLauncherDomain) + "\n" + version + "\n" + std::to_string(size) + "\n" + toHex(sha, 32) + "\n";
}
inline bool verifyLauncher(const uint8_t pub[32], const uint8_t sig[64], const std::string& version, uint32_t size, const uint8_t sha[32]) {
  std::string m = launcherSignedMessage(version, size, sha);
  return crypto_ed25519_check(sig, pub, (const uint8_t*)m.data(), m.size()) == 0;
}

// ---------------------------------------------------------------- device interface

enum Part : uint8_t { P_FACTORY, P_OTA0 };

// the job kept in NVS (one blob: NVS writes it atomically)
enum JobState : uint8_t { J_NONE = 0, J_COPY = 1, J_DONE = 2, J_FAILED = 3 };
struct Job {
  uint32_t magic = 0;
  uint8_t state = J_NONE, tries = 0, resumes = 0, pad = 0;
  uint32_t size = 0;
  uint8_t sha[32] = {0}, sig[64] = {0};
  char version[24] = {0};
  static constexpr uint32_t kMagic = 0x4C555044;   // "LUPD"
  bool valid() const { return magic == kMagic && state <= J_FAILED && size <= kFactorySize && memchr(version, 0, sizeof version); }
};

struct Dev {
  virtual ~Dev() {}
  virtual Part running() = 0;
  virtual bool read(Part p, uint32_t off, uint8_t* buf, uint32_t n) = 0;
  virtual bool erase(Part p, uint32_t off, uint32_t n) = 0;          // n multiple of 4096
  virtual bool write(Part p, uint32_t off, const uint8_t* buf, uint32_t n) = 0;
  virtual bool loadJob(Job& j) = 0;                                   // false = none
  virtual bool saveJob(const Job& j) = 0;
  virtual void clearJob() = 0;
  virtual bool bootOta0() = 0;       // otadata -> ota_0 (esp_ota_set_boot_partition also checks the image)
  virtual void bootFactory() = 0;    // erase otadata -> next reset boots factory
  virtual bool imageValid(Part p) = 0;   // esp_image_verify
  virtual void progress(int pct, int what) { (void)pct; (void)what; }
};

enum UpdErr : uint8_t { UE_OK, UE_NET, UE_SIZE, UE_SHA, UE_SIG, UE_FLASH, UE_IMAGE };
enum ProgWhat : uint8_t { PW_DOWNLOAD, PW_CHECK, PW_ERASE, PW_WRITE, PW_VERIFY };

constexpr uint32_t kChunk = 4096;
constexpr int kMaxTries = 3, kMaxResumes = 3;

inline uint32_t roundUp4k(uint32_t n) { return (n + 4095) & ~4095u; }

inline bool hashPart(Dev& d, Part p, uint32_t size, uint8_t out[32], int what = -1) {
  Sha256 h; static uint8_t buf[kChunk];
  for (uint32_t off = 0; off < size; off += kChunk) {
    uint32_t n = size - off < kChunk ? size - off : kChunk;
    if (!d.read(p, off, buf, n)) return false;
    h.update(buf, n);
    if (what >= 0) d.progress((int)(100LL * (off + n) / size), what);
  }
  h.final(out);
  return true;
}

// ota_0 holds exactly the signed launcher image described by the job
inline bool stagedOk(Dev& d, const Job& j, const uint8_t pub[32]) {
  if (!j.size || j.size > kFactorySize) return false;
  uint8_t sha[32];
  if (!hashPart(d, P_OTA0, j.size, sha, PW_CHECK) || memcmp(sha, j.sha, 32) != 0) return false;
  return verifyLauncher(pub, j.sig, j.version, j.size, j.sha);
}
inline bool factoryIs(Dev& d, const Job& j) {
  uint8_t sha[32];
  return hashPart(d, P_FACTORY, j.size, sha, PW_VERIFY) && memcmp(sha, j.sha, 32) == 0;
}

// ---------------------------------------------------------------- step 1: factory stages the new image into ota_0

struct Source { virtual ~Source() {} virtual int read(uint8_t* buf, int n) = 0; };   // bytes read, <= 0 = connection lost

inline UpdErr stageLauncher(Dev& d, Source& src, const LauncherInfo& li, const uint8_t pub[32]) {
  uint8_t want[32], sig[64];
  if (!fromHex(li.sha256, want, 32) || !fromHex(li.sig, sig, 64) || li.size > kFactorySize || li.version.size() >= sizeof(Job().version)) return UE_SIZE;
  d.clearJob();   // a stale job must never point at what is written now
  d.progress(0, PW_ERASE);
  if (!d.erase(P_OTA0, 0, roundUp4k(li.size))) return UE_FLASH;
  static uint8_t buf[kChunk];
  Sha256 h; uint32_t got = 0;
  while (got < li.size) {
    uint32_t want_n = li.size - got < kChunk ? li.size - got : kChunk;
    uint32_t fill = 0;
    while (fill < want_n) { int n = src.read(buf + fill, (int)(want_n - fill)); if (n <= 0) return UE_NET; fill += (uint32_t)n; }
    h.update(buf, fill);
    if (!d.write(P_OTA0, got, buf, fill)) return UE_FLASH;
    got += fill;
    d.progress((int)(100LL * got / li.size), PW_DOWNLOAD);
  }
  uint8_t sha[32]; h.final(sha);
  if (memcmp(sha, want, 32) != 0) return UE_SHA;
  if (!verifyLauncher(pub, sig, li.version, li.size, sha)) return UE_SIG;
  Job j; j.magic = Job::kMagic; j.state = J_COPY; j.size = li.size;
  memcpy(j.sha, sha, 32); memcpy(j.sig, sig, 64); strncpy(j.version, li.version.c_str(), sizeof j.version - 1);
  if (!stagedOk(d, j, pub)) return UE_FLASH;     // read back what is in flash, not what came over the air
  if (!d.saveJob(j)) return UE_FLASH;
  if (!d.bootOta0()) { d.clearJob(); return UE_IMAGE; }
  return UE_OK;   // caller restarts
}

// ---------------------------------------------------------------- boot: what this launcher image does on start

enum BootNext : uint8_t {
  B_MENU,      // normal launcher
  B_RESTART,   // otadata changed, restart now
  B_COPY,      // copier: call copyFactory()
  B_STUCK      // ota_0 launcher without a usable factory and without a job (should not happen): no app may be started
};
enum BootNote : uint8_t { N_NONE, N_UPDATED, N_FAILED };
struct Boot { BootNext next = B_MENU; BootNote note = N_NONE; std::string version; };

inline Boot onBoot(Dev& d, const uint8_t pub[32]) {
  Boot b; Job j;
  bool have = d.loadJob(j) && j.valid();
  if (have) b.version = j.version;
  if (d.running() == P_OTA0) {
    // A launcher image in ota_0 is the copier only with a COPY job that describes ota_0 itself (sha256 + signature).
    // Every copier boot is counted before anything else runs (main.cpp calls this before the display is set up), so a new image that
    // keeps crashing gives the board back to the old factory as long as factory was not touched yet.
    if (have && j.state == J_COPY && stagedOk(d, j, pub)) {
      if (++j.tries > kMaxTries) {
        bool fac = d.imageValid(P_FACTORY);
        if (fac && !factoryIs(d, j)) { j.state = J_FAILED; d.saveJob(j); d.bootFactory(); b.next = B_RESTART; return b; }
        j.tries = kMaxTries + 1;   // factory is half-written (no magic) or already new: never give up, the copier must finish
      }
      d.saveJob(j);
      b.next = B_COPY; return b;
    }
    // anything else (no job, DONE, a job for another image): hand the board back to factory, like an app does
    if (!d.imageValid(P_FACTORY)) { b.next = B_STUCK; return b; }
    if (have && j.state == J_COPY) { j.state = J_FAILED; d.saveJob(j); }
    d.bootFactory(); b.next = B_RESTART; return b;
  }
  if (!have) { if (d.loadJob(j)) d.clearJob(); return b; }   // drop a garbled job
  if (j.state == J_DONE) { d.clearJob(); b.note = N_UPDATED; return b; }
  if (j.state == J_FAILED) { d.clearJob(); b.note = N_FAILED; return b; }
  // COPY seen from factory: the job was written but otadata was not (power cut), or the copier was rolled back before it started.
  if (factoryIs(d, j)) { d.clearJob(); b.note = N_UPDATED; return b; }
  if (++j.resumes > kMaxResumes || !stagedOk(d, j, pub)) { d.clearJob(); b.note = N_FAILED; return b; }   // an app overwrote ota_0, or give up
  if (!d.saveJob(j) || !d.bootOta0()) { d.clearJob(); b.note = N_FAILED; return b; }
  b.next = B_RESTART; return b;
}

// ---------------------------------------------------------------- step 2: the copier (running from ota_0) rewrites factory

// C_FAILED: flash error; main.cpp shows it and restarts, otadata still points at ota_0, so the copy is tried again
enum CopyResult : uint8_t { C_RESTART, C_FAILED };

inline CopyResult copyFactory(Dev& d) {
  Job j;
  if (!d.loadJob(j) || !j.valid() || j.state != J_COPY) return C_FAILED;
  if (!factoryIs(d, j)) {
    d.progress(0, PW_ERASE);
    if (!d.erase(P_FACTORY, 0, roundUp4k(j.size))) return C_FAILED;
    d.progress(0, PW_WRITE);
    static uint8_t buf[kChunk];
    // everything after the first sector, then the first sector: a half-written factory never carries the image magic
    for (uint32_t off = kChunk; off < j.size; off += kChunk) {
      uint32_t n = j.size - off < kChunk ? j.size - off : kChunk;
      if (!d.read(P_OTA0, off, buf, n) || !d.write(P_FACTORY, off, buf, n)) return C_FAILED;
      d.progress((int)(100LL * off / j.size), PW_WRITE);
    }
    uint32_t n0 = j.size < kChunk ? j.size : kChunk;
    if (!d.read(P_OTA0, 0, buf, n0) || !d.write(P_FACTORY, 0, buf, n0)) return C_FAILED;
    d.progress(100, PW_WRITE);
    if (!factoryIs(d, j)) return C_FAILED;
  }
  j.state = J_DONE;
  if (!d.saveJob(j)) return C_FAILED;
  d.bootFactory();
  return C_RESTART;
}

}  // namespace lc
