/*
 * =====================================================================
 *  POKER DEALER BUTTON - JC3636K518C (Guition / AliExpress Red Knob)
 * =====================================================================
 *  Hardware: ESP32-S3R8 | 1.85" 360x360 QSPI Round Display (ST77916)
 *            CST816 Capacitive Touch | EC11 Rotary Encoder + Button
 *            Vibration Motor
 *
 *  FLOW:
 *    1. Startup       → Scrollable game list (knob to scroll, press to pick)
 *    2. Timer Ready   → Shows game name + card info, press knob to start
 *    3. Countdown     → Card description shown BIG, 5 sec ring timer
 *                       Press knob anytime during countdown = +5 sec snooze
 *    4. ROADBLOCK     → Screen flashes red/black + vibration. No snooze.
 *                       Press knob to return to game list.
 *
 *  Required Libraries (install via Arduino Library Manager):
 *    1. Arduino_GFX_Library  (by moononournation)
 *    2. CST816S              (by fbiego)
 *
 *  Board Settings (Arduino IDE):
 *    Board:        ESP32S3 Dev Module
 *    Flash Size:   16MB
 *    PSRAM:        OPI PSRAM
 *    USB Mode:     Hardware CDC and JTAG
 *    Upload Speed: 921600
 *
 *  Pin Map (JC3636K518C):
 *    QSPI Display  CS=5  CLK=10  D0=11  D1=12  D2=13  D3=14  RST=9
 *    Backlight     GPIO46
 *    Touch I2C     SDA=4  SCL=8  INT=3
 *    Encoder A     GPIO1
 *    Encoder B     GPIO2
 *    Encoder BTN   GPIO0  (active LOW, internal pull-up)
 *    Vibration     GPIO21 (active HIGH)
 * =====================================================================
 */

#include <Arduino_GFX_Library.h>
#include <Wire.h>
#include "CST816S.h"

// ─── PINS ────────────────────────────────────────────────────────────
#define TFT_CS     5
#define TFT_CLK    10
#define TFT_D0     11
#define TFT_D1     12
#define TFT_D2     13
#define TFT_D3     14
#define TFT_RST    9
#define TFT_BL     46

#define TOUCH_SDA  4
#define TOUCH_SCL  8
#define TOUCH_INT  3

#define ENC_A      1
#define ENC_B      2
#define ENC_BTN    0

#define VIBRO_PIN  21

#define SCREEN_W   360
#define SCREEN_H   360
#define CX         180
#define CY         180

// ─── DISPLAY ─────────────────────────────────────────────────────────
Arduino_DataBus *bus = new Arduino_ESP32QSPI(
  TFT_CS, TFT_CLK, TFT_D0, TFT_D1, TFT_D2, TFT_D3);
Arduino_GFX *gfx = new Arduino_ST77916(bus, TFT_RST, 0, false, SCREEN_W, SCREEN_H);

// ─── TOUCH ───────────────────────────────────────────────────────────
CST816S touch(TOUCH_SDA, TOUCH_SCL, TOUCH_INT, -1);

// ─── COLORS ──────────────────────────────────────────────────────────
#define C_BG      0x0861   // very dark green (felt)
#define C_DARK    0x2124   // dark row background
#define C_HILIGHT 0x2D8A   // selected row highlight
#define C_GOLD    0xD525   // gold
#define C_WHITE   0xFFFF
#define C_RED     0xF800
#define C_BLACK   0x0000
#define C_YELLOW  0xFFE0
#define C_ORANGE  0xFC60
#define C_DIMGRAY 0x8410

// ─── GAME DATA ───────────────────────────────────────────────────────
struct GameInfo {
  const char* name;
  const char* cards;
};

