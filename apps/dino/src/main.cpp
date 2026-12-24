// dino: endless runner for the M5Cardputer ADV. Logic is in dino_logic.h (host-testable).
#include <M5Cardputer.h>
#include <shared_volume.h>
#include <launcher_return.h>
#include <Preferences.h>
#include <NimBLEDevice.h>
#include "dino_logic.h"

using namespace dino;

// Which accelerometer axis is "pitch forward" depends on the board revision; flip with -DTILT_SIGN=-1.
#ifndef TILT_SIGN
#define TILT_SIGN 1
#endif

#define SVC_UUID "7a3c0b10-2f5e-4c0b-9d6a-1b8e5f3a9c01"
#define TX_UUID  "7a3c0b11-2f5e-4c0b-9d6a-1b8e5f3a9c01"

static M5Canvas cv(&M5Cardputer.Display);
static Preferences prefs;
static Game game;
static uint32_t hiScore = 0;
enum Mode { TITLE, PLAY, OVER } mode = TITLE;
static unsigned long lastMs = 0, overAt = 0;
static bool newRecord = false;
static bool sound = true;
static bool bleOn = false;
static NimBLECharacteristic* txChar = nullptr;
static bool prevJumpKey = false;
static float tiltBase = 0;   // neutral pitch (g), captured at game start: any way of holding the board is 'no duck'

static uint16_t BG, FG, OR, DIM;

static void beep(int hz, int ms) { if (sound) M5Cardputer.Speaker.tone(hz, ms); }

static void bleInit() {
  NimBLEDevice::init("cardputer-dino");
  NimBLEServer* s = NimBLEDevice::createServer();
  NimBLEService* svc = s->createService(SVC_UUID);
  txChar = svc->createCharacteristic(TX_UUID, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);
  svc->start();
  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  adv->addServiceUUID(SVC_UUID);
  adv->start();
}

// Print the score line on serial; also notify over BLE when enabled.
static void publishScore(uint32_t score) {
  char buf[48];
  scoreJson(buf, sizeof buf, score);
  Serial.println(buf);
  if (bleOn && txChar) { txChar->setValue((uint8_t*)buf, strlen(buf)); txChar->notify(); }
}

static void drawDino(int x, int y, bool ducking, bool run, bool dead) {
  // y = top of the sprite box
  if (ducking) {
    cv.fillRect(x, y + 3, 20, 9, OR);          // body
    cv.fillRect(x + 14, y, 10, 7, OR);         // head
    cv.fillRect(x + 20, y + 2, 2, 2, dead ? FG : BG);  // eye
    cv.fillRect(x + 3, y + 12 - 1, 3, 1, OR);
    if (run) cv.fillRect(x + 4, y + 11, 3, 2, OR); else cv.fillRect(x + 11, y + 11, 3, 2, OR);
  } else {
    cv.fillRect(x + 8, y, 10, 8, OR);          // head
    cv.fillRect(x + 14, y + 2, 2, 2, dead ? FG : BG);  // eye
    cv.fillRect(x + 12, y + 8, 2, 2, OR);      // neck
    cv.fillRect(x + 2, y + 9, 12, 8, OR);      // body
    cv.fillRect(x, y + 11, 3, 3, OR);          // tail
    cv.fillRect(x + 13, y + 11, 3, 2, OR);     // arm
    if (run) { cv.fillRect(x + 4, y + 17, 3, 5, OR); cv.fillRect(x + 10, y + 17, 3, 2, OR); }
    else     { cv.fillRect(x + 10, y + 17, 3, 5, OR); cv.fillRect(x + 4, y + 17, 3, 2, OR); }
  }
}

static void drawObstacle(const Obstacle& o, float t) {
  int x = (int)o.x;
  if (o.type == CACTUS_S || o.type == CACTUS_L) {
    int cx = x + o.w / 2 - 1;
    cv.fillRect(cx, o.y, 3, o.h, FG);
    cv.fillRect(x, o.y + o.h / 3, 3, 2, FG);
    cv.fillRect(x, o.y + o.h / 3 - 4, 2, 6, FG);
    cv.fillRect(x + o.w - 3, o.y + o.h / 2, 3, 2, FG);
    cv.fillRect(x + o.w - 2, o.y + o.h / 2 - 5, 2, 7, FG);
  } else {
    bool up = ((int)(t * 8)) & 1;
    cv.fillRect(x + 4, o.y + 5, 14, 5, FG);    // body
    cv.fillRect(x, o.y + 6, 5, 3, FG);         // beak
    if (up) cv.fillRect(x + 8, o.y, 7, 5, FG); else cv.fillRect(x + 8, o.y + 10, 7, 4, FG);
  }
}

static void drawScene(bool run) {
  cv.fillSprite(BG);
  // HUD: inverse plate with score, hi
  cv.fillRect(0, 0, W, 14, FG);
  cv.setTextColor(BG, FG);
  cv.setTextSize(1);
  cv.setCursor(4, 3);  cv.printf("SCORE %05u", (unsigned)game.score);
  cv.setCursor(150, 3); cv.printf("HI %05u", (unsigned)hiScore);
  // ground
  cv.drawFastHLine(0, GROUND, W, FG);
  int off = (int)game.dist % 24;
  for (int x = -off; x < W; x += 24) cv.fillRect(x + 6, GROUND + 4, 6, 1, DIM);
  for (auto& o : game.obs) if (o.active) drawObstacle(o, game.animT);
  int h = game.ducking ? DUCK_H : STAND_H;
  bool step = ((int)(game.animT * 10)) & 1;
  drawDino(DINO_X, GROUND - (int)game.dy - h, game.ducking, step && game.onGround(), !game.alive);
}

