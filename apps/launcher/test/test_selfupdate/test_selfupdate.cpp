// Launcher self-update: the "update or not" decision, the catalog entry, the signature domain, and the copier state machine
// on a simulated board (NOR flash, otadata, NVS job, the ESP-IDF bootloader's choice of partition). Power is cut after every single
// flash/NVS operation, once and twice in a row, and the board must always boot a launcher and end with a consistent factory.
#include <unity.h>
#include <string.h>
#include <string>
#include <vector>
#include "selfupdate.h"
using namespace lc;

void setUp() {}
void tearDown() {}

struct Key { uint8_t sk[64], pk[32]; };
static Key makeKey(uint8_t fill) { Key k; uint8_t seed[32]; memset(seed, fill, 32); crypto_ed25519_key_pair(k.sk, k.pk, seed); return k; }
static const Key K = makeKey(7), OTHER = makeKey(9);

// ---- simulated images: [0]=0xE9 magic, [1]=kind ('L' launcher, 'A' app), [2..5]=length, [6..21]=version, payload, last 32 = sha256
static std::vector<uint8_t> image(char kind, const char* ver, uint32_t len, uint8_t salt) {
  std::vector<uint8_t> b(len); uint32_t s = 0x9E3779B9u * (salt + 1);
  for (auto& x : b) { s = s * 1664525u + 1013904223u; x = (uint8_t)(s >> 24); }
  b[0] = 0xE9; b[1] = (uint8_t)kind; memcpy(&b[2], &len, 4); memset(&b[6], 0, 16); strncpy((char*)&b[6], ver, 15);
  Sha256 h; h.update(b.data(), len - 32); h.final(&b[len - 32]);
  return b;
}
static std::string shaHex(const std::vector<uint8_t>& b) { Sha256 h; h.update(b.data(), b.size()); uint8_t o[32]; h.final(o); return toHex(o, 32); }
static LauncherInfo infoFor(const std::vector<uint8_t>& img, const char* ver, const Key& k = K) {
  LauncherInfo li; li.version = ver; li.size = (uint32_t)img.size(); li.sha256 = shaHex(img); li.url = kLauncherUrl;
  uint8_t sha[32]; fromHex(li.sha256, sha, 32);
  std::string m = launcherSignedMessage(ver, li.size, sha); uint8_t sig[64];
  crypto_ed25519_sign(sig, k.sk, (const uint8_t*)m.data(), m.size()); li.sig = toHex(sig, 64);
  return li;
}

struct PowerCut {};
struct Sim : Dev {
  static const uint32_t PART = 64 * 1024;
  std::vector<uint8_t> fac = std::vector<uint8_t>(PART, 0xFF), ota = std::vector<uint8_t>(PART, 0xFF);
  bool odOta0 = false;          // otadata points at ota_0
  bool hasJob = false; Job job;
  Part run = P_FACTORY;
  long budget = -1;             // mutating operations left before the power is cut, -1 = never
  int ops = 0, failFactoryWrites = 0;
  std::vector<int> progressSeen;
  std::vector<uint8_t>& mem(Part p) { return p == P_FACTORY ? fac : ota; }
  bool cutNow() { ops++; if (budget < 0) return false; if (budget == 0) return true; budget--; return false; }
  Part running() override { return run; }
  bool read(Part p, uint32_t off, uint8_t* buf, uint32_t n) override { if (off + n > PART) return false; memcpy(buf, &mem(p)[off], n); return true; }
  bool erase(Part p, uint32_t off, uint32_t n) override {   // one operation per 4 KB sector; a cut leaves a half-erased sector
    if (off % 4096 || n % 4096 || off + n > PART) return false;
    for (uint32_t s = off; s < off + n; s += 4096) {
      if (cutNow()) { memset(&mem(p)[s], 0xFF, 2048); throw PowerCut(); }
      memset(&mem(p)[s], 0xFF, 4096);
    }
    return true;
  }
  bool write(Part p, uint32_t off, const uint8_t* buf, uint32_t n) override {   // NOR: bits only go 1 -> 0
    if (off + n > PART) return false;
    if (p == P_FACTORY && failFactoryWrites) { failFactoryWrites--; return false; }
    uint32_t m = n;
    bool cut = cutNow(); if (cut) m = n / 2;
    for (uint32_t i = 0; i < m; i++) mem(p)[off + i] &= buf[i];
    if (cut) throw PowerCut();
    return true;
  }
  bool loadJob(Job& j) override { if (!hasJob) return false; j = job; return true; }
  bool saveJob(const Job& j) override { if (cutNow()) throw PowerCut(); job = j; hasJob = true; return true; }   // NVS: atomic
  void clearJob() override { if (!hasJob) return; if (cutNow()) throw PowerCut(); hasJob = false; }
  bool bootOta0() override { if (!imageValid(P_OTA0)) return false; if (cutNow()) throw PowerCut(); odOta0 = true; return true; }
  void bootFactory() override { if (!odOta0) return; if (cutNow()) throw PowerCut(); odOta0 = false; }
  bool imageValid(Part p) override {
    auto& m = mem(p); uint32_t len; memcpy(&len, &m[2], 4);
    if (m[0] != 0xE9 || len < 64 || len > PART) return false;
    Sha256 h; h.update(m.data(), len - 32); uint8_t o[32]; h.final(o);
    return memcmp(o, &m[len - 32], 32) == 0;
  }
  void progress(int pct, int) override { progressSeen.push_back(pct); }
  char kindAt(Part p) { return (char)mem(p)[1]; }
  std::string verAt(Part p) { return std::string((const char*)&mem(p)[6]); }
  // the ESP-IDF bootloader: otadata -> ota_0 if valid, else factory, else any valid app partition (fallback loop)
  bool pick(Part& p) {
    if (odOta0 && imageValid(P_OTA0)) { p = P_OTA0; return true; }
    if (imageValid(P_FACTORY)) { p = P_FACTORY; return true; }
    if (imageValid(P_OTA0)) { p = P_OTA0; return true; }
    return false;
  }
};

