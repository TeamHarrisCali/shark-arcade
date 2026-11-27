// Snake, Invaders, Blocks, Life
#include "game.h"

using namespace disp;

// ======================================================================= SNAKE
void runSnake() {
  if (!titleCard("SNAKE", "L: TURN LEFT", "R: TURN RIGHT")) return;
  const int CW = 31, CH = 20;  // 2px cells inside a border at y=6
  static uint8_t occ[CH][CW];
  static uint16_t body[CW * CH];  // ring buffer of y*CW+x
  for (;;) {
    memset(occ, 0, sizeof(occ));
    int head = 0, len = 3, dir = 0;  // 0=right 1=down 2=left 3=up
    int turns[2], nTurns = 0;
    for (int i = 0; i < len; i++) {
      int x = 8 + i, y = 10;
      body[(head + i) % (CW * CH)] = y * CW + x;
      occ[y][x] = 1;
    }
    head = len - 1;  // index of head in ring
    int tail = 0;
    int fx, fy;
    auto placeFood = [&]() {
      do { fx = rnd() % CW; fy = rnd() % CH; } while (occ[fy][fx]);
    };
    placeFood();
    int score = 0;
    bool restart = false, dead = false;
    uint32_t lastStep = millis();
    Frame fr;
    for (;;) {
      in::update();
      if (quitHeld()) return;
      if (in::pressed(BL) && nTurns < 2) turns[nTurns++] = 3;
      if (in::pressed(BR) && nTurns < 2) turns[nTurns++] = 1;

      uint32_t interval = max(70, 170 - score * 4);
      if (millis() - lastStep >= interval) {
        lastStep = millis();
        if (nTurns) {
          dir = (dir + turns[0]) % 4;
          turns[0] = turns[1];
          nTurns--;
        }
        int hx = body[head] % CW, hy = body[head] / CW;
        static const int DX[] = {1, 0, -1, 0}, DY[] = {0, 1, 0, -1};
        hx += DX[dir]; hy += DY[dir];
        bool eat = hx == fx && hy == fy;
        if (!eat) {  // move tail first so you can chase it
          int t = body[tail];
          occ[t / CW][t % CW] = 0;
          tail = (tail + 1) % (CW * CH);
        }
        if (hx < 0 || hy < 0 || hx >= CW || hy >= CH || occ[hy][hx]) dead = true;
        else {
          head = (head + 1) % (CW * CH);
          body[head] = hy * CW + hx;
          occ[hy][hx] = 1;
          if (eat) {
            score++;
            len++;
            if (len >= CW * CH) dead = true;
            else placeFood();
          }
        }
      }

      clear();
      number(1, 0, score);
      rect(0, 6, 64, 42);
      for (int i = tail;; i = (i + 1) % (CW * CH)) {
        int c = body[i];
        fillRect(1 + (c % CW) * 2, 7 + (c / CW) * 2, 2, 2);
        if (i == head) break;
      }
      if ((millis() / 150) % 3) fillRect(1 + fx * 2, 7 + fy * 2, 2, 2);
      show();
      if (dead) { delay(600); break; }
      fr.wait(16);
    }
    if (restart) continue;
    if (!gameOver("snake", score)) return;
  }
}

