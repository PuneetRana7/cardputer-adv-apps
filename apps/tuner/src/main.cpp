// Cardputer tuner + metronome. Pitch: YIN (lib/tunerdsp). Display: mono + one orange accent, inverse plates.
#include <M5Cardputer.h>
#include <shared_volume.h>
#include <launcher_return.h>
#include <shared_settings.h>
#include <Preferences.h>
#include "tuner_dsp.h"
using namespace tdsp;

static const int FS = 16000, CH = 512, NB = 4, WIN = 1536;
static int16_t mb[NB][CH];
static int mi = 0, submitted = 0;
static float win[WIN];
static int winFill = 0;
static int chunkCount = 0;

enum Mode { TUNE, METRO, EDIT };
static Mode mode = TUNE;

// settings (NVS)
static Preferences prefs;
static float a4 = 440; static int tunIdx = 0; static float gate = 0.006f;
static String custom[4];
static int nCustom = 0;

static Metro metro; static TapTempo tapper;
static String numBuf, editBuf;
static unsigned long flashBeat = 0; static int lastBeat = -1;
static unsigned long lastDraw = 0;

// tuner state
static float curFreq = 0, curConf = 0; static unsigned long lastGood = 0;
static float shownCents = 0; static Reading rd = {0, 0, 0, 0};
static bool hold = false, haveRd = false;
static float lastRms = 0;

static uint16_t BG, FG, OR, DIM;

static int tuningCount() { return N_BUILTIN + nCustom; }
static void tuningGet(int i, char* name, size_t nn, int* midi, int* n) {
  if (i < N_BUILTIN) { snprintf(name, nn, "%s", BUILTIN[i].name); *n = BUILTIN[i].n; for (int k = 0; k < *n; k++) midi[k] = BUILTIN[i].midi[k]; }
  else { snprintf(name, nn, "CUSTOM %d", i - N_BUILTIN + 1); *n = parseTuning(custom[i - N_BUILTIN].c_str(), midi); }
}

static void loadPrefs() {
  prefs.begin("tuner", false);
  a4 = prefs.getFloat("a4", 440); if (a4 < 432 || a4 > 446) a4 = 440;
  gate = prefs.getFloat("gate", 0.006f);
  metro.setBpm(prefs.getFloat("bpm", 120)); metro.beats = prefs.getInt("beats", 4);
  nCustom = 0;
  for (int i = 0; i < 4; i++) {
    String s = prefs.getString(("c" + String(i)).c_str(), "");
    int m[8]; if (s.length() && parseTuning(s.c_str(), m)) custom[nCustom++] = s;
  }
  tunIdx = prefs.getInt("tun", 0); if (tunIdx >= tuningCount()) tunIdx = 0;
}
static void saveCustoms() {
  for (int i = 0; i < 4; i++) prefs.putString(("c" + String(i)).c_str(), i < nCustom ? custom[i] : String(""));
  prefs.putInt("tun", tunIdx);
}

// ---------- microphone ----------
static void micOn() { M5Cardputer.Speaker.end(); settings::applyMic(); M5Cardputer.Mic.begin(); submitted = 0; mi = 0; }   // gain: launcher Settings
static void micOff() { M5Cardputer.Mic.end(); M5Cardputer.Speaker.begin(); vol::apply(200); }

static void analyse() {
  if (hold) return;
  lastRms = rms(win, WIN);
  if (lastRms < gate) return;
  Pitch p = yin(win, WIN, FS, 70, 1000);
  if (!p.ok || p.conf < 0.85f) return;
  curFreq = p.freq; curConf = p.conf; lastGood = millis();
  char nm[16]; int midi[8], n;
  tuningGet(tunIdx, nm, sizeof nm, midi, &n);
  rd = n > 0 ? nearestString(curFreq, midi, n, a4) : nearestNote(curFreq, a4);
  // light smoothing of the readout
  shownCents = haveRd ? 0.5f * shownCents + 0.5f * rd.cents : rd.cents;
  haveRd = true;
}

static void consume(const int16_t* s) {
  memmove(win, win + CH, (WIN - CH) * sizeof(float));
  for (int i = 0; i < CH; i++) win[WIN - CH + i] = s[i] / 32768.0f;
  winFill += CH;
  if (winFill >= WIN && (++chunkCount % 2) == 0) analyse();
}

static void micPump() {
  if (mode == METRO || !M5Cardputer.Mic.isEnabled()) return;
  if (M5Cardputer.Mic.record(mb[mi], CH, FS)) {
    if (submitted >= 2) consume(mb[(mi + NB - 2) % NB]);
    mi = (mi + 1) % NB; submitted++;
  }
}