struct MemSource : Source {
  const std::vector<uint8_t>& b; size_t pos = 0, cutAt;
  MemSource(const std::vector<uint8_t>& v, size_t cut = (size_t)-1) : b(v), cutAt(cut) {}
  int read(uint8_t* buf, int n) override {
    if (pos >= cutAt || pos >= b.size()) return -1;
    size_t k = std::min((size_t)n, std::min(b.size() - pos, cutAt - pos)); if (k > 1000) k = 1000;   // odd sizes like a socket
    memcpy(buf, &b[pos], k); pos += k; return (int)k;
  }
};

// one power-on: boot whatever the bootloader picks and run it. Returns false when no launcher came up (brick or an app).
enum Outcome { O_MENU, O_RESTART, O_BRICK, O_APP };
static Outcome powerOn(Sim& s, BootNote* note = nullptr) {
  Part p; if (!s.pick(p)) return O_BRICK;
  s.run = p;
  if (s.kindAt(p) != 'L') return O_APP;
  Boot b = onBoot(s, K.pk);
  if (note) *note = b.note;
  if (b.next == B_MENU) { if (p == P_FACTORY) s.bootFactory(); return O_MENU; }
  if (b.next == B_COPY) { copyFactory(s); return O_RESTART; }
  if (b.next == B_STUCK) return O_BRICK;
  return O_RESTART;
}
// keep powering on until the menu shows; every boot must be a launcher
static bool settle(Sim& s, BootNote* note, int maxBoots = 30) {
  for (int i = 0; i < maxBoots; i++) {
    BootNote n = N_NONE;
    Outcome o;
    try { o = powerOn(s, &n); } catch (PowerCut&) { s.budget = -1; continue; }
    if (o == O_BRICK || o == O_APP) return false;
    if (n != N_NONE && note) *note = n;
    if (o == O_MENU) return true;
  }
  return false;
}

static const uint32_t IMG = 3 * 4096 + 1000;   // 3 full chunks + a partial one
static std::vector<uint8_t> V1 = image('L', "1.0.0", IMG - 3000, 1), V2 = image('L', "1.1.0", IMG, 2), APP = image('A', "1.0.0", 9000, 3);

static Sim fresh() {
  Sim s; memcpy(s.fac.data(), V1.data(), V1.size()); memcpy(s.ota.data(), APP.data(), APP.size()); return s;
}
static bool factoryIsImg(Sim& s, const std::vector<uint8_t>& img) { return memcmp(s.fac.data(), img.data(), img.size()) == 0 && s.imageValid(P_FACTORY); }
// the whole update as the user starts it: in the factory menu, stage, restart, then boots until the menu
static UpdErr stage(Sim& s, const LauncherInfo& li, const std::vector<uint8_t>& img) { s.run = P_FACTORY; MemSource src(img); return stageLauncher(s, src, li, K.pk); }