const GameInfo games[] = {
  { "Hold Em",       "2 cards"         },
  { "Omaha",         "2 cards"         },
  { "Big O",         "2 cards"         },
  { "Carnival",      "2 cards"         },
  { "Golden Shower", "2 cards"         },
  { "Irish",         "2 or 3 cards"    },
  { "Welsh",         "2 or 3 cards"    },
  { "Wallace",       "2 or 3 cards"    },
  { "Throw Em",      "2 cards"         },
  { "Circle",        "2 or 3 cards"    },
  { "Circle Jerk",   "2 or 3 cards"    },
  { "Stonehenge",    "2 or 3 cards"    },
  { "Nuke",          "4, 6, 10 to buy" },
  { "Andy",          "3, 5 to buy"     },
  { "Andrew",        "4, 6, 10 to buy" },
};
const int NUM_GAMES = sizeof(games) / sizeof(games[0]);

// ─── STATE MACHINE ───────────────────────────────────────────────────
enum AppState {
  STATE_GAME_LIST,
  STATE_TIMER_READY,
  STATE_TIMER_RUN,
  STATE_ROADBLOCK,
};

AppState      appState     = STATE_GAME_LIST;
int           selectedGame = 0;
int           listScroll   = 0;
int           timeLeft     = 5;
const int     TIMER_START  = 5;
unsigned long lastTick     = 0;
unsigned long lastFlash    = 0;
bool          flashOn      = false;
bool          needsRedraw  = true;

// ─── ENCODER ─────────────────────────────────────────────────────────
volatile int  encDelta   = 0;
volatile int  encLast    = 0;
volatile bool btnPressed = false;
unsigned long lastBtnMs  = 0;
#define DEBOUNCE_MS 220

void IRAM_ATTR onEncoderA() {
  int a = digitalRead(ENC_A);
  int b = digitalRead(ENC_B);
  if (a != encLast) {
    encDelta += (a != b) ? 1 : -1;
    encLast = a;
  }
}

void IRAM_ATTR onBtnISR() {
  unsigned long now = millis();
  if (now - lastBtnMs > DEBOUNCE_MS) {
    btnPressed = true;
    lastBtnMs  = now;
  }
}

// ─── VIBRATION ───────────────────────────────────────────────────────
void vibrate(int times, int onMs, int offMs) {
  for (int i = 0; i < times; i++) {
    digitalWrite(VIBRO_PIN, HIGH);
    delay(onMs);
    digitalWrite(VIBRO_PIN, LOW);
    if (i < times - 1) delay(offMs);
  }
}

// ─── HELPER: centered text ───────────────────────────────────────────
void drawCentered(const char* txt, int y, uint16_t color, uint8_t size) {
  gfx->setTextColor(color);
  gfx->setTextSize(size);
  int tw = strlen(txt) * 6 * size;
  gfx->setCursor(CX - tw / 2, y);
  gfx->print(txt);
}

// ─── SCREEN: GAME LIST ───────────────────────────────────────────────
#define LIST_ROWS 5
#define ROW_H     52
#define LIST_TOP  32

void drawGameList() {
  gfx->fillCircle(CX, CY, 178, C_BG);

  // Title bar
  gfx->fillRoundRect(55, 4, 250, 26, 6, C_GOLD);
  gfx->setTextColor(C_BLACK);
  gfx->setTextSize(2);
  gfx->setCursor(80, 8);
  gfx->print("SELECT GAME");

  gfx->drawFastHLine(20, 32, 320, C_GOLD);

  for (int i = 0; i < LIST_ROWS; i++) {
    int idx = listScroll + i;
    if (idx >= NUM_GAMES) break;

    int  y    = LIST_TOP + 2 + i * ROW_H;
    bool isSel = (idx == selectedGame);

    if (isSel) {
      gfx->fillRoundRect(18, y, 324, ROW_H - 4, 6, C_HILIGHT);
      gfx->drawRoundRect(18, y, 324, ROW_H - 4, 6, C_GOLD);
    } else {
      gfx->fillRoundRect(18, y, 324, ROW_H - 4, 6, C_DARK);
    }

    // Game name
    gfx->setTextColor(isSel ? C_GOLD : C_WHITE);
    gfx->setTextSize(2);
    gfx->setCursor(30, y + 5);
    gfx->print(games[idx].name);

    // Card info
    gfx->setTextColor(isSel ? C_WHITE : C_DIMGRAY);
    gfx->setTextSize(1);
    gfx->setCursor(30, y + 27);
    gfx->print(games[idx].cards);

    // Arrow
    if (isSel) {
      gfx->setTextColor(C_GOLD);
      gfx->setTextSize(2);
      gfx->setCursor(306, y + 8);
      gfx->print(">");
    }
  }

  // Scroll dots at bottom
  int dotStart = CX - (NUM_GAMES * 7) / 2;
  for (int i = 0; i < NUM_GAMES; i++) {
    gfx->fillCircle(dotStart + i * 7 + 3, 354,
                    3, (i == selectedGame) ? C_GOLD : C_DARK);
  }
}

