// 2048, Mines, Simon, Reaction
#include "game.h"

using namespace disp;

// ======================================================================= 2048
static void tileLabel(int e, char* b) {
  long v = 1L << e;
  if (v < 1000) sprintf(b, "%ld", v);
  else sprintf(b, "%ldK", v / 1024);
}

void run2048() {
  if (!titleCard("2048", "L/R: LEFT/RIGHT", "S DOWN  L+R UP")) return;
  for (;;) {
    uint8_t g[4][4] = {};  // exponents, 0 = empty
    int32_t score = 0;
    bool won = false;
    auto spawn = [&]() {
      int free[16], n = 0;
      for (int i = 0; i < 16; i++)
        if (!g[i / 4][i % 4]) free[n++] = i;
      if (!n) return;
      int i = free[rnd() % n];
      g[i / 4][i % 4] = rnd() % 10 == 0 ? 2 : 1;
    };
    // Slide one line of 4 towards index 0. Returns true if anything moved.
    auto slide = [&](uint8_t* c[4]) -> bool {
      uint8_t out[4] = {}, k = 0;
      bool merged = false, moved = false;
      for (int i = 0; i < 4; i++) {
        if (!*c[i]) continue;
        if (k > 0 && !merged && out[k - 1] == *c[i]) {
          out[k - 1]++;
          score += 1L << out[k - 1];
          merged = true;
        } else {
          out[k++] = *c[i];
          merged = false;
        }
      }
      for (int i = 0; i < 4; i++) {
        if (*c[i] != out[i]) moved = true;
        *c[i] = out[i];
      }
      return moved;
    };
    auto move = [&](int dir) -> bool {  // 0 left, 1 right, 2 up, 3 down
      bool moved = false;
      for (int line = 0; line < 4; line++) {
        uint8_t* c[4];
        for (int i = 0; i < 4; i++) {
          switch (dir) {
            case 0: c[i] = &g[line][i]; break;
            case 1: c[i] = &g[line][3 - i]; break;
            case 2: c[i] = &g[i][line]; break;
            default: c[i] = &g[3 - i][line]; break;
          }
        }
        moved |= slide(c);
      }
      return moved;
    };
    auto canMove = [&]() -> bool {
      for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++) {
          if (!g[r][c]) return true;
          if (c < 3 && g[r][c] == g[r][c + 1]) return true;
          if (r < 3 && g[r][c] == g[r + 1][c]) return true;
        }
      return false;
    };
    spawn();
    spawn();
    LRPad pad;
    pad.autoRepeat = false;
    bool over = false;
    for (;;) {
      in::update();
      if (quitHeld()) return;
      int dir = -1;
      int ev = pad.poll();
      if (ev == -1) dir = 0;
      else if (ev == 1) dir = 1;
      else if (ev == 2) dir = 2;
      if (in::tapped(BS)) dir = 3;
      if (dir >= 0 && move(dir)) {
        spawn();
        for (int r = 0; r < 4; r++)
          for (int c = 0; c < 4; c++)
            if (g[r][c] >= 11 && !won) {
              won = true;
              ui::notice("2048!", "KEEP GOING", 1500);
            }
        if (!canMove()) over = true;
      }

      clear();
      for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++) {
          int x = c * 12, y = r * 12;
          int e = g[r][c];
          if (!e) { pixel(x + 5, y + 5); continue; }
          char b[16];
          tileLabel(e, b);
          bool solid = e >= 3;
          if (solid) fillRect(x, y, 11, 11);
          else rect(x, y, 11, 11);
          int tw = textWidth(b);
          text(x + (11 - tw) / 2, y + 3, b, 1, !solid);
        }
      text(50, 1, "SC");
      char b[24];
      if (score < 1000) sprintf(b, "%ld", (long)score);
      else if (score < 10000) sprintf(b, "%ld.%ldK", (long)(score / 1000), (long)(score / 100 % 10));
      else sprintf(b, "%ldK", (long)(score / 1000));
      textRight(63, 8, b);
      show();
      if (over) { delay(900); break; }
      delay(15);
    }
    if (!gameOver("2048", score)) return;
  }
}