// ------------------------------------------------------------------ decision + catalog entry

void test_offer_only_a_strictly_newer_launcher() {
  LauncherInfo li = infoFor(V2, "1.1.0");
  TEST_ASSERT_TRUE(shouldOfferLauncher(&li, "1.0.0"));
  TEST_ASSERT_TRUE(shouldOfferLauncher(&li, "1.0.9"));
  TEST_ASSERT_FALSE(shouldOfferLauncher(&li, "1.1.0"));     // same version: nothing
  TEST_ASSERT_FALSE(shouldOfferLauncher(&li, "1.1"));       // "1.1" == "1.1.0"
  TEST_ASSERT_FALSE(shouldOfferLauncher(&li, "1.2.0"));     // older in the catalog: never a rollback
  TEST_ASSERT_FALSE(shouldOfferLauncher(nullptr, "1.0.0"));
  li.version = "1.x"; TEST_ASSERT_FALSE(shouldOfferLauncher(&li, "1.0.0"));
}

void test_catalog_launcher_entry() {
  LauncherInfo li = infoFor(V2, "1.1.0");
  auto cat = [&](const std::string& extra) {
    return std::string("{\"schema\":1,\"apps\":[],\"launcher\":{\"version\":\"1.1.0\",\"size\":") + std::to_string(li.size) +
           ",\"sha256\":\"" + li.sha256 + "\",\"sig\":\"" + li.sig + "\"" + extra + "}}";
  };
  LauncherInfo got;
  TEST_ASSERT_TRUE(parseLauncher(cat(""), got));
  TEST_ASSERT_EQUAL_STRING("1.1.0", got.version.c_str()); TEST_ASSERT_EQUAL_UINT32(li.size, got.size);
  TEST_ASSERT_EQUAL_STRING(kLauncherUrl, got.url.c_str());   // default url
  TEST_ASSERT_TRUE(parseLauncher(cat(",\"url\":\"https://x.example/l.bin\""), got));
  TEST_ASSERT_EQUAL_STRING("https://x.example/l.bin", got.url.c_str());
  TEST_ASSERT_FALSE(parseLauncher(cat(",\"url\":\"http://x.example/l.bin\""), got));   // https only
  TEST_ASSERT_FALSE(parseLauncher("{\"schema\":1,\"apps\":[]}", got));                 // no entry: nothing to offer
  std::string big = cat(""); size_t p = big.find(std::to_string(li.size)); big.replace(p, std::to_string(li.size).size(), std::to_string(kFactorySize + 1));
  TEST_ASSERT_FALSE(parseLauncher(big, got));                                           // does not fit factory
  std::string badSha = cat(""); badSha.replace(badSha.find(li.sha256), 2, "zz");
  TEST_ASSERT_FALSE(parseLauncher(badSha, got));
  std::string shortSig = cat(""); shortSig.replace(shortSig.find(li.sig), 128, li.sig.substr(0, 126));
  TEST_ASSERT_FALSE(parseLauncher(shortSig, got));
}

void test_launcher_signature_has_its_own_domain() {
  LauncherInfo li = infoFor(V2, "1.1.0");
  uint8_t sha[32], sig[64]; fromHex(li.sha256, sha, 32); fromHex(li.sig, sig, 64);
  TEST_ASSERT_TRUE(verifyLauncher(K.pk, sig, "1.1.0", li.size, sha));
  TEST_ASSERT_FALSE(verifyLauncher(OTHER.pk, sig, "1.1.0", li.size, sha));          // another key
  TEST_ASSERT_FALSE(verifyLauncher(K.pk, sig, "1.2.0", li.size, sha));              // edited version
  TEST_ASSERT_FALSE(verifyLauncher(K.pk, sig, "1.1.0", li.size + 1, sha));          // edited size
  // the launcher signature is not an app signature for id "launcher", and an app signature is not a launcher one
  TEST_ASSERT_EQUAL(V_BAD_SIG, verifyApp(K.pk, sig, 64, "launcher", "1.1.0", li.size, sha));
  std::string m = signedMessage("launcher", "1.1.0", li.size, sha); uint8_t asig[64];
  crypto_ed25519_sign(asig, K.sk, (const uint8_t*)m.data(), m.size());
  TEST_ASSERT_FALSE(verifyLauncher(K.pk, asig, "1.1.0", li.size, sha));
}

