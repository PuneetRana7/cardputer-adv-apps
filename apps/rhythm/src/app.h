// rhythm application: screens (title, play, pause, result, options), input handling, effects and drawing. Generic over
// gx::Gfx, so the same code runs on the device, in the host tests and in the screenshot tool. The note timeline is the
// AUDIO clock: main.cpp passes Input::audioT (seconds heard so far); nothing here counts frames.
#pragma once
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "logic.h"
#include "engine.h"
#include "text.h"

namespace rh {
using namespace gx;

constexpr double NO_AUDIO = -1000;   // Input::audioT while the engine has not started the track yet

struct Input {
  uint8_t lanes = 0;        // new presses this frame: bit 0..3 = A S D F
  double audioT = NO_AUDIO; // audio clock in seconds (already minus the output latency)
  bool ok = false;          // Enter, Space, BtnA
  bool up = false, down = false, left = false, right = false;   // ; . , /
  bool menu = false;        // Tab
  bool back = false;        // ` (Esc)
};

inline uint16_t mix(uint16_t a, uint16_t b, int k /*0..16 -> b*/) {
  int ar = (a >> 11) & 31, ag = (a >> 5) & 63, ab = a & 31, br = (b >> 11) & 31, bg = (b >> 5) & 63, bb = b & 31;
  return (uint16_t)(((ar + (br - ar) * k / 16) << 11) | ((ag + (bg - ag) * k / 16) << 5) | (ab + (bb - ab) * k / 16));
}

constexpr uint16_t LANE_COL[4] = {rgb(236, 72, 84), rgb(250, 208, 50), rgb(84, 214, 104), rgb(72, 200, 236)};
constexpr const char LANE_KEY[4] = {'A', 'S', 'D', 'F'};
constexpr int PX = 68, LW = 26, HIT_Y = 100, NOTE_W = 22;

// draws everything shifted by (ox, oy): a short screen shake on a miss
struct Shift : Gfx {
  Gfx& g; int ox, oy;
  Shift(Gfx& gg, int x, int y) : g(gg), ox(x), oy(y) {}
  void clear(uint16_t c) override { g.clear(c); }
  void fillRect(int x, int y, int w, int h, uint16_t c) override { g.fillRect(x + ox, y + oy, w, h, c); }
  void drawRect(int x, int y, int w, int h, uint16_t c) override { g.drawRect(x + ox, y + oy, w, h, c); }
  void line(int x0, int y0, int x1, int y1, uint16_t c) override { g.line(x0 + ox, y0 + oy, x1 + ox, y1 + oy, c); }
  void fillCircle(int x, int y, int r, uint16_t c) override { g.fillCircle(x + ox, y + oy, r, c); }
  void drawCircle(int x, int y, int r, uint16_t c) override { g.drawCircle(x + ox, y + oy, r, c); }
  void fillTri(int a, int b, int c, int d, int e, int f, uint16_t col) override { g.fillTri(a + ox, b + oy, c + ox, d + oy, e + ox, f + oy, col); }
  void text(int x, int y, int s, uint16_t fg, uint16_t bg, const char* t) override { g.text(x + ox, y + oy, s, fg, bg, t); }
};

struct App {
  enum Screen : uint8_t { TITLE, PLAY, PAUSE, RESULT, OPTIONS };
  Screen scr = TITLE;
  Settings set;
  uint32_t best[NSONGS] = {0, 0, 0};
  uint8_t bestRank[NSONGS] = {0, 0, 0};
  uint16_t plays = 0;
  Game game;
  int sel = 0, osel = 0;
  bool resetArmed = false, dirty = false;
  bool newBest = false;
  // commands for main.cpp (engine side)
  int cmdStart = -1; bool cmdStop = false; bool paused = false;
  uint8_t sfx = 0, sfxLane = 0; bool duck = false;
  // clocks
  uint32_t now = 0;            // millis, effects only
  double tAudio = 0;           // audio seconds shown on screen
  double tJudge = 0;           // audio seconds with the sync offset (what the windows are measured on)
  bool running = false;        // the engine has started this track
  // effects (millis)
  uint32_t pressMs[LANES] = {0, 0, 0, 0}; uint32_t hitMs[LANES] = {0, 0, 0, 0}; int8_t hitJ[LANES] = {0, 0, 0, 0};
  uint32_t popMs = 0; int8_t popJ = J_NONE; double popErr = 0;
  uint32_t comboMs = 0, shakeMs = 0;