// ======================================================================= MINES
void runMines() {
  if (!titleCard("MINES", "L/R MOVE  S OPEN", "L+R: FLAG")) return;
  const int CW = 10, CH = 7, NM = 10, X0 = 2, Y0 = 6;
  for (;;) {
    uint8_t mine[CH][CW] = {}, open[CH][CW] = {}, flag[CH][CW] = {}, adj[CH][CW] = {};
    bool placed = false, lost = false, won = false;
    int cur = 0, flags = 0, opened = 0;
    uint32_t t0 = 0;
    auto place = [&](int sr, int sc) {
      int n = 0;
      while (n < NM) {
        int r = rnd() % CH, c = rnd() % CW;
        if (mine[r][c] || (abs(r - sr) <= 1 && abs(c - sc) <= 1)) continue;
        mine[r][c] = 1;
        n++;
      }
      for (int r = 0; r < CH; r++)
        for (int c = 0; c < CW; c++) {
          int k = 0;
          for (int dr = -1; dr <= 1; dr++)
            for (int dc = -1; dc <= 1; dc++) {
              int rr = r + dr, cc = c + dc;
              if (rr >= 0 && rr < CH && cc >= 0 && cc < CW) k += mine[rr][cc];
            }
          adj[r][c] = k;
        }
      placed = true;
      t0 = millis();
    };
    auto reveal = [&](int r0, int c0) {
      static uint8_t stack[CH * CW];
      int sp = 0;
      stack[sp++] = r0 * CW + c0;
      while (sp) {
        int i = stack[--sp], r = i / CW, c = i % CW;
        if (open[r][c] || flag[r][c]) continue;
        open[r][c] = 1;
        opened++;
        if (adj[r][c] || mine[r][c]) continue;
        for (int dr = -1; dr <= 1; dr++)
          for (int dc = -1; dc <= 1; dc++) {
            int rr = r + dr, cc = c + dc;
            if (rr >= 0 && rr < CH && cc >= 0 && cc < CW && !open[rr][cc] && sp < CH * CW) stack[sp++] = rr * CW + cc;
          }
      }
    };
    LRPad pad;
    for (;;) {
      in::update();
      if (quitHeld()) return;
      int ev = pad.poll();
      int r = cur / CW, c = cur % CW;
      if (ev == -1) cur = (cur + CW * CH - 1) % (CW * CH);
      if (ev == 1) cur = (cur + 1) % (CW * CH);
      if (ev == 2 && !open[r][c]) {
        flag[r][c] ^= 1;
        flags += flag[r][c] ? 1 : -1;
      }
      if (in::tapped(BS) && !flag[r][c] && !open[r][c]) {
        if (!placed) place(r, c);
        if (mine[r][c]) lost = true;
        else reveal(r, c);
        if (!lost && opened == CW * CH - NM) won = true;
      }
      int secs = placed ? (millis() - t0) / 1000 : 0;

      clear();
      char b[16];
      sprintf(b, "*%d", NM - flags);
      text(0, 0, b);
      sprintf(b, "%d", secs);
      textRight(63, 0, b);
      for (int rr = 0; rr < CH; rr++)
        for (int cc = 0; cc < CW; cc++) {
          int x = X0 + cc * 6, y = Y0 + rr * 6;
          if (open[rr][cc] || (lost && mine[rr][cc])) {
            if (mine[rr][cc]) { fillCircle(x + 2, y + 2, 2); }
            else if (adj[rr][cc]) {
              char d[2] = {char('0' + adj[rr][cc]), 0};
              text(x + 1, y, d);
            }
          } else if (flag[rr][cc]) {
            rect(x, y, 5, 5);
            pixel(x + 2, y + 2);
          } else fillRect(x, y, 5, 5);
        }
      if ((millis() / 250) % 2 || lost || won) {
        int x = X0 + c * 6 - 1, y = Y0 + r * 6 - 1;
        rect(x, y, 7, 7);
        invertRect(x + 1, y + 1, 5, 5);
      }
      show();
      if (lost || won) { delay(won ? 600 : 1500); break; }
      delay(15);
    }
    bool again = won ? gameOver("mines", max(1, (int)((millis() - t0) / 1000)), true, "SECONDS", "CLEARED!")
                     : gameOver(nullptr, opened, false, "OPENED", "BOOM!");
    if (!again) return;
  }
}