// ------------------------------------------------------------------ the happy path

void test_update_without_interruption() {
  Sim s = fresh(); LauncherInfo li = infoFor(V2, "1.1.0");
  TEST_ASSERT_EQUAL(UE_OK, stage(s, li, V2));
  TEST_ASSERT_TRUE(s.hasJob); TEST_ASSERT_EQUAL(J_COPY, s.job.state); TEST_ASSERT_TRUE(s.odOta0);
  TEST_ASSERT_TRUE(factoryIsImg(s, V1));                    // factory untouched until the restart
  // boot 1: ota_0 = the copier
  s.run = P_OTA0; Boot b = onBoot(s, K.pk); TEST_ASSERT_EQUAL(B_COPY, b.next); TEST_ASSERT_EQUAL_STRING("1.1.0", b.version.c_str());
  TEST_ASSERT_EQUAL(C_RESTART, copyFactory(s));
  TEST_ASSERT_TRUE(factoryIsImg(s, V2)); TEST_ASSERT_FALSE(s.odOta0); TEST_ASSERT_EQUAL(J_DONE, s.job.state);
  // boot 2: the new factory says so once
  Part p; TEST_ASSERT_TRUE(s.pick(p)); TEST_ASSERT_EQUAL(P_FACTORY, p); s.run = P_FACTORY;
  b = onBoot(s, K.pk); TEST_ASSERT_EQUAL(B_MENU, b.next); TEST_ASSERT_EQUAL(N_UPDATED, b.note); TEST_ASSERT_FALSE(s.hasJob);
  b = onBoot(s, K.pk); TEST_ASSERT_EQUAL(N_NONE, b.note);
  TEST_ASSERT_TRUE(s.progressSeen.size() > 4);
}

// ------------------------------------------------------------------ refusals: nothing changes, the old launcher stays

void test_bad_download_leaves_old_launcher() {
  LauncherInfo li = infoFor(V2, "1.1.0");
  { Sim s = fresh(); LauncherInfo bad = li; bad.sha256 = shaHex(V1); s.run = P_FACTORY; MemSource src(V2);
    TEST_ASSERT_EQUAL(UE_SHA, stageLauncher(s, src, bad, K.pk)); TEST_ASSERT_FALSE(s.hasJob); TEST_ASSERT_FALSE(s.odOta0); }
  { Sim s = fresh(); LauncherInfo bad = infoFor(V2, "1.1.0", OTHER);   // signed with another key
    TEST_ASSERT_EQUAL(UE_SIG, stage(s, bad, V2)); TEST_ASSERT_FALSE(s.hasJob); TEST_ASSERT_FALSE(s.odOta0); }
  { Sim s = fresh(); auto t = V2; t[5000] ^= 1;                        // one flipped bit on the way
    TEST_ASSERT_EQUAL(UE_SHA, stage(s, li, t)); TEST_ASSERT_FALSE(s.hasJob); }
  { Sim s = fresh(); s.run = P_FACTORY; MemSource src(V2, 7000);       // Wi-Fi lost in the middle
    TEST_ASSERT_EQUAL(UE_NET, stageLauncher(s, src, li, K.pk)); TEST_ASSERT_FALSE(s.hasJob); TEST_ASSERT_FALSE(s.odOta0);
    BootNote n = N_NONE; TEST_ASSERT_TRUE(settle(s, &n)); TEST_ASSERT_EQUAL(N_NONE, n); TEST_ASSERT_TRUE(factoryIsImg(s, V1)); }
  { Sim s = fresh(); auto notImg = V2; notImg[0] = 0; LauncherInfo l2 = infoFor(notImg, "1.1.0");   // signed, but not an image
    TEST_ASSERT_EQUAL(UE_IMAGE, stage(s, l2, notImg)); TEST_ASSERT_FALSE(s.hasJob); TEST_ASSERT_FALSE(s.odOta0); }
}

// ------------------------------------------------------------------ an ordinary app is never taken for the copier

