// Cardputer ADV synthesizer: every letter is a note, 8 voices, chords, arpeggiator, drum machine, loop recorder,
// tilt vibrato/filter and the "repeat the melody" game. All logic is in engine.h / game.h / seq.h / dsp.h (host-tested).
#include <M5Cardputer.h>
#include <shared_volume.h>
#include <launcher_return.h>
#include <Preferences.h>
#include "draw.h"

using namespace sy;

#ifndef TILT_X_SIGN
#define TILT_X_SIGN 1
#endif
#ifndef TILT_Y_SIGN
#define TILT_Y_SIGN 1
#endif

static const uint8_t K_TAB = 0x2b, K_DEL = 0x2a, K_ENTER = 0x28, K_SHIFT = 0x81;
static const int SPK_CH = 0;

static Engine eng;
static M5Canvas cv(&M5Cardputer.Display);
static Preferences prefs;
static int16_t abuf[3][CHUNK];
static volatile float neutralX = 0, neutralY = 0;
static volatile bool zeroTilt = true;

// ---------- settings (NVS namespace "synth") ----------
static void loadPrefs() {
  prefs.begin("synth", false);
  eng.syn.volume = prefs.getUChar("vol", 55) / 100.0f;
  eng.syn.wave = prefs.getUChar("wave", 0) & 3;
  eng.clk.setBpm(prefs.getUShort("bpm", 100)); eng.clk.restart();
  uint8_t p[NTRACKS];
  if (prefs.getBytes("pat", p, sizeof p) == sizeof p) memcpy(eng.pat, p, sizeof p);
  eng.gm.best = prefs.getUChar("best", 0);
  eng.tiltOn = prefs.getBool("tilt", true);
  eng.dirty = 0;
}
static void savePrefs() {
  prefs.putUChar("vol", (uint8_t)(eng.syn.volume * 100 + 0.5f));
  prefs.putUChar("wave", (uint8_t)eng.syn.wave);
  prefs.putUShort("bpm", (uint16_t)(eng.clk.bpm + 0.5f));
  prefs.putBytes("pat", eng.pat, NTRACKS);
  prefs.putUChar("best", (uint8_t)eng.gm.best);
  prefs.putBool("tilt", eng.tiltOn);
}

// ---------- input: runs in the audio task so the keyboard is polled every millisecond ----------
static bool pd[256], cd[256];
static uint32_t holdAt[256], repAt[256];

static void control(uint8_t c, uint32_t now) {
  Engine& e = eng;
  if (c == '9' || (c == '`' && e.gameOn)) { if (e.gameOn) e.stopGame(); else e.startGame(micros() ^ esp_random()); return; }
  if (c == ';') { e.addVol(0.05f); return; }
  if (c == '.') { e.addVol(-0.05f); return; }
  if (e.gameOn) return;   // in the game only volume and exit work; letters play and answer
  if (e.edit && c >= '1' && c <= '8') { e.toggleStep(c - '1'); return; }
  switch (c) {
    case '1': case '2': case '3': case '4': e.setWave(c - '1'); break;
    case '5': e.cycleChord(); break;
    case '6': e.cycleArp(); break;
    case '7': case ' ': e.toggleDrums(); break;
    case '8': e.loopPress(); break;
    case '0': e.tiltOn = !e.tiltOn; e.dirty++; break;
    case '-': e.addBpm(-1); break;
    case '=': e.addBpm(1); break;
    case '[': e.addOct(-1); break;
    case ']': e.addOct(1); break;
    case ',': e.addTrans(-1); break;
    case '/': e.addTrans(1); break;
    case '`': e.releaseAll(); break;
    default:
      if (c == K_TAB) e.edit = !e.edit;
      else if (c == K_ENTER) e.nextTrack();
      else if (c == K_DEL) { if (e.edit) e.clearTrack(); else e.clearLoop(); }
      break;
  }
  (void)now;
}