  const char* T(const char* ru, const char* en) const { return set.lang == 0 ? ru : en; }

  void begin(const Saved* s) {
    if (s && valid(*s)) {
      set = s->set; plays = s->plays;
      for (int i = 0; i < NSONGS; i++) { best[i] = s->best[i]; bestRank[i] = s->rank[i]; }
    }
  }
  Saved pack() const {
    Saved s; s.set = set; s.plays = plays;
    for (int i = 0; i < NSONGS; i++) { s.best[i] = best[i]; s.rank[i] = bestRank[i]; }
    return s;
  }

  void say(uint8_t kind, int lane = 0) { sfx = kind; sfxLane = (uint8_t)lane; }

  void startSong(int i) {
    game.start(i);
    scr = PLAY; cmdStart = i; cmdStop = false; paused = false; running = false; newBest = false;
    popJ = J_NONE; popMs = 0; tAudio = tJudge = -1;
    memset(pressMs, 0, sizeof pressMs); memset(hitMs, 0, sizeof hitMs);
    say(SFX_UI);
  }
  void toTitle() { scr = TITLE; cmdStop = true; paused = false; say(SFX_UI); }

  void finish(bool ok) {
    scr = RESULT; cmdStop = true; paused = false;
    plays++;
    if (ok && !game.failed) {
      uint32_t sc = (uint32_t)game.score;
      if (sc > best[game.song]) { best[game.song] = sc; bestRank[game.song] = game.rank(); newBest = true; }
      say(SFX_OK);
    } else say(SFX_FAIL);
    dirty = true;
  }

  // ------------------------------------------------------------------ update
  void update(const Input& in, uint32_t nowMs) {
    now = nowMs;
    switch (scr) {
      case TITLE: title(in); break;
      case PLAY: play(in); break;
      case PAUSE: pauseScr(in); break;
      case RESULT:
        if (in.ok) startSong(game.song);
        else if (in.back || in.menu) toTitle();
        break;
      case OPTIONS: options(in); break;
    }
  }

  void title(const Input& in) {
    if (in.up && sel > 0) { sel--; say(SFX_UI); }
    if (in.down && sel < NSONGS - 1) { sel++; say(SFX_UI); }
    if (in.ok) startSong(sel);
    if (in.menu) { scr = OPTIONS; osel = 0; resetArmed = false; say(SFX_UI); }
  }

  void options(const Input& in) {
    if (in.up && osel > 0) { osel--; resetArmed = false; say(SFX_UI); }
    if (in.down && osel < 3) { osel++; resetArmed = false; say(SFX_UI); }
    int d = (in.right ? 1 : 0) - (in.left ? 1 : 0);
    if (osel == 0 && (d || in.ok)) { set.lang ^= 1; dirty = true; say(SFX_UI); }
    if (osel == 1 && (d || in.ok)) { set.sound ^= 1; dirty = true; say(SFX_UI); }
    if (osel == 2 && d) {
      int v = set.sync + d; if (v < -SYNC_MAX) v = -SYNC_MAX; if (v > SYNC_MAX) v = SYNC_MAX;
      set.sync = (int8_t)v; dirty = true; say(SFX_UI);
    }
    if (osel == 3 && in.ok) {
      if (!resetArmed) resetArmed = true;
      else { memset(best, 0, sizeof best); memset(bestRank, 0, sizeof bestRank); plays = 0; resetArmed = false; dirty = true; say(SFX_OK); }
    }
    if (in.back || in.menu) { scr = TITLE; resetArmed = false; say(SFX_UI); }
  }

  void pauseScr(const Input& in) {
    if (in.menu || in.ok) { scr = PLAY; paused = false; }
    else if (in.back) toTitle();
  }

  double syncSec() const { return set.sync * 0.005; }