// ─── SCREEN: TIMER READY ─────────────────────────────────────────────
void drawTimerReady() {
  gfx->fillCircle(CX, CY, 178, C_BG);

  // Outer gold ring
  gfx->drawCircle(CX, CY, 175, C_GOLD);
  gfx->drawCircle(CX, CY, 174, C_GOLD);

  // DEALER label at top
  drawCentered("DEALER BUTTON", 22, C_GOLD, 1);

  // Game name — large and centered
  const char* name  = games[selectedGame].name;
  uint8_t     nsize = (strlen(name) > 10) ? 2 : 3;
  int         ntw   = strlen(name) * 6 * nsize;
  gfx->setTextColor(C_GOLD);
  gfx->setTextSize(nsize);
  gfx->setCursor(CX - ntw / 2, 100);
  gfx->print(name);

  // Card description
  const char* cards = games[selectedGame].cards;
  int         ctw   = strlen(cards) * 12;
  gfx->setTextColor(C_WHITE);
  gfx->setTextSize(2);
  gfx->setCursor(CX - ctw / 2, 152);
  gfx->print(cards);

  // Divider
  gfx->drawFastHLine(70, 184, 220, C_GOLD);

  // Timer badge "5s"
  gfx->fillRoundRect(CX - 38, 196, 76, 40, 8, C_DARK);
  gfx->drawRoundRect(CX - 38, 196, 76, 40, 8, C_GOLD);
  gfx->setTextColor(C_GOLD);
  gfx->setTextSize(3);
  gfx->setCursor(CX - 26, 202);
  gfx->print("5s");

  // Press prompt
  drawCentered("PRESS KNOB TO START", 268, C_DIMGRAY, 1);
  drawCentered("PRESS DURING TIMER = +5s", 284, C_DIMGRAY, 1);
}

// ─── SCREEN: TIMER RUNNING ───────────────────────────────────────────
#define RING_R 130
#define RING_W 14

void drawArc(int cx, int cy, int r, int w, int startDeg, int endDeg, uint16_t color) {
  for (int deg = startDeg; deg <= endDeg; deg++) {
    float rad  = (deg - 90) * PI / 180.0f;
    float cosR = cos(rad);
    float sinR = sin(rad);
    for (int i = 0; i < w; i++) {
      gfx->drawPixel(cx + (int)(cosR * (r - i)),
                     cy + (int)(sinR * (r - i)), color);
    }
  }
}