// ======================================================================= INVADERS
void runInvaders() {
  if (!titleCard("INVADERS", "L/R: MOVE", "S: FIRE")) return;
  static const uint16_t AL_A[] = {0x5000, 0xF800, 0xA800, 0x5000};
  static const uint16_t AL_B[] = {0x5000, 0xF800, 0xA800, 0x8800};
  static const uint16_t SHIP[] = {0x1000, 0x7C00, 0xFE00};
  const int AC = 6, AR = 3;
  for (;;) {
    bool alive[AR][AC];
    int score = 0, lives = 3, wave = 0;
    float shipX = 28;
    int ox, oy, dx, stepTimer, animFrame = 0;
    struct Shot { float x, y; bool on; } pshot = {0, 0, false}, ashots[3];
    bool restart = false, over = false;
    auto newWave = [&]() {
      for (int r = 0; r < AR; r++)
        for (int c = 0; c < AC; c++) alive[r][c] = true;
      ox = 4; oy = 8 + min(wave, 5) * 2; dx = 1; stepTimer = 0;
      pshot.on = false;
      for (auto& s : ashots) s.on = false;
    };
    newWave();
    Frame fr;
    for (;;) {
      in::update();
      if (quitHeld()) return;

      if (in::held(BL)) shipX -= 1.5f;
      if (in::held(BR)) shipX += 1.5f;
      shipX = constrain(shipX, 0.0f, 57.0f);
      if (in::pressed(BS) && !pshot.on) pshot = {shipX + 3, 42, true};
      if (pshot.on && (pshot.y -= 3) < 6) pshot.on = false;

      // formation bounds
      int count = 0, minC = AC, maxC = -1, maxR = -1;
      for (int r = 0; r < AR; r++)
        for (int c = 0; c < AC; c++)
          if (alive[r][c]) { count++; minC = min(minC, c); maxC = max(maxC, c); maxR = max(maxR, r); }
      if (count == 0) {
        wave++;
        score += 50;
        clear();
        textCentered(18, "WAVE");
        number(38, 18, wave + 1);
        show();
        delay(900);
        newWave();
        continue;
      }
      if (++stepTimer >= 1 + count / 3) {
        stepTimer = 0;
        animFrame ^= 1;
        int left = ox + minC * 8 + dx, right = ox + maxC * 8 + 5 + dx;
        if (left < 0 || right > 64) { dx = -dx; oy += 2; }
        else ox += dx;
      }
      if (oy + maxR * 6 + 4 >= 42) over = true;

      // player shot vs aliens
      if (pshot.on) {
        for (int r = 0; r < AR && pshot.on; r++)
          for (int c = 0; c < AC && pshot.on; c++) {
            int axp = ox + c * 8, ayp = oy + r * 6;
            if (alive[r][c] && pshot.x >= axp && pshot.x < axp + 5 && pshot.y < ayp + 4 && pshot.y + 3 > ayp) {
              alive[r][c] = false;
              pshot.on = false;
              score += (AR - r) * 10;
            }
          }
      }
      // aliens fire from the bottom of a random column
      int fireChance = max(12, 40 - wave * 4);
      if (rnd() % fireChance == 0) {
        int c = rnd() % AC;
        for (int r = AR - 1; r >= 0; r--)
          if (alive[r][c]) {
            for (auto& s : ashots)
              if (!s.on) { s = {(float)(ox + c * 8 + 2), (float)(oy + r * 6 + 4), true}; break; }
            break;
          }
      }
      bool hit = false;
      for (auto& s : ashots) {
        if (!s.on) continue;
        s.y += 1.2f + wave * 0.1f;
        if (s.y > 47) s.on = false;
        else if (s.y + 2 >= 44 && s.x >= shipX && s.x < shipX + 7) { s.on = false; hit = true; }
      }

      clear();
      number(0, 0, score);
      for (int i = 0; i < lives; i++) fillRect(62 - i * 4, 1, 2, 3);
      for (int r = 0; r < AR; r++)
        for (int c = 0; c < AC; c++)
          if (alive[r][c]) bitmap(ox + c * 8, oy + r * 6, animFrame ? AL_A : AL_B, 5, 4);
      bitmap((int)shipX, 44, SHIP, 7, 3);
      if (pshot.on) vline((int)pshot.x, (int)pshot.y, 3);
      for (auto& s : ashots)
        if (s.on) { pixel((int)s.x, (int)s.y); pixel((int)s.x + ((int)s.y % 2), (int)s.y + 1); }
      show();

      if (hit) {
        lives--;
        for (int i = 0; i < 6; i++) {
          invertRect((int)shipX - 1, 43, 9, 5);
          show();
          delay(80);
        }
        for (auto& s : ashots) s.on = false;
        if (lives <= 0) over = true;
      }
      if (over) { delay(500); break; }
      fr.wait(33);
    }
    if (restart) continue;
    if (!gameOver("invaders", score)) return;
  }
}

// ======================================================================= BLOCKS
// Piece rotations as 4x4 masks, bit 15 = row 0 col 0.
static const uint16_t PIECES[7][4] = {
    {0x0F00, 0x2222, 0x00F0, 0x4444},  // I
    {0x44C0, 0x8E00, 0x6440, 0x0E20},  // J
    {0x4460, 0x0E80, 0xC440, 0x2E00},  // L
    {0xCC00, 0xCC00, 0xCC00, 0xCC00},  // O
    {0x06C0, 0x8C40, 0x6C00, 0x4620},  // S
    {0x0E40, 0x4C40, 0x4E00, 0x4640},  // T
    {0x0C60, 0x4C80, 0xC600, 0x2640},  // Z
};