  void play(const Input& in) {
    if (in.menu || in.back) { scr = PAUSE; paused = true; return; }
    if (in.audioT <= NO_AUDIO / 2) return;     // waiting for the engine to start the track
    running = true;
    tAudio = in.audioT;
    tJudge = in.audioT - syncSec();
    for (int l = 0; l < LANES; l++) if (in.lanes & (1 << l)) {
      pressMs[l] = now ? now : 1;
      int j = game.press(l, tJudge);
      if (j == J_NONE) { say(SFX_TAP, l); continue; }
      judged(j, l, game.lastErr);
      if (j == J_PERFECT) say(SFX_PERFECT, l); else if (j == J_GREAT) say(SFX_TAP, l);
    }
    int m = game.tick(tJudge);
    if (m > 0) { judged(J_MISS, game.lastLane, game.lastErr); }
    if (game.failed) { finish(false); return; }
    if (game.finished(tJudge)) finish(true);
  }

  void judged(int j, int lane, double err) {
    popMs = now ? now : 1; popJ = (int8_t)j; popErr = err;
    hitMs[lane] = popMs; hitJ[lane] = (int8_t)j;
    if (j == J_MISS) { say(SFX_MISS, lane); duck = true; shakeMs = popMs; }
    if (j != J_MISS && game.combo > 0 && game.combo % 10 == 0) comboMs = popMs;
  }

  // ------------------------------------------------------------------ drawing
  static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

  void drawNote(Gfx& g, int x, int y, uint16_t c) const {
    uint16_t hi = mix(c, kFG, 9), lo = mix(c, kBG, 8);
    g.fillRect(x + 1, y - 4, NOTE_W - 2, 9, c);
    g.fillRect(x, y - 3, NOTE_W, 7, c);
    g.hline(x + 1, y - 4, NOTE_W - 2, hi);
    g.hline(x, y - 3, 1, hi);
    g.hline(x + 1, y + 4, NOTE_W - 2, lo);
    g.fillRect(x + 4, y - 2, NOTE_W - 8, 1, hi);
    g.fillRect(x + NOTE_W / 2 - 2, y - 1, 4, 3, kFG);
  }

  void draw(Gfx& g0) {
    switch (scr) {
      case TITLE: drawTitle(g0); break;
      case OPTIONS: drawOptions(g0); break;
      case RESULT: drawResult(g0); break;
      default: drawPlay(g0); break;
    }
  }

  void drawHint(Gfx& g, const char* ru, const char* en) const {
    g.fillRect(0, 123, W, 12, kBG);
    g.hline(0, 123, W, kDK);
    ct(g, W / 2, 126, 1, kDIM, NOBG, T(ru, en));
  }

  void drawTitle(Gfx& g) const {
    g.clear(kBG);
    // falling blocks behind the logo
    for (int l = 0; l < 4; l++) {
      int x = l < 2 ? 3 + l * 26 : 189 + (l - 2) * 26;
      for (int k = 0; k < 2; k++) drawNote(g, x, (int)((now / 22 + l * 37 + k * 70) % 150) - 14, mix(LANE_COL[l], kBG, 9));
    }
    g.fillRect(58, 2, 124, 24, kBG);
    ct(g, W / 2, 4, 3, kFG, NOBG, T("РИТМ", "RHYTHM"));
    for (int l = 0; l < 4; l++) g.fillRect(W / 2 - 46 + l * 24, 28, 22, 2, LANE_COL[l]);
    for (int i = 0; i < NSONGS; i++) {
      int y = 36 + i * 28;
      bool s = i == sel;
      g.fillRect(24, y, 192, 25, s ? rgb(36, 36, 56) : rgb(14, 14, 18));
      g.drawRect(24, y, 192, 25, s ? LANE_COL[i] : kDK);
      if (s) g.fillRect(24, y, 3, 25, LANE_COL[i]);
      dt(g, 32, y + 3, 1, s ? kFG : kDIM, NOBG, SONGS[i].name);
      dt(g, 32, y + 14, 1, kDIM, NOBG, set.lang == 0 ? SONGS[i].subRu : SONGS[i].sub);
      char b[24];
      if (best[i]) {
        snprintf(b, sizeof b, "%u", (unsigned)best[i]);
        rt(g, 186, y + 3, 1, kYEL, NOBG, b);
        const char rk[] = "DCBAS";
        char r[2] = {rk[bestRank[i] > 4 ? 0 : bestRank[i]], 0};
        ct(g, 202, y + 6, 2, bestRank[i] == R_S ? kYEL : kFG, NOBG, r);
      } else rt(g, 206, y + 14, 1, kDK, NOBG, "--");
      for (int k = 0; k < 3; k++) g.fillRect(150 + k * 9, y + 17, 7, 4, k <= SONGS[i].level ? LANE_COL[i] : kDK);
    }
    drawHint(g, "; . выбор   Enter играть   Tab опции", "; . choose   Enter play   Tab options");
  }