void test_app_in_ota0_is_never_the_copier() {
  LauncherInfo li = infoFor(V2, "1.1.0");
  // a COPY job is in NVS, but ota_0 holds an app (e.g. the job was left behind and an app was started): factory drops the job
  { Sim s = fresh(); TEST_ASSERT_EQUAL(UE_OK, stage(s, li, V2));
    s.odOta0 = false; memset(s.ota.data(), 0xFF, Sim::PART); memcpy(s.ota.data(), APP.data(), APP.size());
    s.run = P_FACTORY; Boot b = onBoot(s, K.pk);
    TEST_ASSERT_EQUAL(B_MENU, b.next); TEST_ASSERT_EQUAL(N_FAILED, b.note); TEST_ASSERT_FALSE(s.hasJob); TEST_ASSERT_FALSE(s.odOta0);
    TEST_ASSERT_TRUE(factoryIsImg(s, V1)); }
  // a launcher image in ota_0 without a job (signed as an app and started from the card): hands back to factory, copies nothing
  { Sim s = fresh(); memcpy(s.ota.data(), V2.data(), V2.size()); s.odOta0 = true; s.run = P_OTA0;
    Boot b = onBoot(s, K.pk); TEST_ASSERT_EQUAL(B_RESTART, b.next); TEST_ASSERT_FALSE(s.odOta0); TEST_ASSERT_TRUE(factoryIsImg(s, V1)); }
  // a job whose sha256 matches ota_0 but whose signature is from another key: not a copier
  { Sim s = fresh(); LauncherInfo bad = infoFor(V2, "1.1.0", OTHER); TEST_ASSERT_EQUAL(UE_OK, stage(s, li, V2));
    fromHex(bad.sig, s.job.sig, 64); s.run = P_OTA0;
    Boot b = onBoot(s, K.pk); TEST_ASSERT_EQUAL(B_RESTART, b.next); TEST_ASSERT_EQUAL(J_FAILED, s.job.state); TEST_ASSERT_TRUE(factoryIsImg(s, V1));
    BootNote n = N_NONE; TEST_ASSERT_TRUE(settle(s, &n)); TEST_ASSERT_EQUAL(N_FAILED, n); TEST_ASSERT_TRUE(factoryIsImg(s, V1)); }
  // a garbled job (bad magic) is dropped
  { Sim s = fresh(); s.hasJob = true; s.job.magic = 1; s.run = P_FACTORY; Boot b = onBoot(s, K.pk);
    TEST_ASSERT_EQUAL(B_MENU, b.next); TEST_ASSERT_FALSE(s.hasJob); }
}

// ------------------------------------------------------------------ power cuts

// cut after operation `c` (0 = before the first one) of the whole flow; then power on until the menu shows
static void runWithCuts(long c1, long c2, int& armedOps, bool& any) {
  Sim s = fresh(); LauncherInfo li = infoFor(V2, "1.1.0");
  s.budget = c1; bool cut = false; bool armed = false;
  try {
    UpdErr e = stage(s, li, V2);
    TEST_ASSERT_EQUAL(UE_OK, e);
    armed = true;
    BootNote n = N_NONE;
    for (int i = 0; i < 10; i++) { Outcome o = powerOn(s, &n); TEST_ASSERT_TRUE(o == O_MENU || o == O_RESTART); if (o == O_MENU) break; }
  } catch (PowerCut&) { cut = true; }
  any = cut;
  if (!cut) return;
  armed = armed || s.hasJob;
  s.budget = c2;    // the second cut (or none: -1) hits the recovery boots
  BootNote note = N_NONE;
  char msg[96]; snprintf(msg, sizeof msg, "cuts after op %ld and %ld", c1, c2);
  TEST_ASSERT_TRUE_MESSAGE(settle(s, &note), msg);                      // every boot was a launcher, the menu came up
  TEST_ASSERT_FALSE_MESSAGE(s.hasJob, msg);
  TEST_ASSERT_FALSE_MESSAGE(s.odOta0, msg);                             // next reset boots factory
  bool nw = factoryIsImg(s, V2), old = factoryIsImg(s, V1);
  TEST_ASSERT_TRUE_MESSAGE(nw || old, msg);                             // never a broken factory
  if (armed) { TEST_ASSERT_TRUE_MESSAGE(nw, msg); }                     // once the job is in NVS the update always completes
  if (!armed) { TEST_ASSERT_TRUE_MESSAGE(old, msg); TEST_ASSERT_EQUAL_MESSAGE(N_NONE, note, msg); }
  (void)armedOps;
}