void runBlocks() {
  if (!titleCard("BLOCKS", "L/R MOVE S TURN", "L+R: DROP")) return;
  const int BW = 10, BH = 16, CELL = 3, BX = 1;
  static uint8_t board[BH][BW];
  for (;;) {
    memset(board, 0, sizeof(board));
    int piece = rnd() % 7, next = rnd() % 7, rot = 0, px = 3, py = 0;
    int score = 0, lines = 0, gravity = 0;
    bool restart = false, over = false, bothPrev = false;
    auto fits = [&](int p, int r, int x, int y) -> bool {
      uint16_t m = PIECES[p][r];
      for (int i = 0; i < 16; i++)
        if (m & (0x8000 >> i)) {
          int cx = x + i % 4, cy = y + i / 4;
          if (cx < 0 || cx >= BW || cy >= BH) return false;
          if (cy >= 0 && board[cy][cx]) return false;
        }
      return true;
    };
    auto drawPiece = [&](int p, int r, int x0, int y0, int cell, bool solid) {
      uint16_t m = PIECES[p][r];
      for (int i = 0; i < 16; i++)
        if (m & (0x8000 >> i)) {
          int x = x0 + (i % 4) * cell, y = y0 + (i / 4) * cell;
          if (solid) fillRect(x, y, cell, cell);
          else rect(x, y, cell, cell);
        }
    };
    Frame fr;
    for (;;) {
      in::update();
      if (quitHeld()) return;

      int level = lines / 10;
      bool both = in::held(BL) && in::held(BR);
      bool hardDrop = both && !bothPrev;
      bothPrev = both;
      if (!both) {
        if (in::repeat(BL) && fits(piece, rot, px - 1, py)) px--;
        if (in::repeat(BR) && fits(piece, rot, px + 1, py)) px++;
      }
      if (in::pressed(BS)) {
        int nr = (rot + 1) % 4;
        static const int KICKS[] = {0, -1, 1, -2, 2};
        for (int k : KICKS)
          if (fits(piece, nr, px + k, py)) { rot = nr; px += k; break; }
      }
      if (hardDrop) {
        while (fits(piece, rot, px, py + 1)) { py++; score += 2; }
        gravity = 1000;  // lock right away
      }
      int interval = max(2, 24 - level * 2);
      if (++gravity >= interval) {
        gravity = 0;
        if (fits(piece, rot, px, py + 1)) {
          py++;
        } else {
          // lock
          uint16_t m = PIECES[piece][rot];
          for (int i = 0; i < 16; i++)
            if (m & (0x8000 >> i)) {
              int cy = py + i / 4;
              if (cy < 0) over = true;
              else board[cy][px + i % 4] = 1;
            }
          int cleared = 0;
          for (int y = BH - 1; y >= 0; y--) {
            bool full = true;
            for (int x = 0; x < BW; x++) full &= board[y][x] != 0;
            if (full) {
              cleared++;
              for (int yy = y; yy > 0; yy--) memcpy(board[yy], board[yy - 1], BW);
              memset(board[0], 0, BW);
              y++;  // re-check this row
            }
          }
          static const int PTS[] = {0, 40, 100, 300, 1200};
          score += PTS[cleared] * (level + 1);
          lines += cleared;
          piece = next;
          next = rnd() % 7;
          rot = 0; px = 3; py = 0;
          if (!fits(piece, rot, px, py)) over = true;
        }
      }

      clear();
      vline(0, 0, 48);
      vline(BX + BW * CELL, 0, 48);
      for (int y = 0; y < BH; y++)
        for (int x = 0; x < BW; x++)
          if (board[y][x]) rect(BX + x * CELL, y * CELL, CELL, CELL);
      if (!over) drawPiece(piece, rot, BX + px * CELL, py * CELL, CELL, true);
      text(35, 0, "SCORE");
      numberRight(63, 7, score);
      text(35, 15, "LINES");
      numberRight(63, 22, lines);
      text(35, 30, "NEXT");
      drawPiece(next, 0, 40, 37, 2, true);
      show();
      if (over) { delay(700); break; }
      fr.wait(33);
    }
    if (restart) continue;
    if (!gameOver("blocks", score)) return;
  }
}

// ======================================================================= LIFE
void runLife() {
  if (!titleCard("LIFE", "L/R: SPEED", "S: NEW SEED")) return;
  const int GW = 32, GH = 24;
  static uint8_t g[GH][GW], n[GH][GW];
  auto seed = [&]() {
    for (int y = 0; y < GH; y++)
      for (int x = 0; x < GW; x++) g[y][x] = rnd() % 100 < 30;
  };
  seed();
  int speed = 3;  // 0..5
  static const int DELAY[] = {400, 250, 150, 90, 50, 20};
  uint32_t last = 0, gen = 0, stable = 0, lastPop = 0, showSpeedUntil = 0;
  for (;;) {
    in::update();
    if (quitHeld()) return;
    if (!(in::held(BL) && in::held(BR))) {
      if (in::pressed(BL) && speed > 0) { speed--; showSpeedUntil = millis() + 800; }
      if (in::pressed(BR) && speed < 5) { speed++; showSpeedUntil = millis() + 800; }
    }
    if (in::pressed(BS)) { seed(); gen = 0; stable = 0; }

    if (millis() - last >= (uint32_t)DELAY[speed]) {
      last = millis();
      uint32_t pop = 0;
      for (int y = 0; y < GH; y++)
        for (int x = 0; x < GW; x++) {
          int c = 0;
          for (int dy = -1; dy <= 1; dy++)
            for (int dx = -1; dx <= 1; dx++)
              if (dx || dy) c += g[(y + dy + GH) % GH][(x + dx + GW) % GW];
          n[y][x] = c == 3 || (c == 2 && g[y][x]);
          pop += n[y][x];
        }
      memcpy(g, n, sizeof(g));
      gen++;
      // reseed when the world dies out or settles down
      stable = pop == lastPop ? stable + 1 : 0;
      lastPop = pop;
      if (pop == 0 || stable > 40) { seed(); gen = 0; stable = 0; }
    }

    clear();
    for (int y = 0; y < GH; y++)
      for (int x = 0; x < GW; x++)
        if (g[y][x]) fillRect(x * 2, y * 2, 2, 2);
    if (millis() < showSpeedUntil) {
      fillRect(14, 18, 36, 11, false);
      rect(14, 18, 36, 11);
      text(17, 21, "SPEED");
      number(41, 21, speed + 1);
    }
    show();
    delay(10);
  }
}