// ---------- drawing helpers ----------
static void bar(const char* l, const char* r) {
  auto& d = M5Cardputer.Display;
  d.fillRect(0, 0, 240, 20, FG); d.setTextSize(2); d.setTextColor(BG, FG);
  d.setCursor(4, 3); d.print(l);
  if (r) { d.setCursor(236 - 12 * strlen(r), 3); d.print(r); }
}
static void centered(const char* s, int sz, uint16_t fg, int y, int x0 = 0, int w = 240) {
  auto& d = M5Cardputer.Display; d.setTextSize(sz); d.setTextColor(fg, BG);
  d.setCursor(x0 + (w - (int)strlen(s) * 6 * sz) / 2, y); d.print(s);
}

static void drawTune() {
  auto& d = M5Cardputer.Display;
  d.fillScreen(BG);
  char nm[16]; int midi[8], n; tuningGet(tunIdx, nm, sizeof nm, midi, &n);
  bar(hold ? "HOLD" : "TUNER", nm);
  bool live = haveRd && millis() - lastGood < 700;
  if (!live) {
    centered("--", 6, DIM, 30, 0, 150);
    centered("PLAY A STRING", 2, FG, 92);
  } else {
    char nn[8]; noteName(rd.midi, nn);
    bool inTune = fabsf(rd.cents) <= 3.0f;
    centered(nn, 6, inTune ? OR : FG, 24, 0, 150);
    if (rd.idx >= 0) {  // string plate (string 6 = lowest, like on a guitar)
      char s[8]; snprintf(s, sizeof s, "STR %d", n - rd.idx);
      d.fillRect(150, 26, 86, 24, FG); d.setTextSize(2); d.setTextColor(BG, FG); d.setCursor(150 + (86 - 12 * (int)strlen(s)) / 2, 30); d.print(s);
    }
    char f[16]; snprintf(f, sizeof f, "%.1fHZ", curFreq);
    centered(f, 2, DIM, 60, 150, 90);
    // cents scale
    int cy = 98;
    d.drawFastHLine(20, cy + 10, 200, FG);
    for (int c = -50; c <= 50; c += 10) d.drawFastVLine(120 + c * 2, cy + (c == 0 ? 0 : 5), c == 0 ? 22 : 12, c == 0 ? OR : FG);
    float cc = shownCents; if (cc > 50) cc = 50; if (cc < -50) cc = -50;
    int x = 120 + (int)(cc * 2);
    d.fillRect(x - 4, cy - 2, 9, 26, inTune ? OR : FG);
    char ct[12]; snprintf(ct, sizeof ct, "%+.0f", shownCents);
    centered(inTune ? "IN TUNE" : ct, 2, inTune ? OR : FG, 76, 0, 150);
  }
  d.setTextSize(1); d.setTextColor(DIM, BG);
  char foot[40]; snprintf(foot, sizeof foot, "A4 %.0f  ,/ TUNING ;. A4 N NEW TAB MET", a4);
  d.setCursor(4, 125); d.print(foot);
}

static void drawMetro() {
  auto& d = M5Cardputer.Display;
  d.fillScreen(BG);
  bar("METRONOME", metro.running ? "RUN" : "STOP");
  char b[12];
  if (numBuf.length()) snprintf(b, sizeof b, "%s_", numBuf.c_str()); else snprintf(b, sizeof b, "%.0f", metro.bpm);
  centered(b, 7, numBuf.length() ? OR : FG, 28);
  centered("BPM", 2, DIM, 84);
  int n = metro.beats, w = 24, gap = 8, tot = n * w + (n - 1) * gap, x0 = (240 - tot) / 2;
  int cur = (metro.beat + n - 1) % n;
  bool lit = metro.running && millis() - flashBeat < 120;
  for (int i = 0; i < n; i++) {
    uint16_t c = (i == 0) ? OR : FG;
    if (lit && i == cur) d.fillRect(x0 + i * (w + gap), 102, w, 12, c);
    else d.drawRect(x0 + i * (w + gap), 102, w, 12, c);
  }
  d.setTextSize(1); d.setTextColor(DIM, BG);
  d.setCursor(4, 125); d.print("SPC RUN  A TAP  ,/ 1  ;. 10  B BEATS");
}

static void drawEdit() {
  auto& d = M5Cardputer.Display;
  d.fillScreen(BG);
  bar("NEW TUNING", nullptr);
  centered("LOW TO HIGH, E.G.", 2, DIM, 30);
  centered("D2 A2 D3 G3 A3 D4", 2, FG, 50);
  d.fillRect(8, 80, 224, 26, FG);
  d.setTextSize(2); d.setTextColor(BG, FG);
  String t = editBuf; if (t.length() > 17) t = t.substring(t.length() - 17);
  d.setCursor(12, 86); d.print(t); d.print("_");
  d.setTextSize(1); d.setTextColor(DIM, BG);
  d.setCursor(4, 125); d.print("ENTER SAVE  DEL ERASE  ` CANCEL");
}