  void drawOptions(Gfx& g) const {
    g.clear(kBG);
    ct(g, W / 2, 6, 2, kFG, NOBG, T("ОПЦИИ", "OPTIONS"));
    const char* names[4] = {T("Язык", "Language"), T("Звук", "Sound"), T("Синхронизация", "Sync offset"), T("Сбросить рекорды", "Reset records")};
    char v[4][24];
    snprintf(v[0], 24, "%s", set.lang == 0 ? "RU" : "EN");
    snprintf(v[1], 24, "%s", set.sound ? T("вкл", "on") : T("выкл", "off"));
    snprintf(v[2], 24, "%+d ms", set.sync * 5);
    snprintf(v[3], 24, "%s", resetArmed ? T("Enter ещё раз", "Enter again") : "Enter");
    for (int i = 0; i < 4; i++) {
      int y = 30 + i * 21;
      bool s = i == osel;
      g.fillRect(16, y, 208, 18, s ? rgb(36, 36, 56) : rgb(14, 14, 18));
      g.drawRect(16, y, 208, 18, s ? kYEL : kDK);
      dt(g, 24, y + 5, 1, s ? kFG : kDIM, NOBG, names[i]);
      rt(g, 216, y + 5, 1, i == 3 && resetArmed ? kRED : kYEL, NOBG, v[i]);
    }
    drawHint(g, "; . строка   , / менять   ` назад", "; . row   , / change   ` back");
  }

  void drawResult(Gfx& g) const {
    g.clear(kBG);
    const Song& sg = SONGS[game.song];
    bool ok = !game.failed;
    ct(g, W / 2, 4, 2, ok ? kGRN : kRED, NOBG, ok ? T("ПРОЙДЕНО", "CLEARED") : T("ПРОВАЛ", "FAILED"));
    ct(g, W / 2, 22, 1, kDIM, NOBG, sg.name);
    const char rk[] = "DCBAS";
    char r[2] = {rk[game.rank()], 0};
    uint16_t rc = game.rank() == R_S ? kYEL : game.rank() >= R_A ? kGRN : game.rank() >= R_C ? kFG : kRED;
    g.drawRect(18, 36, 62, 62, rc);
    g.drawRect(20, 38, 58, 58, kDK);
    ct(g, 49, 50, 5, rc, NOBG, r);
    char b[40];
    snprintf(b, sizeof b, "%d", game.score);
    dt(g, 94, 36, 1, kDIM, NOBG, T("Очки", "Score"));
    dt(g, 94, 46, 2, kYEL, NOBG, b);
    if (newBest) rt(g, 222, 36, 1, kYEL, NOBG, T("НОВЫЙ РЕКОРД", "NEW BEST"));
    snprintf(b, sizeof b, "%d%%", game.accuracy());
    dt(g, 94, 66, 1, kDIM, NOBG, T("Точность", "Accuracy")); rt(g, 222, 66, 1, kFG, NOBG, b);
    snprintf(b, sizeof b, "%d", game.maxCombo);
    dt(g, 94, 76, 1, kDIM, NOBG, T("Макс. комбо", "Max combo")); rt(g, 222, 76, 1, kFG, NOBG, b);
    snprintf(b, sizeof b, "%d", game.cnt[0]); dt(g, 94, 86, 1, kYEL, NOBG, "Perfect"); rt(g, 222, 86, 1, kFG, NOBG, b);
    snprintf(b, sizeof b, "%d", game.cnt[1]); dt(g, 94, 96, 1, kGRN, NOBG, "Great"); rt(g, 222, 96, 1, kFG, NOBG, b);
    snprintf(b, sizeof b, "%d", game.cnt[2]); dt(g, 94, 106, 1, kRED, NOBG, "Miss"); rt(g, 222, 106, 1, kFG, NOBG, b);
    drawHint(g, "Enter ещё раз   ` меню", "Enter retry   ` menu");
  }