void test_power_cut_after_every_operation() {
  int armedOps = 0, n = 0; bool any = true;
  for (long c = 0; any; c++) { runWithCuts(c, -1, armedOps, any); n++; }
  TEST_ASSERT_TRUE(n > 20);   // the flow has that many flash/NVS steps
  char m[48]; snprintf(m, sizeof m, "%d single cut points", n - 1); TEST_MESSAGE(m);
}

void test_two_power_cuts_in_a_row() {
  int armedOps = 0, pairs = 0; bool any = true;
  for (long c1 = 0; any; c1++) {
    bool a2 = true;
    runWithCuts(c1, -1, armedOps, any);
    if (!any) break;
    for (long c2 = 0; c2 < 40; c2++) { runWithCuts(c1, c2, armedOps, a2); pairs++; }
  }
  char m[48]; snprintf(m, sizeof m, "%d cut pairs", pairs); TEST_MESSAGE(m);
}

// half-written factory + blank otadata (e.g. otadata lost): the bootloader falls back to ota_0, the copier finishes
void test_half_written_factory_falls_back_to_ota0() {
  Sim s = fresh(); LauncherInfo li = infoFor(V2, "1.1.0");
  TEST_ASSERT_EQUAL(UE_OK, stage(s, li, V2));
  s.run = P_OTA0; TEST_ASSERT_EQUAL(B_COPY, onBoot(s, K.pk).next);
  s.failFactoryWrites = 2;   // the copy breaks after the erase
  TEST_ASSERT_EQUAL(C_FAILED, copyFactory(s));
  TEST_ASSERT_FALSE(s.imageValid(P_FACTORY));                  // first sector is written last: no magic, never bootable
  s.odOta0 = false;
  Part p; TEST_ASSERT_TRUE(s.pick(p)); TEST_ASSERT_EQUAL(P_OTA0, p);
  BootNote n = N_NONE; TEST_ASSERT_TRUE(settle(s, &n)); TEST_ASSERT_EQUAL(N_UPDATED, n); TEST_ASSERT_TRUE(factoryIsImg(s, V2));
}

// a new image that keeps failing before it copies anything: after kMaxTries boots the old, untouched factory takes over again
void test_copier_that_never_gets_going_gives_up() {
  Sim s = fresh(); LauncherInfo li = infoFor(V2, "1.1.0");
  TEST_ASSERT_EQUAL(UE_OK, stage(s, li, V2));
  for (int i = 0; i < kMaxTries; i++) { s.run = P_OTA0; TEST_ASSERT_EQUAL(B_COPY, onBoot(s, K.pk).next); /* crash: copyFactory never runs */ }
  s.run = P_OTA0; Boot b = onBoot(s, K.pk);
  TEST_ASSERT_EQUAL(B_RESTART, b.next); TEST_ASSERT_FALSE(s.odOta0); TEST_ASSERT_EQUAL(J_FAILED, s.job.state);
  BootNote n = N_NONE; TEST_ASSERT_TRUE(settle(s, &n)); TEST_ASSERT_EQUAL(N_FAILED, n); TEST_ASSERT_TRUE(factoryIsImg(s, V1));
}

// a copy that keeps failing AFTER factory was erased never gives up (giving up would leave no launcher): it retries every boot
void test_copier_never_gives_up_once_factory_is_erased() {
  Sim s = fresh(); LauncherInfo li = infoFor(V2, "1.1.0");
  TEST_ASSERT_EQUAL(UE_OK, stage(s, li, V2));
  for (int i = 0; i < 8; i++) {
    s.failFactoryWrites = 1; Outcome o = powerOn(s); TEST_ASSERT_EQUAL(O_RESTART, o);
    Part p; TEST_ASSERT_TRUE(s.pick(p)); TEST_ASSERT_EQUAL(P_OTA0, p); TEST_ASSERT_EQUAL('L', s.kindAt(p));
  }
  BootNote n = N_NONE; TEST_ASSERT_TRUE(settle(s, &n)); TEST_ASSERT_EQUAL(N_UPDATED, n); TEST_ASSERT_TRUE(factoryIsImg(s, V2));
}

