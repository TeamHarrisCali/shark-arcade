// Tools: Pomodoro, Stopwatch, Countdown, Dice, Coin flip.
#include "tools.h"
#include "ui.h"

using namespace disp;

static void fmtMs(char* b, uint32_t ms) {
  uint32_t s = (ms + 999) / 1000;
  if (s >= 6000) sprintf(b, "%luH", (unsigned long)(s / 3600));
  else sprintf(b, "%02lu:%02lu", (unsigned long)(s / 60), (unsigned long)(s % 60));
}

// Flash the screen until a button is pressed (or 60 s pass).
static void alarm(const char* l1, const char* l2) {
  in::waitAllReleased();
  uint32_t t0 = millis();
  while (millis() - t0 < 60000) {
    in::update();
    if (in::anyPressed()) break;
    bool inv = (millis() / 250) % 2;
    clear();
    if (inv) fillRect(0, 0, 64, 48);
    textCentered(12, l1, 2, !inv);
    textCentered(30, l2, 1, !inv);
    show();
    delay(20);
  }
  in::touch();
  in::waitAllReleased();
}

// ======================================================================= POMODORO
void runPomodoro() {
  int workMin = 25;
  const int BREAK_MINS = 5, LONG_BREAK_MINS = 15;
  int phase = 0, done = 0;  // phase 0 = focus, 1 = short break, 2 = long break
  bool running = false;
  uint32_t remaining = workMin * 60000UL, endAt = 0;
  auto phaseLen = [&](int p) -> uint32_t { return (p == 0 ? workMin : p == 1 ? BREAK_MINS : LONG_BREAK_MINS) * 60000UL; };
  auto nextPhase = [&]() {
    if (phase == 0) { done++; phase = done % 4 == 0 ? 2 : 1; }
    else phase = 0;
    remaining = phaseLen(phase);
    running = false;
  };
  in::waitAllReleased();
  ui::setHoldLabel("QUIT");
  for (;;) {
    in::update();
    if (ui::holdS()) break;
    uint32_t left = running ? (millis() < endAt ? endAt - millis() : 0) : remaining;
    bool fresh = !running && remaining == phaseLen(phase);
    if (in::tapped(BS)) {
      if (running) { remaining = left; running = false; }
      else { endAt = millis() + remaining; running = true; }
    }
    if (in::repeat(BL)) {
      if (fresh && phase == 0) { workMin = workMin <= 5 ? 60 : workMin - 5; remaining = phaseLen(0); }
      else if (!running) remaining = phaseLen(phase);
    }
    if (in::repeat(BR)) {
      if (fresh && phase == 0) { workMin = workMin >= 60 ? 5 : workMin + 5; remaining = phaseLen(0); }
      else nextPhase();
    }
    if (running && left == 0) {
      alarm(phase == 0 ? "BREAK!" : "FOCUS!", phase == 0 ? "NICE WORK" : "BACK TO IT");
      nextPhase();
      ui::setHoldLabel("QUIT");
      continue;
    }
    if (running) in::touch();  // keep the screen on while timing

    clear();
    ui::header(phase == 0 ? "FOCUS" : phase == 1 ? "BREAK" : "LONG BREAK");
    char b[12];
    fmtMs(b, running ? left : remaining);
    textCentered(12, b, 3);
    // progress bar
    uint32_t total = phaseLen(phase);
    int w = (int)((uint64_t)(total - (running ? left : remaining)) * 62 / total);
    rect(0, 30, 64, 4);
    fillRect(1, 31, w, 2);
    for (int i = 0; i < 4; i++) {
      int cx = 5 + i * 7;
      if (i < done % 4 || (done % 4 == 0 && done > 0 && phase == 2)) fillCircle(cx, 41, 2);
      else circle(cx, 41, 2);
    }
    if (fresh && phase == 0) textRight(63, 39, "L/R MIN");
    else textRight(63, 39, running ? "S:PAUSE" : "S:GO");
    show();
    delay(30);
  }
  ui::setHoldLabel(nullptr);
}

