#include "game.h"

const GameInfo GAMES[] = {
    {"FLAPPY", "flappy", false, runFlappy},
    {"RUNNER", "runner", false, runRunner},
    {"BREAKOUT", "breakout", false, runBreakout},
    {"PONG", "pong", false, runPong},
    {"SNAKE", "snake", false, runSnake},
    {"INVADERS", "invaders", false, runInvaders},
    {"BLOCKS", "blocks", false, runBlocks},
    {"2048", "2048", false, run2048},
    {"MINES", "mines", true, runMines},
    {"DUNGEON", "dungeon", false, runDungeon},
    {"SIMON", "simon", false, runSimon},
    {"REACTION", "react", true, runReaction},
    {"LIFE", nullptr, false, runLife},
};
const int GAME_COUNT = sizeof(GAMES) / sizeof(GAMES[0]);

bool titleCard(const char* name, const char* line1, const char* line2) {
  in::waitAllReleased();
  ui::setHoldLabel("BACK");
  ui::takeSlide();
  // intro: a box zooms out from the centre
  for (int k = 1; k <= 6; k++) {
    disp::clear();
    int w = 64 * k / 6, h = 48 * k / 6;
    disp::rect(32 - w / 2, 24 - h / 2, w, h);
    disp::show();
    delay(16);
  }
  uint32_t t0 = millis();
  bool go = false;
  for (;;) {
    in::update();
    if (ui::holdS()) break;
    if (in::tapped(BS)) { go = true; break; }
    uint32_t t = millis() - t0;
    int ty = t < 180 ? -12 + (int)(t * 14 / 180) : 2;  // title drops in
    disp::clear();
    disp::textCentered(ty, name, disp::textWidth(name, 2) <= 64 ? 2 : 1);
    disp::textCentered(17, line1);
    disp::textCentered(24, line2);
    disp::textCentered(31, "HOLD S: QUIT");
    if (((millis() - t0) / 400) % 2 == 0) disp::textCentered(40, "PRESS S");
    disp::show();
    delay(20);
  }
  in::waitAllReleased();
  ui::setHoldLabel("QUIT");
  return go;
}

bool gameOver(const char* key, int32_t score, bool lowerIsBetter, const char* scoreLabel, const char* title) {
  bool record = key && submitScore(key, score, lowerIsBetter);
  int32_t best = key ? bestScore(key) : 0;
  ui::setHoldLabel("MENU");
  // flash the last game frame
  for (int k = 0; k < 2; k++) {
    disp::invertRect(0, 0, 64, 48);
    disp::show();
    delay(70);
  }
  uint32_t t0 = millis();
  bool again = false;
  for (;;) {
    in::update();
    uint32_t t = millis() - t0;
    bool ready = t > 700;  // so a held button doesn't skip the screen
    if (ready && ui::holdS()) break;
    if (ready && in::tapped(BS)) { again = true; break; }
    if (ready && in::pressed(BL)) break;
    disp::clear();
    disp::textCentered(t < 200 ? -6 + (int)(t * 7 / 200) : 1, title);  // drops in
    disp::hline(32 - (int)min<uint32_t>(28, t / 6), 8, 2 * (int)min<uint32_t>(28, t / 6));  // line grows
    if (t > 150) {
      disp::text(4, 12, scoreLabel);
      // count the score up
      int32_t shown = t > 650 ? score : (int32_t)((int64_t)score * (t - 150) / 500);
      disp::numberRight(59, 12, shown);
    }
    if (key && t > 300) {
      disp::text(4, 19, "BEST");
      disp::numberRight(59, 19, best);
    }
    if (record && t > 650 && ((t / 300) % 2 == 0)) disp::textCentered(27, "NEW RECORD!");
    if (t > 500) disp::textCentered(35, "S: AGAIN");
    if (t > 600) disp::textCentered(41, "L: MENU");
    disp::show();
    delay(20);
  }
  in::waitAllReleased();
  ui::setHoldLabel("QUIT");
  return again;
}