// ======================================================================= SIMON
void runSimon() {
  if (!titleCard("SIMON", "WATCH, THEN", "REPEAT: L S R")) return;
  const int PAD_X[3] = {1, 23, 45};
  static const char* LAB[3] = {"L", "S", "R"};
  for (;;) {
    uint8_t seq[100];
    int len = 0;
    bool fail = false;
    auto draw = [&](int lit, const char* msg) {
      clear();
      for (int i = 0; i < 3; i++) {
        if (i == lit) fillRect(PAD_X[i], 9, 18, 26);
        else rect(PAD_X[i], 9, 18, 26);
        text(PAD_X[i] + 8, 19, LAB[i], 1, i != lit);
      }
      char b[12];
      sprintf(b, "%d", len);
      text(0, 0, b);
      textCentered(40, msg);
      show();
    };
    // wait helper that still lets the player quit
    auto waitMs = [&](uint32_t ms) -> bool {
      uint32_t t = millis();
      while (millis() - t < ms) {
        in::update();
        if (quitHeld()) return false;
        delay(5);
      }
      return true;
    };
    while (!fail && len < 100) {
      seq[len++] = rnd() % 3;
      uint32_t on = max(180, 450 - len * 15), off = max(80, 180 - len * 5);
      draw(-1, "WATCH");
      if (!waitMs(500)) return;
      for (int i = 0; i < len; i++) {
        draw(seq[i], "WATCH");
        if (!waitMs(on)) return;
        draw(-1, "WATCH");
        if (!waitMs(off)) return;
      }
      in::waitAllReleased();
      for (int i = 0; i < len && !fail;) {
        in::update();
        if (quitHeld()) return;
        int hit = in::pressed(BL) ? 0 : in::pressed(BS) ? 1 : in::pressed(BR) ? 2 : -1;
        draw(in::held(BL) ? 0 : in::held(BS) ? 1 : in::held(BR) ? 2 : -1, "YOUR TURN");
        if (hit < 0) { delay(10); continue; }
        if (hit != seq[i]) fail = true;
        i++;
      }
      if (!fail) {
        draw(-1, "GOOD!");
        if (!waitMs(400)) return;
      }
    }
    for (int k = 0; k < 4; k++) {
      clear();
      if (k % 2 == 0) fillRect(0, 0, 64, 48);
      show();
      delay(120);
    }
    if (!gameOver("simon", len - 1, false, "ROUNDS")) return;
  }
}

// ======================================================================= REACTION
void runReaction() {
  if (!titleCard("REACTION", "WAIT FOR GO,", "THEN PRESS ANY")) return;
  const int ROUNDS = 5;
  for (;;) {
    uint32_t times[ROUNDS];
    int round = 0;
    while (round < ROUNDS) {
      // waiting phase
      in::waitAllReleased();
      uint32_t goAt = millis() + rndRange(1500, 4000);
      bool early = false;
      while (millis() < goAt) {
        in::update();
        if (quitHeld()) return;
        if (in::pressed(BL) || in::pressed(BR) || in::pressed(BS)) { early = true; break; }
        clear();
        char b[12];
        sprintf(b, "%d/%d", round + 1, ROUNDS);
        text(0, 0, b);
        textCentered(20, "WAIT...", 2);
        show();
        delay(5);
      }
      if (early) {
        ui::notice("TOO SOON!", "TRY AGAIN", 1000);
        continue;
      }
      // GO!
      clear();
      fillRect(0, 0, 64, 48);
      textCentered(17, "GO!", 3, false);
      show();
      uint32_t t0 = millis();
      for (;;) {
        in::update();
        if (in::pressed(BL) || in::pressed(BR) || in::pressed(BS)) break;
        if (millis() - t0 > 3000) break;
        delay(1);
      }
      uint32_t dt = millis() - t0;
      times[round++] = dt;
      char b[16];
      sprintf(b, "%lu MS", (unsigned long)dt);
      clear();
      textCentered(12, b, 2);
      textCentered(32, dt < 200 ? "LIGHTNING!" : dt < 280 ? "FAST" : dt < 400 ? "OK" : "SLEEPY?");
      show();
      uint32_t t1 = millis();
      while (millis() - t1 < 900) {
        in::update();
        if (quitHeld()) return;
        delay(5);
      }
    }
    uint32_t sum = 0;
    for (int i = 0; i < ROUNDS; i++) sum += times[i];
    if (!gameOver("react", sum / ROUNDS, true, "AVG MS", "RESULTS")) return;
  }
}