// ======================================================================= STOPWATCH
void runStopwatch() {
  bool running = false;
  uint32_t start = 0, acc = 0;
  uint32_t laps[3] = {0, 0, 0};
  int nLaps = 0;
  in::waitAllReleased();
  ui::setHoldLabel("QUIT");
  for (;;) {
    in::update();
    if (ui::holdS()) break;
    uint32_t t = acc + (running ? millis() - start : 0);
    if (in::tapped(BS)) {
      if (running) { acc = t; running = false; }
      else { start = millis(); running = true; }
    }
    if (in::pressed(BL)) {
      if (running) {
        for (int i = 2; i > 0; i--) laps[i] = laps[i - 1];
        laps[0] = t;
        nLaps++;
      } else { acc = 0; nLaps = 0; memset(laps, 0, sizeof(laps)); }
    }
    if (running) in::touch();

    clear();
    ui::header("STOPWATCH");
    char b[40];
    uint32_t m = t / 60000, s = (t / 1000) % 60, cs = (t / 10) % 100;
    sprintf(b, "%02lu:%02lu", (unsigned long)(m % 100), (unsigned long)s);
    text(2, 11, b, 2);
    sprintf(b, ".%02lu", (unsigned long)cs);
    text(43, 16, b);
    for (int i = 0; i < 3 && i < nLaps; i++) {
      uint32_t l = laps[i];
      sprintf(b, "L%d %02lu:%02lu.%02lu", nLaps - i, (unsigned long)(l / 60000 % 100), (unsigned long)(l / 1000 % 60),
              (unsigned long)(l / 10 % 100));
      text(2, 25 + i * 6, b);
    }
    textRight(63, 42, running ? "L:LAP" : "L:RESET");
    show();
    delay(20);
  }
  ui::setHoldLabel(nullptr);
}

// ======================================================================= COUNTDOWN
void runCountdown() {
  static uint32_t setMs = 5 * 60000UL;  // remembered between uses
  bool running = false, started = false;
  uint32_t remaining = setMs, endAt = 0;
  in::waitAllReleased();
  ui::setHoldLabel("QUIT");
  for (;;) {
    in::update();
    if (ui::holdS()) break;
    uint32_t left = running ? (millis() < endAt ? endAt - millis() : 0) : remaining;
    if (!started) {
      // L/R set the time: 30 s steps up to 5 min, 1 min up to 30, then 5 min
      auto step = [](uint32_t v, bool up) -> uint32_t {
        uint32_t s = v < 5 * 60000UL || (!up && v == 5 * 60000UL) ? 30000 : v < 30 * 60000UL || (!up && v == 30 * 60000UL) ? 60000 : 300000;
        if (up) return min<uint32_t>(v + s, 180 * 60000UL);
        return v > s ? v - s : 30000;
      };
      if (in::repeat(BL)) { setMs = step(setMs, false); remaining = setMs; }
      if (in::repeat(BR)) { setMs = step(setMs, true); remaining = setMs; }
    } else if (in::pressed(BL) && !running) { started = false; remaining = setMs; }
    if (in::tapped(BS)) {
      if (running) { remaining = left; running = false; }
      else { endAt = millis() + remaining; running = true; started = true; }
    }
    if (running && left == 0) {
      alarm("TIME!", "COUNTDOWN DONE");
      running = false;
      started = false;
      remaining = setMs;
      ui::setHoldLabel("QUIT");
      continue;
    }
    if (running) in::touch();

    clear();
    ui::header("COUNTDOWN");
    char b[12];
    fmtMs(b, left);
    textCentered(13, b, 3);
    if (started) {
      int w = (int)((uint64_t)(setMs - left) * 62 / setMs);
      rect(0, 32, 64, 4);
      fillRect(1, 33, w, 2);
    }
    if (!started) textCentered(40, "L/R SET  S:GO");
    else if (running) textCentered(40, "S:PAUSE");
    else textCentered(40, "S:GO  L:RESET");
    show();
    delay(30);
  }
  ui::setHoldLabel(nullptr);
}

// ======================================================================= DICE
static void dieFace(int x, int y, int v) {
  rect(x, y, 17, 17);
  pixel(x, y, false); pixel(x + 16, y, false); pixel(x, y + 16, false); pixel(x + 16, y + 16, false);
  const int L = x + 4, C = x + 8, R = x + 12, T = y + 4, M = y + 8, B = y + 12;
  auto pip = [&](int px, int py) { fillRect(px - 1, py - 1, 2, 2); };
  if (v % 2) pip(C, M);
  if (v >= 2) { pip(L, T); pip(R, B); }
  if (v >= 4) { pip(R, T); pip(L, B); }
  if (v == 6) { pip(L, M); pip(R, M); }
}