void drawTimerRunning(int secs, int total) {
  gfx->fillCircle(CX, CY, 178, C_BG);

  uint16_t accent = (secs <= 2) ? C_RED : (secs <= 3) ? C_ORANGE : C_GOLD;

  // Ring track (background)
  drawArc(CX, CY, RING_R, RING_W, 0, 359, C_DARK);

  // Ring progress
  int endDeg = (int)(360.0f * (float)secs / (float)total);
  if (endDeg > 0)
    drawArc(CX, CY, RING_R, RING_W, 0, endDeg, accent);

  // Edge rings
  gfx->drawCircle(CX, CY, 175, accent);
  gfx->drawCircle(CX, CY, 174, accent);

  // ── Card description BIG and prominent ──────────────────────────
  const char* cards   = games[selectedGame].cards;
  int         cardLen = strlen(cards);
  uint8_t     csize;
  int         ctw;

  if (cardLen <= 7) {
    csize = 4; ctw = cardLen * 24;
  } else if (cardLen <= 13) {
    csize = 3; ctw = cardLen * 18;
  } else {
    csize = 2; ctw = cardLen * 12;
  }

  gfx->setTextColor(C_WHITE);
  gfx->setTextSize(csize);
  gfx->setCursor(CX - ctw / 2, 28);
  gfx->print(cards);

  // Game name small below description
  const char* name = games[selectedGame].name;
  drawCentered(name, 80, C_DIMGRAY, 1);

  // Big countdown number
  gfx->setTextColor(accent);
  if (secs >= 10) {
    gfx->setTextSize(7);
    gfx->setCursor(CX - 42, CY - 30);
  } else {
    gfx->setTextSize(8);
    gfx->setCursor(CX - 24, CY - 34);
  }
  gfx->print(secs);

  // SEC label
  drawCentered("SEC", CY + 46, C_DIMGRAY, 2);

  // Snooze hint
  drawCentered("PRESS = +5 SEC", 300, C_DIMGRAY, 1);
}

// ─── SCREEN: ROADBLOCK ───────────────────────────────────────────────
void drawRoadblock(bool flash) {
  uint16_t bg  = flash ? C_RED    : C_BLACK;
  uint16_t fg  = flash ? C_WHITE  : C_RED;
  uint16_t sub = flash ? C_YELLOW : C_GOLD;

  gfx->fillCircle(CX, CY, 178, bg);

  // Triple ring border
  gfx->drawCircle(CX, CY, 175, fg);
  gfx->drawCircle(CX, CY, 170, fg);
  gfx->drawCircle(CX, CY, 165, fg);

  // ROAD
  gfx->setTextColor(fg);
  gfx->setTextSize(5);
  gfx->setCursor(CX - 60, CY - 70);
  gfx->print("ROAD");

  // BLOCK
  gfx->setTextSize(5);
  gfx->setCursor(CX - 76, CY - 10);
  gfx->print("BLOCK");

  // Divider
  gfx->drawFastHLine(50, CY + 46, 260, fg);

  // Game name below
  const char* name = games[selectedGame].name;
  gfx->setTextColor(sub);
  gfx->setTextSize(2);
  int tw = strlen(name) * 12;
  gfx->setCursor(CX - tw / 2, CY + 58);
  gfx->print(name);

  // TIME'S UP
  drawCentered("TIME'S UP", CY + 90, flash ? C_YELLOW : C_DIMGRAY, 1);

  // Return hint
  drawCentered("PRESS KNOB = NEW GAME", CY + 108, flash ? C_WHITE : C_DIMGRAY, 1);
}

// ─── SETUP ───────────────────────────────────────────────────────────
void setup() {
  Serial.begin(115200);

  pinMode(TFT_BL,    OUTPUT); digitalWrite(TFT_BL, HIGH);
  pinMode(VIBRO_PIN, OUTPUT); digitalWrite(VIBRO_PIN, LOW);

  pinMode(ENC_A,   INPUT_PULLUP);
  pinMode(ENC_B,   INPUT_PULLUP);
  pinMode(ENC_BTN, INPUT_PULLUP);
  encLast = digitalRead(ENC_A);
  attachInterrupt(digitalPinToInterrupt(ENC_A),   onEncoderA, CHANGE);
  attachInterrupt(digitalPinToInterrupt(ENC_BTN), onBtnISR,   FALLING);

  gfx->begin();
  gfx->fillScreen(C_BLACK);

  Wire.begin(TOUCH_SDA, TOUCH_SCL);
  touch.begin();

  // ── Splash screen ─────────────────────────────────────────────────
  gfx->fillCircle(CX, CY, 178, C_BG);
  gfx->drawCircle(CX, CY, 175, C_GOLD);
  gfx->drawCircle(CX, CY, 174, C_GOLD);
  drawCentered("DEALER", CY - 30, C_GOLD,  4);
  drawCentered("BUTTON", CY + 16, C_WHITE, 2);
  delay(1800);

  needsRedraw = true;
}