  void drawPlay(Gfx& g0) const {
    const Song& sg = game.sg();
    double t = tAudio;
    double beat = 60.0 / sg.bpm;
    double ph = t > 0 ? fmod(t, beat) / beat : 0;
    int pulse = t > 0 ? clampi((int)((1.0 - ph * 3.0) * 10), 0, 10) : 0;
    bool shake = shakeMs && now - shakeMs < 140;
    Shift g(g0, shake ? ((now / 20) & 1 ? 1 : -1) : 0, 0);
    g0.clear(kBG);
    // field
    for (int l = 0; l < LANES; l++) {
      uint16_t bg = l & 1 ? rgb(16, 16, 24) : rgb(20, 20, 30);
      g.fillRect(PX + l * LW, 0, LW, 123, bg);
      if (pressMs[l] && now - pressMs[l] < 130) {       // lane glow while the key is down
        int k = 8 - (int)(now - pressMs[l]) / 18;
        for (int y = 0; y < 40; y += 2) g.fillRect(PX + l * LW, HIT_Y - y, LW, 2, mix(bg, LANE_COL[l], clampi(k * (40 - y) / 40, 0, 8)));
      }
    }
    // beat lines (bars brighter), moving with the audio clock
    if (t > -1) {
      long k0 = (long)floor(t / beat);
      for (long k = k0; k <= k0 + (long)(sg.travel / beat) + 1; k++) {
        double dtm = k * beat - t;
        int y = HIT_Y - (int)(dtm / sg.travel * (HIT_Y + 6));
        if (y < 0 || y > HIT_Y + 1) continue;
        g.hline(PX, y, LW * LANES, k % 4 == 0 ? rgb(60, 60, 84) : rgb(34, 34, 48));
      }
    }
    for (int l = 0; l <= LANES; l++) g.vline(PX + l * LW - (l == LANES ? 1 : 0), 0, 123, rgb(52, 52, 70));
    // field border flashes on the beat
    if (pulse > 0) { uint16_t c = mix(rgb(52, 52, 70), kFG, pulse); g.vline(PX - 1, 0, 123, c); g.vline(PX + LW * LANES, 0, 123, c); }
    // notes
    for (int i = 0; i < game.n; i++) {
      const Note& nt = game.notes[i];
      double dtm = nt.t - t;
      if (dtm > sg.travel + 0.1) break;
      int y = HIT_Y - (int)(dtm / sg.travel * (HIT_Y + 6));
      if (y > 130 || nt.state == J_PERFECT || nt.state == J_GREAT) continue;
      uint16_t c = nt.state == J_MISS ? mix(LANE_COL[nt.lane], kBG, 12) : LANE_COL[nt.lane];
      drawNote(g, PX + nt.lane * LW + (LW - NOTE_W) / 2, y, c);
    }
    // receptors
    for (int l = 0; l < LANES; l++) {
      int x = PX + l * LW + (LW - NOTE_W) / 2;
      bool down = pressMs[l] && now - pressMs[l] < 110;
      uint16_t c = LANE_COL[l];
      g.fillRect(x, HIT_Y - 4, NOTE_W, 9, down ? mix(c, kBG, 4) : rgb(10, 10, 14));
      g.drawRect(x, HIT_Y - 4, NOTE_W, 9, down ? kFG : mix(c, kBG, 5));
      if (hitMs[l] && now - hitMs[l] < 220 && hitJ[l] != J_MISS) {   // ring that grows after a hit
        int e = (int)(now - hitMs[l]) / 28;
        uint16_t rc = hitJ[l] == J_PERFECT ? kYEL : kGRN;
        g.drawRect(x - e, HIT_Y - 4 - e, NOTE_W + 2 * e, 9 + 2 * e, mix(rc, kBG, e * 2));
      }
      char k[2] = {LANE_KEY[l], 0};
      ct(g, PX + l * LW + LW / 2, HIT_Y + 8, 1, down ? kFG : mix(c, kBG, 6), NOBG, k);
    }
    // judgment popup
    if (popJ != J_NONE && now - popMs < 520) {
      int rise = (int)(now - popMs) / 70;
      const char* s = popJ == J_PERFECT ? "PERFECT" : popJ == J_GREAT ? "GREAT" : "MISS";
      uint16_t c = popJ == J_PERFECT ? kYEL : popJ == J_GREAT ? kGRN : kRED;
      int sz = popJ == J_MISS ? 2 : 1;
      if (popJ == J_PERFECT) sz = 1;
      ct(g, PX + LW * 2, 62 - rise, sz, c, NOBG, s);
      if (popJ == J_GREAT) ct(g, PX + LW * 2, 72 - rise, 1, kDIM, NOBG, popErr < 0 ? T("рано", "early") : T("поздно", "late"));
    }
    // left panel: song, score, combo, equalizer
    char b[24];
    dt(g, 3, 3, 1, kDIM, NOBG, sg.name);
    dt(g, 3, 14, 1, kDIM, NOBG, T("ОЧКИ", "SCORE"));
    snprintf(b, sizeof b, "%d", game.score);
    dt(g, 3, 23, 1, kYEL, NOBG, b);
    if (game.combo >= 2) {
      uint16_t cc = comboMs && now - comboMs < 300 ? kFG : (game.combo >= 30 ? kYEL : game.combo >= 10 ? kGRN : kCYN);
      dt(g, 3, 40, 1, kDIM, NOBG, T("КОМБО", "COMBO"));
      snprintf(b, sizeof b, "%d", game.combo);
      int sz = game.combo >= 100 ? 2 : 3;
      dt(g, 3, 50, sz, cc, NOBG, b);
    }
    int mx = multX10(game.combo);
    snprintf(b, sizeof b, "x%d.%d", mx / 10, mx % 10);
    dt(g, 3, 78, 1, kDIM, NOBG, b);
    for (int i = 0; i < 8; i++) {   // equalizer on the beat
      double e = 0.5 + 0.5 * sin(t * (2.3 + i * 0.9) + i * 1.7);
      int h = 2 + (int)(e * (6 + pulse * 1.2));
      if (t < 0) h = 2;
      uint16_t c = mix(LANE_COL[i & 3], kBG, 6);
      g.fillRect(3 + i * 7, 112 - h, 5, h, c);
    }
    // right panel: health, counts
    int hp = game.health;
    dt(g, 180, 3, 1, kDIM, NOBG, "HP");
    for (int i = 0; i < 10; i++) {
      bool on = hp > i * 10;
      uint16_t c = hp > 50 ? kGRN : hp > 25 ? kYEL : kRED;
      g.fillRect(180, 96 - i * 9, 14, 7, on ? c : rgb(24, 24, 30));
      if (on) g.hline(180, 96 - i * 9, 14, mix(c, kFG, 8));
    }
    snprintf(b, sizeof b, "%d", game.cnt[0]); dt(g, 202, 14, 1, kYEL, NOBG, "P"); dt(g, 212, 14, 1, kFG, NOBG, b);
    snprintf(b, sizeof b, "%d", game.cnt[1]); dt(g, 202, 26, 1, kGRN, NOBG, "G"); dt(g, 212, 26, 1, kFG, NOBG, b);
    snprintf(b, sizeof b, "%d", game.cnt[2]); dt(g, 202, 38, 1, kRED, NOBG, "M"); dt(g, 212, 38, 1, kFG, NOBG, b);
    // progress along the top
    double total = game.endTime();
    int pw = t > 0 ? clampi((int)(t / total * (LW * LANES)), 0, LW * LANES) : 0;
    g.fillRect(PX, 0, pw, 2, kFG);
    // count-in
    if (running && t >= 0 && t < 16 * stepSec(sg) - 0.02) {
      int n = clampi((int)(t / (beat)), 0, 3);
      char c[2] = {(char)('1' + n), 0};
      ct(g, PX + LW * 2, 40, 4, mix(kFG, kBG, 3), NOBG, c);
      ct(g, PX + LW * 2, 76, 1, kDIM, NOBG, T("приготовься", "get ready"));
    }
    if (!running) ct(g, PX + LW * 2, 50, 1, kDIM, NOBG, "...");
    drawHint(g0, "A S D F удар   Tab пауза", "A S D F hit   Tab pause");
    if (scr == PAUSE) {
      g0.fillRect(50, 36, 140, 52, rgb(10, 10, 20));
      g0.drawRect(50, 36, 140, 52, kFG);
      ct(g0, W / 2, 42, 2, kFG, NOBG, T("ПАУЗА", "PAUSED"));
      ct(g0, W / 2, 64, 1, kDIM, NOBG, T("Tab - играть", "Tab - resume"));
      ct(g0, W / 2, 75, 1, kDIM, NOBG, T("` - в меню", "` - menu"));
    }
  }
};

}  // namespace rh