static void setMode(Mode m) {
  if (m == mode) return;
  if (m == METRO) micOff(); else if (mode == METRO) micOn();
  mode = m; numBuf = ""; haveRd = false;
}

static void click(int beat) {
  M5Cardputer.Speaker.tone(beat == 0 ? 1800 : 1000, beat == 0 ? 45 : 30);
  flashBeat = millis(); lastBeat = beat;
}

static void saveMetro() { prefs.putFloat("bpm", metro.bpm); prefs.putInt("beats", metro.beats); }

static void onKey(char c, bool enter, bool del, bool tab) {
  if (mode == EDIT) {
    if (enter) {
      int m[8];
      if (parseTuning(editBuf.c_str(), m) >= 1) {
        if (nCustom < 4) nCustom++;
        custom[nCustom - 1] = editBuf; tunIdx = N_BUILTIN + nCustom - 1; saveCustoms();
        setMode(TUNE);
      }
    } else if (del) { if (editBuf.length()) editBuf.remove(editBuf.length() - 1); }
    else if (c == '`') setMode(TUNE);
    else if (c && editBuf.length() < 40) editBuf += c;
    return;
  }
  if (tab) { setMode(mode == TUNE ? METRO : TUNE); return; }
  if (mode == TUNE) {
    if (c == ',') { tunIdx = (tunIdx + tuningCount() - 1) % tuningCount(); haveRd = false; prefs.putInt("tun", tunIdx); }
    else if (c == '/') { tunIdx = (tunIdx + 1) % tuningCount(); haveRd = false; prefs.putInt("tun", tunIdx); }
    else if (c == ';') { if (a4 < 446) a4 += 1; prefs.putFloat("a4", a4); haveRd = false; }
    else if (c == '.') { if (a4 > 432) a4 -= 1; prefs.putFloat("a4", a4); haveRd = false; }
    else if (c == '[') { gate *= 0.8f; prefs.putFloat("gate", gate); }
    else if (c == ']') { gate *= 1.25f; prefs.putFloat("gate", gate); }
    else if (c == 'n') { editBuf = ""; mode = EDIT; }
    else if (c == 'x' && tunIdx >= N_BUILTIN) {
      for (int i = tunIdx - N_BUILTIN; i < nCustom - 1; i++) custom[i] = custom[i + 1];
      nCustom--; tunIdx = 0; saveCustoms(); haveRd = false;
    }
  } else {  // METRO
    if (c >= '0' && c <= '9') { if (numBuf.length() < 3) numBuf += c; }
    else if (enter) { if (numBuf.length()) { metro.setBpm(numBuf.toInt()); numBuf = ""; saveMetro(); } }
    else if (del) { if (numBuf.length()) numBuf.remove(numBuf.length() - 1); }
    else if (c == ',') { metro.setBpm(metro.bpm - 1); saveMetro(); }
    else if (c == '/') { metro.setBpm(metro.bpm + 1); saveMetro(); }
    else if (c == ';') { metro.setBpm(metro.bpm + 10); saveMetro(); }
    else if (c == '.') { metro.setBpm(metro.bpm - 10); saveMetro(); }
    else if (c == 'b') { metro.beats = metro.beats >= 8 ? 1 : metro.beats + 1; metro.beat = 0; saveMetro(); }
    else if (c == ' ') { if (metro.running) metro.stop(); else metro.start(millis()); }
  }
}

void setup() {
  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true);
  launcher::armReturn();   // under the launcher: next reset returns to it
  M5Cardputer.Display.setRotation(1);
  auto& d = M5Cardputer.Display;
  BG = BLACK; FG = d.color565(238, 234, 226); OR = d.color565(255, 140, 0); DIM = d.color565(120, 120, 116);
  loadPrefs();
  vol::apply(200);
  micOn();
}

static void appLoop();
void loop() { appLoop(); launcher::poll(); vol::overlay(); }
static void appLoop() {
  vol::update();
  micPump();
  if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
    auto st = M5Cardputer.Keyboard.keysState();
    if (st.word.empty()) onKey(0, st.enter, st.del, st.tab);
    for (char c : st.word) onKey(c, st.enter, st.del, st.tab);
  }
  if (M5Cardputer.BtnA.wasPressed()) {
    if (mode == TUNE) hold = !hold;
    else if (mode == METRO) {
      float b = tapper.tap(millis());
      if (b > 0) { metro.setBpm(b); saveMetro(); if (!metro.running) metro.start(millis()); }
    }
  }
  if (mode == METRO) { int b = metro.poll(millis()); if (b >= 0) click(b); }
  if (vol::expired() || millis() - lastDraw > (mode == METRO ? 40 : 70)) {
    lastDraw = millis();
    if (mode == TUNE) drawTune(); else if (mode == METRO) drawMetro(); else drawEdit();
  }
}