static void pollKeys(uint32_t now) {
  auto& kb = M5Cardputer.Keyboard;
  memset(cd, 0, sizeof cd);
  for (auto& pos : kb.keyList()) cd[(uint8_t)kb.getKeyValue(pos).value_first] = true;
  bool sharp = cd[K_SHIFT];
  for (int c = 1; c < 256; c++) {
    if (cd[c] == pd[c]) {
      // auto-repeat for BPM and volume while held
      if (cd[c] && (c == '-' || c == '=' || c == ';' || c == '.') && now - holdAt[c] > 350 && now >= repAt[c]) { control((uint8_t)c, now); repAt[c] = now + 90; }
      continue;
    }
    bool letter = c >= 'a' && c <= 'z';
    if (cd[c]) {
      holdAt[c] = now; repAt[c] = 0;
      if (letter) eng.keyDown((char)c, sharp); else control((uint8_t)c, now);
    } else if (letter) eng.keyUp((char)c);
  }
  memcpy(pd, cd, sizeof pd);
}

static uint32_t imuAt = 0;
static float sx = 0, sy2 = 0;
static void pollTilt(uint32_t now) {
  if (now - imuAt < 20) return;
  imuAt = now;
  float ax = 0, ay = 0, az = 0;
  M5.Imu.getAccel(&ax, &ay, &az);
  if (zeroTilt || M5Cardputer.BtnA.wasPressed()) { neutralX = ax; neutralY = ay; zeroTilt = false; sx = sy2 = 0; }
  float x = TILT_X_SIGN * (ax - neutralX), y = TILT_Y_SIGN * (ay - neutralY);
  sx += 0.25f * (x - sx); sy2 += 0.25f * (y - sy2);
  eng.setTilt(sx, sy2);
}

static void audioTask(void*) {
  int bi = 0;
  for (;;) {
    uint32_t now = millis();
    vol::update();
    pollKeys(now);
    pollTilt(now);
    // keep at most two small chunks queued: that bounds the key-to-sound latency
    while (M5Cardputer.Speaker.isPlaying(SPK_CH) < 2) {
      eng.render(abuf[bi], CHUNK);
      M5Cardputer.Speaker.playRaw(abuf[bi], CHUNK, FS, false, 1, SPK_CH, false);
      bi = (bi + 1) % 3;
    }
    vTaskDelay(1);
  }
}

void setup() {
  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true);
  launcher::armReturn();   // under the launcher: next reset returns to it
  M5Cardputer.Display.setRotation(1);
  M5Cardputer.Display.setBrightness(110);
  setPalette([](int r, int g, int b) { return (uint16_t)M5Cardputer.Display.color565(r, g, b); });
  cv.createSprite(240, 135);

  loadPrefs();

  M5Cardputer.Speaker.end();
  auto sc = M5Cardputer.Speaker.config();
  sc.sample_rate = FS;
  sc.dma_buf_len = CHUNK;     // 2 ms per DMA buffer
  sc.dma_buf_count = 2;
  sc.task_priority = 4;       // above the engine task: audio is never starved
  M5Cardputer.Speaker.config(sc);
  M5Cardputer.Speaker.begin();
  vol::apply(255);

  xTaskCreatePinnedToCore(audioTask, "synth", 8192, nullptr, 3, nullptr, 0);
}

static uint32_t lastChange = 0, seenDirty = 0;
static int seenBest = -1;
static bool pending = false;
static void appLoop();
void loop() { appLoop(); launcher::poll(); vol::overlay(); }
static void appLoop() {
  uint32_t now = millis();
  View v; v.t = now;
  drawScreen(cv, eng, v);
  cv.pushSprite(0, 0);
  if (seenBest < 0) seenBest = eng.gm.best;
  // settings and the best level are written to NVS 1.5 s after the last change
  if (eng.dirty != seenDirty || eng.gm.best != seenBest) { seenDirty = eng.dirty; seenBest = eng.gm.best; lastChange = now; pending = true; }
  if (pending && now - lastChange > 1500) { savePrefs(); pending = false; }
  delay(12);
}