static void centerText(const char* s, int y, int size, uint16_t fg, uint16_t bg) {
  cv.setTextSize(size); cv.setTextColor(fg, bg);
  int w = cv.textWidth(s);
  cv.setCursor((W - w) / 2, y); cv.print(s);
}

static void plate(const char* s, int y, int size) {
  cv.setTextSize(size);
  int w = cv.textWidth(s) + 12, h = 8 * size + 8;
  cv.fillRect((W - w) / 2, y, w, h, FG);
  cv.setTextColor(BG, FG);
  cv.setCursor((W - cv.textWidth(s)) / 2, y + 4); cv.print(s);
}

static void startGame() {
  { float ax = 0, ay = 0, az = 0; M5.Imu.getAccel(&ax, &ay, &az); tiltBase = TILT_SIGN * ay; }
  game.reset(micros() ^ (uint32_t)esp_random());
  newRecord = false;
  mode = PLAY;
  beep(880, 60);
}

void setup() {
  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true);
  launcher::armReturn();   // under the launcher: next reset returns to it
  M5Cardputer.Display.setRotation(1);
  vol::apply(120);
  Serial.begin(115200);
  BG = TFT_BLACK;
  FG = M5Cardputer.Display.color565(238, 234, 226);
  OR = M5Cardputer.Display.color565(255, 140, 0);
  DIM = M5Cardputer.Display.color565(110, 110, 106);
  cv.setColorDepth(16);
  cv.createSprite(W, H);
  prefs.begin("dino", false);
  hiScore = prefs.getUInt("hi", 0);
  sound = prefs.getBool("snd", true);
  bleOn = prefs.getBool("ble", false);
  if (bleOn) bleInit();
  game.reset(1);
  lastMs = millis();
}

static void appLoop();
void loop() { appLoop(); launcher::poll(); vol::overlay(); }
static void appLoop() {
  vol::update();
  unsigned long now = millis();
  float dt = (now - lastMs) / 1000.f;
  lastMs = now;

  bool jumpKey = M5Cardputer.BtnA.isPressed() || M5Cardputer.Keyboard.isKeyPressed(' ');
  bool jumpEdge = jumpKey && !prevJumpKey;
  prevJumpKey = jumpKey;

  // settings keys (title/over screens): 'm' mute, 'b' BLE
  if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed() && mode != PLAY) {
    for (char c : M5Cardputer.Keyboard.keysState().word) {
      if (c == 'm') { sound = !sound; prefs.putBool("snd", sound); beep(660, 40); }
      if (c == 'b') {
        bleOn = !bleOn; prefs.putBool("ble", bleOn);
        if (bleOn) { if (!txChar) bleInit(); else NimBLEDevice::getAdvertising()->start(); }
        else NimBLEDevice::getAdvertising()->stop();
      }
    }
  }

  if (mode == TITLE) {
    cv.fillSprite(BG);
    cv.fillRect(0, 0, W, 14, FG);
    cv.setTextSize(1); cv.setTextColor(BG, FG); cv.setCursor(4, 3); cv.print("DINO");
    cv.setCursor(150, 3); cv.printf("HI %05u", (unsigned)hiScore);
    cv.drawFastHLine(0, GROUND, W, FG);
    drawDino(DINO_X, GROUND - STAND_H, false, false, false);
    plate("DINO RUN", 30, 3);
    centerText("BtnA / SPACE: jump", 70, 1, FG, BG);
    centerText("TILT / '.' / 's': duck", 82, 1, FG, BG);
    char st[40]; snprintf(st, sizeof st, "m:sound %s  b:ble %s", sound ? "on" : "off", bleOn ? "on" : "off");
    centerText(st, 122, 1, DIM, BG);
    if (jumpEdge) startGame();
  } else if (mode == PLAY) {
    float ax = 0, ay = 0, az = 0;
    M5.Imu.getAccel(&ax, &ay, &az);
    static bool tiltDucking = false;
    tiltDucking = tiltDuck(tiltDucking, TILT_SIGN * ay - tiltBase);
    bool keyDuck = M5Cardputer.Keyboard.isKeyPressed('.') || M5Cardputer.Keyboard.isKeyPressed('s');
    Input in; in.jump = jumpEdge; in.duck = tiltDucking || keyDuck;
    if (jumpEdge && game.onGround()) beep(1200, 30);
    bool alive = game.step(dt, in);
    drawScene(true);
    static uint32_t lastMilestone = 0;
    if (game.score / 100 != lastMilestone) { lastMilestone = game.score / 100; if (lastMilestone) beep(1500, 50); }
    if (!alive) {
      mode = OVER; overAt = now;
      if (game.score > hiScore) { hiScore = game.score; newRecord = true; prefs.putUInt("hi", hiScore); }
      publishScore(game.score);
      beep(200, 250);
    }
  } else {
    drawScene(false);
    plate("GAME OVER", 34, 2);
    char s[40];
    snprintf(s, sizeof s, newRecord ? "NEW RECORD %u" : "score %u", (unsigned)game.score);
    centerText(s, 66, 1, newRecord ? OR : FG, BG);
    centerText("BtnA / SPACE: again", 82, 1, FG, BG);
    if (jumpEdge && now - overAt > 500) startGame();
  }
  cv.pushSprite(0, 0);
  delay(1);
}