// ─── MAIN LOOP ───────────────────────────────────────────────────────
void loop() {
  unsigned long now = millis();

  // Read encoder delta atomically
  int delta = 0;
  noInterrupts(); delta = encDelta; encDelta = 0; interrupts();

  // Read button atomically
  bool btn = false;
  noInterrupts(); btn = btnPressed; btnPressed = false; interrupts();

  // ══════════════════════════════════════════════════════════════════
  //  GAME LIST
  // ══════════════════════════════════════════════════════════════════
  if (appState == STATE_GAME_LIST) {

    if (delta != 0) {
      selectedGame = (selectedGame + delta + NUM_GAMES) % NUM_GAMES;
      if (selectedGame < listScroll)
        listScroll = selectedGame;
      if (selectedGame >= listScroll + LIST_ROWS)
        listScroll = selectedGame - LIST_ROWS + 1;
      needsRedraw = true;
    }

    if (btn) {
      appState    = STATE_TIMER_READY;
      timeLeft    = TIMER_START;
      needsRedraw = true;
      vibrate(1, 40, 0);
    }

    if (needsRedraw) { drawGameList();    needsRedraw = false; }
  }

  // ══════════════════════════════════════════════════════════════════
  //  TIMER READY — waiting for knob press to start
  // ══════════════════════════════════════════════════════════════════
  else if (appState == STATE_TIMER_READY) {

    // Rotate knob = go back to game list
    if (delta != 0) {
      appState    = STATE_GAME_LIST;
      needsRedraw = true;
    }

    if (btn) {
      appState    = STATE_TIMER_RUN;
      timeLeft    = TIMER_START;
      lastTick    = now;
      needsRedraw = true;
      vibrate(1, 30, 0);
    }

    if (needsRedraw) { drawTimerReady();  needsRedraw = false; }
  }

  // ══════════════════════════════════════════════════════════════════
  //  TIMER RUNNING
  // ══════════════════════════════════════════════════════════════════
  else if (appState == STATE_TIMER_RUN) {

    // Knob press = snooze +5 sec
    if (btn) {
      timeLeft   += 5;
      needsRedraw = true;
      vibrate(1, 20, 0);
    }

    // Tick every second
    if (now - lastTick >= 1000) {
      lastTick = now;
      timeLeft--;
      needsRedraw = true;

      if (timeLeft <= 0) {
        appState      = STATE_ROADBLOCK;
        lastFlash     = now;
        flashOn       = true;
        needsRedraw   = true;
        vibrate(5, 180, 80);   // urgent buzz burst
      }
    }

    if (needsRedraw) { drawTimerRunning(timeLeft, TIMER_START); needsRedraw = false; }
  }

  // ══════════════════════════════════════════════════════════════════
  //  ROADBLOCK — flashing, no snooze
  // ══════════════════════════════════════════════════════════════════
  else if (appState == STATE_ROADBLOCK) {

    // Flash every 400ms
    if (now - lastFlash >= 400) {
      lastFlash   = now;
      flashOn     = !flashOn;
      needsRedraw = true;
    }

    // Knob press → back to game list
    if (btn) {
      appState    = STATE_GAME_LIST;
      timeLeft    = TIMER_START;
      needsRedraw = true;
    }

    if (needsRedraw) { drawRoadblock(flashOn); needsRedraw = false; }
  }
}
