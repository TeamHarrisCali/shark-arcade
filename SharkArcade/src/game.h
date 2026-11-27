// Shared helpers for the games.
#pragma once
#include <Arduino.h>
#include "display.h"
#include "hw.h"
#include "ui.h"

// Fixed-rate frame pacing.
struct Frame {
  uint32_t next = 0;
  void wait(uint16_t ms) {
    uint32_t now = millis();
    if (next == 0 || (int32_t)(now - next) > 200) next = now;  // resync after stalls
    next += ms;
    int32_t d = (int32_t)(next - millis());
    if (d > 0) delay(d);
  }
};

// Hold S (middle button) to quit: call once per frame after in::update().
inline bool quitHeld() { return ui::holdS(); }

// L/R reader for turn-based games. poll() returns -1 (L), +1 (R), 2 (L+R together), 0 (nothing).
// A single button fires on release, or auto-repeats while held; pressing both fires 2 on release.
struct LRPad {
  uint8_t mask = 0;
  bool repeating = false;
  uint32_t nextRep = 0;
  bool autoRepeat = true;
  int poll() {
    bool l = in::held(BL), r = in::held(BR);
    if (l) mask |= 1;
    if (r) mask |= 2;
    int ev = 0;
    if (autoRepeat && (mask == 1 || mask == 2)) {
      int b = mask == 1 ? BL : BR;
      if (in::held(b) && in::heldFor(b) > 350 && millis() >= nextRep) {
        ev = mask == 1 ? -1 : 1;
        repeating = true;
        nextRep = millis() + 110;
      }
    }
    if (!l && !r && mask) {
      if (mask == 3) ev = 2;
      else if (!repeating) ev = mask == 1 ? -1 : 1;
      mask = 0;
      repeating = false;
      nextRep = 0;
    }
    return ev;
  }
};

// "Press S to start" splash. Returns false if the player held S to go back.
bool titleCard(const char* name, const char* line1, const char* line2);

// Game over screen; saves the high score. Returns true to play again, false for the menu.
bool gameOver(const char* key, int32_t score, bool lowerIsBetter = false, const char* scoreLabel = "SCORE",
              const char* title = "GAME OVER");

// Games -------------------------------------------------------------------
struct GameInfo {
  const char* name;
  const char* scoreKey;  // nullptr = no high score
  bool lowerIsBetter;
  void (*run)();
};

void runFlappy();
void runRunner();
void runBreakout();
void runPong();
void runSnake();
void runInvaders();
void runBlocks();
void run2048();
void runMines();
void runDungeon();
void runSimon();
void runReaction();
void runLife();

extern const GameInfo GAMES[];
extern const int GAME_COUNT;