// factory sees a COPY job (otadata write lost) more than kMaxResumes times: drops it, stays on the old launcher
void test_factory_resume_is_bounded() {
  Sim s = fresh(); LauncherInfo li = infoFor(V2, "1.1.0");
  TEST_ASSERT_EQUAL(UE_OK, stage(s, li, V2));
  for (int i = 0; i < kMaxResumes; i++) {
    s.odOta0 = false; s.run = P_FACTORY; Boot b = onBoot(s, K.pk); TEST_ASSERT_EQUAL(B_RESTART, b.next); TEST_ASSERT_TRUE(s.odOta0);
  }
  s.odOta0 = false; s.run = P_FACTORY; Boot b = onBoot(s, K.pk);
  TEST_ASSERT_EQUAL(B_MENU, b.next); TEST_ASSERT_EQUAL(N_FAILED, b.note); TEST_ASSERT_FALSE(s.hasJob); TEST_ASSERT_TRUE(factoryIsImg(s, V1));
}

void test_boot_check_decision() {
  LauncherInfo n; n.version = "1.2.0"; n.size = 1000; LauncherInfo same = n; same.version = "1.1.0"; LauncherInfo old = n; old.version = "1.0.0"; LauncherInfo bad = n; bad.version = "x";
  // no saved Wi-Fi, or a boot message on screen: the check does not even start
  TEST_ASSERT_EQUAL(BC_SKIP, bootCheckDecision(false, false, true, true, &n, "1.1.0"));
  TEST_ASSERT_EQUAL(BC_SKIP, bootCheckDecision(true, true, true, true, &n, "1.1.0"));
  // no network / catalog not loaded / no entry: silent normal start
  TEST_ASSERT_EQUAL(BC_NONE, bootCheckDecision(true, false, false, false, nullptr, "1.1.0"));
  TEST_ASSERT_EQUAL(BC_NONE, bootCheckDecision(true, false, true, false, nullptr, "1.1.0"));
  TEST_ASSERT_EQUAL(BC_NONE, bootCheckDecision(true, false, true, true, nullptr, "1.1.0"));
  // same, older or malformed version: nothing; strictly newer: offer
  TEST_ASSERT_EQUAL(BC_NONE, bootCheckDecision(true, false, true, true, &same, "1.1.0"));
  TEST_ASSERT_EQUAL(BC_NONE, bootCheckDecision(true, false, true, true, &old, "1.1.0"));
  TEST_ASSERT_EQUAL(BC_NONE, bootCheckDecision(true, false, true, true, &bad, "1.1.0"));
  TEST_ASSERT_EQUAL(BC_OFFER, bootCheckDecision(true, false, true, true, &n, "1.1.0"));
  TEST_ASSERT_EQUAL(BC_NONE, bootCheckDecision(true, false, true, true, &n, "1.2.0"));
  // the previous run crashed: never touch the network at power-on, even with Wi-Fi saved and an update waiting (no reboot loop)
  TEST_ASSERT_EQUAL(BC_SKIP, bootCheckDecision(true, false, true, true, &n, "1.1.0", true));
  TEST_ASSERT_EQUAL(BC_SKIP, bootCheckDecision(true, false, false, false, nullptr, "1.1.0", true));
  TEST_ASSERT_EQUAL(BC_OFFER, bootCheckDecision(true, false, true, true, &n, "1.1.0", false));
}
int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_offer_only_a_strictly_newer_launcher);
  RUN_TEST(test_catalog_launcher_entry);
  RUN_TEST(test_launcher_signature_has_its_own_domain);
  RUN_TEST(test_update_without_interruption);
  RUN_TEST(test_bad_download_leaves_old_launcher);
  RUN_TEST(test_app_in_ota0_is_never_the_copier);
  RUN_TEST(test_power_cut_after_every_operation);
  RUN_TEST(test_two_power_cuts_in_a_row);
  RUN_TEST(test_half_written_factory_falls_back_to_ota0);
  RUN_TEST(test_copier_that_never_gets_going_gives_up);
  RUN_TEST(test_copier_never_gives_up_once_factory_is_erased);
  RUN_TEST(test_factory_resume_is_bounded);
  RUN_TEST(test_boot_check_decision);
  return UNITY_END();
}