void runDice() {
  static const char* NAMES[] = {"D4", "D6", "2D6", "D8", "D10", "D12", "D20", "D100"};
  static const int SIDES[] = {4, 6, 6, 8, 10, 12, 20, 100};
  const int N = 8;
  static int type = 1;
  int a = 0, b = 0;  // last roll (0 = none)
  uint32_t rollUntil = 0;
  in::waitAllReleased();
  ui::setHoldLabel("QUIT");
  for (;;) {
    in::update();
    if (ui::holdS()) break;
    bool rolling = millis() < rollUntil;
    if (!rolling) {
      if (in::repeat(BL)) { type = (type + N - 1) % N; a = 0; }
      if (in::repeat(BR)) { type = (type + 1) % N; a = 0; }
      if (in::tapped(BS)) rollUntil = millis() + 700;
    }
    int sides = SIDES[type];
    bool two = type == 2;
    if (rolling) {  // shuffle, slowing down
      static uint32_t nextFlip = 0;
      if (millis() >= nextFlip) {
        a = rndRange(1, sides);
        b = rndRange(1, sides);
        nextFlip = millis() + 40 + (700 - (rollUntil - millis())) / 6;
      }
    }

    clear();
    ui::header("DICE");
    textRight(52, 1, NAMES[type], 1, false);
    int jx = rolling ? rndRange(-1, 1) : 0, jy = rolling ? rndRange(-1, 1) : 0;
    if (a == 0) {
      textCentered(16, NAMES[type], 2);
      textCentered(32, "S: ROLL");
    } else if (sides == 6) {
      if (two) {
        dieFace(10 + jx, 11 + jy, a);
        dieFace(37 - jx, 11 - jy, b);
        if (!rolling) {
          char s[16];
          sprintf(s, "TOTAL %d", a + b);
          textCentered(34, s);
        }
      } else dieFace(23 + jx, 11 + jy, a);
    } else {
      char s[8];
      sprintf(s, "%d", a);
      rect(14 + jx, 10 + jy, 36, 22);
      textCentered(16 + jy, s, 2);
    }
    if (a && !rolling) textCentered(42, "L/R DIE  S ROLL");
    show();
    delay(20);
  }
  ui::setHoldLabel(nullptr);
}

// ======================================================================= COIN
void runCoin() {
  int heads = 0, tails = 0, result = -1;
  uint32_t flipStart = 0, flipLen = 0;
  in::waitAllReleased();
  ui::setHoldLabel("QUIT");
  for (;;) {
    in::update();
    if (ui::holdS()) break;
    bool flipping = flipLen && millis() - flipStart < flipLen;
    if (!flipping && flipLen) {  // just landed
      flipLen = 0;
      result = rnd() % 2;
      (result ? tails : heads)++;
    }
    if (!flipping && in::tapped(BS)) { flipStart = millis(); flipLen = 900 + rnd() % 300; result = -1; }
    if (!flipping && in::pressed(BL)) { heads = tails = 0; result = -1; }

    clear();
    ui::header("COIN FLIP");
    if (flipping) {
      uint32_t t = millis() - flipStart;
      float ph = t * 0.03f;
      int rx = abs((int)(cosf(ph) * 11));
      int cy = 22 - (int)(sinf(t * 3.14159f / flipLen) * 10);
      for (int y = -11; y <= 11; y++) {
        int half = (int)(rx * sqrtf(1 - (y * y) / 121.0f));
        hline(32 - half, cy + y, half * 2 + 1);
      }
    } else if (result >= 0) {
      circle(32, 21, 11);
      circle(32, 21, 9);
      text(31, 19, result ? "T" : "H");
      textCentered(36, result ? "TAILS" : "HEADS");
    } else {
      circle(32, 21, 11);
      textCentered(36, "S: FLIP");
    }
    char b[24];
    sprintf(b, "H%d T%d", heads, tails);
    text(0, 42, b);
    if (heads + tails) textRight(63, 42, "L:CLR");
    show();
    delay(20);
  }
  ui::setHoldLabel(nullptr);
}
