// Flappy, Runner, Breakout, Pong
#include "game.h"

using namespace disp;

static bool overlap(float ax, float ay, float aw, float ah, float bx, float by, float bw, float bh) {
  return ax < bx + bw && ax + aw > bx && ay < by + bh && ay + ah > by;
}

static void scoreBox(long v) {
  char b[12];
  snprintf(b, sizeof(b), "%ld", v);
  int w = textWidth(b) + 2;
  fillRect((W - w) / 2 - 1, 0, w + 1, 7, false);
  textCentered(1, b);
}

// ======================================================================= FLAPPY
void runFlappy() {
  if (!titleCard("FLAPPY", "S: FLAP", "TAP FAST")) return;
  static const uint16_t BIRD[] = {0x7000, 0xE800, 0xF800, 0x7000};
  for (;;) {
    struct Pipe { float x; int gapY; int gap; bool scored; } pipes[3];
    int np = 0;
    float y = 20, vy = -2.0f;
    int score = 0;
    bool restart = false;
    Frame fr;
    for (;;) {
      in::update();
      if (quitHeld()) return;

      if (in::pressed(BS)) vy = -2.0f;
      vy = min(vy + 0.2f, 3.0f);
      y += vy;

      float speed = 1.0f + min(score, 30) * 0.02f;
      for (int i = 0; i < np; i++) pipes[i].x -= speed;
      if (np && pipes[0].x < -8) {
        for (int i = 1; i < np; i++) pipes[i - 1] = pipes[i];
        np--;
      }
      if (np == 0 || pipes[np - 1].x < 64 - 30) {
        int gap = max(14, 20 - score / 5);
        pipes[np++] = {64.0f, rndRange(4, 47 - gap - 4), gap, false};
      }

      bool dead = y < -3 || y > 44;
      for (int i = 0; i < np; i++) {
        Pipe& p = pipes[i];
        if (overlap(12, y, 5, 4, p.x, 0, 7, p.gapY) ||
            overlap(12, y, 5, 4, p.x, p.gapY + p.gap, 7, 48))
          dead = true;
        if (!p.scored && p.x + 7 < 12) { p.scored = true; score++; }
      }

      clear();
      for (int i = 0; i < np; i++) {
        Pipe& p = pipes[i];
        int px = (int)p.x;
        fillRect(px, 0, 7, p.gapY);
        fillRect(px - 1, p.gapY - 2, 9, 2);
        fillRect(px, p.gapY + p.gap, 7, 48);
        fillRect(px - 1, p.gapY + p.gap, 9, 2);
      }
      bitmap(12, (int)y, BIRD, 5, 4);
      scoreBox(score);
      show();
      if (dead) { delay(500); break; }
      fr.wait(33);
    }
    if (restart) continue;
    if (!gameOver("flappy", score)) return;
  }
}

// ======================================================================= RUNNER
void runRunner() {
  if (!titleCard("RUNNER", "S: JUMP", "L: DUCK")) return;
  static const uint16_t DINO_A[] = {0x3C00, 0x2C00, 0x3C00, 0xB000, 0xF800, 0x7000, 0x5000, 0x4000};
  static const uint16_t DINO_B[] = {0x3C00, 0x2C00, 0x3C00, 0xB000, 0xF800, 0x7000, 0x5000, 0x1000};
  static const uint16_t DUCK[] = {0x0700, 0xFD00, 0x7F00, 0x7800, 0x4800};
  static const uint16_t BIRD_A[] = {0x2000, 0x7C00, 0xF800, 0x0000};
  static const uint16_t BIRD_B[] = {0x0000, 0x7C00, 0xF800, 0x2000};
  const int GROUND = 44;
  for (;;) {
    struct Ob { float x; int y, w, h; bool bird; } obs[4];
    int no = 0;
    float dy = 0, vy = 0;  // dy = height above ground (<=0 is up)
    float dist = 0, nextGap = 30;
    uint32_t frame = 0;
    bool restart = false, dead = false;
    Frame fr;
    for (;;) {
      in::update();
      if (quitHeld()) return;
      frame++;

      float speed = min(2.0f + dist / 2500.0f, 4.0f);
      bool onGround = dy >= 0;
      if (onGround && in::pressed(BS)) { vy = -3.4f; onGround = false; }
      vy += 0.28f;
      if (!onGround && in::held(BL)) vy += 0.4f;  // fast fall
      dy += vy;
      if (dy >= 0) { dy = 0; vy = 0; }
      bool duck = dy >= 0 && in::held(BL);

      dist += speed;
      int score = (int)(dist / 6);
      for (int i = 0; i < no; i++) obs[i].x -= speed;
      if (no && obs[0].x < -8) {
        for (int i = 1; i < no; i++) obs[i - 1] = obs[i];
        no--;
      }
      nextGap -= speed;
      if (nextGap <= 0 && no < 4) {
        Ob o;
        o.x = 66;
        o.bird = score > 80 && rnd() % 4 == 0;
        if (o.bird) {
          o.w = 6; o.h = 4; o.y = rndRange(33, 34);
        } else {
          o.w = rndRange(3, 5); o.h = rndRange(5, 9); o.y = GROUND - o.h;
        }
        obs[no++] = o;
        nextGap = rndRange(38, 80) + speed * 6;
      }

      // dino hitbox (1px forgiveness)
      int dx = 6;
      int dh = duck ? 5 : 8, dw = duck ? 8 : 6;
      float top = GROUND - dh + dy;
      for (int i = 0; i < no; i++)
        if (overlap(dx + 1, top + 1, dw - 2, dh - 1, obs[i].x, obs[i].y, obs[i].w, obs[i].h)) dead = true;

      clear();
      hline(0, GROUND, 64);
      int off = (int)dist;
      for (int i = 0; i < 9; i++) {
        int gx = ((i * 23 - off) % 64 + 64) % 64;
        pixel(gx, GROUND + 2 + (i % 2));
      }
      if (duck) bitmap(dx, GROUND - 5, DUCK, 8, 5);
      else bitmap(dx, (int)top, (dy < 0 || (frame / 4) % 2) ? DINO_A : DINO_B, 6, 8);
      for (int i = 0; i < no; i++) {
        Ob& o = obs[i];
        if (o.bird) bitmap((int)o.x, o.y, (frame / 6) % 2 ? BIRD_A : BIRD_B, 6, 4);
        else {
          fillRect((int)o.x + o.w / 2 - (o.w > 3 ? 1 : 0), o.y, o.w > 3 ? 2 : 1, o.h);
          if (o.w > 3) {  // arms
            vline((int)o.x, o.y + 2, 2);
            vline((int)o.x + o.w - 1, o.y + 1, 2);
          } else fillRect((int)o.x, o.y + 1, o.w, o.h - 1);
        }
      }
      numberRight(63, 1, score);
      show();
      if (dead) { delay(500); break; }
      fr.wait(33);
    }
    if (restart) continue;
    if (!gameOver("runner", (int)(dist / 6))) return;
  }
}

// ======================================================================= BREAKOUT
// Levels: 6 rows x 8 columns. '1' = normal, '2' = two hits, '#' = unbreakable, '.' = empty.
static const char* const BREAKOUT_LEVELS[][6] = {
    {"11111111", "11111111", "11111111", "11111111", "........", "........"},
    {"...11...", "..1111..", ".111111.", "11111111", "22222222", "........"},
    {"1.1.1.1.", ".2.2.2.2", "1.1.1.1.", ".2.2.2.2", "1.1.1.1.", "........"},
    {"22222222", "1......1", "1.2222.1", "1.2..2.1", "1......1", "11111111"},
    {".2.11.2.", "22222222", "2.2222.2", "..2..2..", ".22..22.", "........"},
    {"22222222", "##.##.##", "11111111", "11111111", "........", "........"},
    {"...22...", "..2112..", ".211112.", "..2112..", "...22...", "........"},
    {"2#2222#2", "21111112", "2#1221#2", "21111112", "22222222", "........"},
};
static const int BREAKOUT_NLEV = sizeof(BREAKOUT_LEVELS) / sizeof(BREAKOUT_LEVELS[0]);

void runBreakout() {
  if (!titleCard("BREAKOUT", "L/R: MOVE", "S: LAUNCH")) return;
  const int COLS = 8, ROWS = 6, PW = 12, PY = 45;
  for (;;) {
    uint8_t hp[ROWS][COLS];  // 0 empty, 1-2 hits left, 9 unbreakable
    int lives = 3, score = 0, level = 0, left = 0;
    float px = 26, bx = 0, by = 0, vx = 0, vy = 0, speed = 0;
    bool stuck = true, restart = false;
    auto loadLevel = [&]() {
      left = 0;
      for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < COLS; c++) {
          char ch = BREAKOUT_LEVELS[level % BREAKOUT_NLEV][r][c];
          hp[r][c] = ch == '1' ? 1 : ch == '2' ? 2 : ch == '#' ? 9 : 0;
          if (hp[r][c] && hp[r][c] != 9) left++;
        }
      stuck = true;
    };
    auto brickAt = [&](float x, float y, int& r, int& c) -> bool {
      const float cx[4] = {x, x + 1.9f, x, x + 1.9f}, cy[4] = {y, y, y + 1.9f, y + 1.9f};
      for (int k = 0; k < 4; k++) {
        if (cy[k] < 8) continue;
        int yy = (int)cy[k] - 8;
        int rr = yy / 4, cc = (int)cx[k] / 8;
        if (rr < ROWS && cc >= 0 && cc < COLS && hp[rr][cc] && (yy % 4) < 3 && ((int)cx[k] % 8) < 7) {
          r = rr; c = cc;
          return true;
        }
      }
      return false;
    };
    auto hitBrick = [&](int r, int c) {
      if (hp[r][c] == 9) return;
      if (--hp[r][c] == 0) { left--; score += 10 + level * 2; }
      else score += 5;
    };
    loadLevel();
    Frame fr;
    for (;;) {
      in::update();
      if (quitHeld()) return;

      if (in::held(BL)) px -= 2.2f;
      if (in::held(BR)) px += 2.2f;
      px = constrain(px, 0.0f, (float)(W - PW));

      if (stuck) {
        bx = px + PW / 2 - 1;
        by = PY - 2;
        if (in::pressed(BS)) {
          stuck = false;
          speed = min(1.3f + level * 0.12f, 2.2f);
          vx = (rnd() % 2 ? 1 : -1) * speed * 0.5f;
          vy = -sqrtf(speed * speed - vx * vx);
        }
      } else {
        int r, c;
        bx += vx;
        if (bx < 0) { bx = 0; vx = fabsf(vx); }
        if (bx > W - 2) { bx = W - 2; vx = -fabsf(vx); }
        if (brickAt(bx, by, r, c)) { hitBrick(r, c); vx = -vx; bx += vx; }
        by += vy;
        if (by < 7) { by = 7; vy = fabsf(vy); }
        if (brickAt(bx, by, r, c)) {
          hitBrick(r, c);
          vy = -vy;
          by += vy;
          speed = min(speed + 0.015f, 2.6f);
        }
        if (vy > 0 && by + 2 >= PY && by + 2 <= PY + 3.5f && bx + 2 > px && bx < px + PW) {
          float rel = constrain(((bx + 1) - (px + PW / 2.0f)) / (PW / 2.0f), -1.0f, 1.0f);
          vx = speed * rel * 0.8f;
          vy = -sqrtf(speed * speed - vx * vx);
          by = PY - 2;
        }
        if (by > H) {
          lives--;
          stuck = true;
          if (lives <= 0) {
            clear();
            textCentered(20, "NO BALLS LEFT");
            show();
            delay(800);
            break;
          }
        }
        if (left == 0) {
          level++;
          if (level % 3 == 0 && lives < 5) lives++;  // bonus ball every 3 levels
          loadLevel();
          char b[24];
          snprintf(b, sizeof(b), "LEVEL %d", level + 1);
          clear();
          textCentered(16, b, 1);
          if (level % BREAKOUT_NLEV == 0) textCentered(26, "FASTER!");
          show();
          delay(1000);
        }
      }

      clear();
      number(0, 0, score);
      char lv[16];
      snprintf(lv, sizeof(lv), "L%d", level + 1);
      textCentered(0, lv);
      for (int i = 0; i < lives; i++) fillRect(63 - i * 4 - 2, 1, 3, 3);
      hline(0, 6, 64);
      for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < COLS; c++) {
          int x = c * 8, y = 8 + r * 4;
          if (hp[r][c] == 1) rect(x, y, 7, 3);
          else if (hp[r][c] == 2) fillRect(x, y, 7, 3);
          else if (hp[r][c] == 9) {
            fillRect(x, y, 7, 3);
            for (int k = 1; k < 7; k += 2) pixel(x + k, y + 1, false);
          }
        }
      fillRect((int)px, PY, PW, 2);
      fillRect((int)bx, (int)by, 2, 2);
      show();
      fr.wait(25);
    }
    if (restart) continue;
    if (!gameOver("breakout", score)) return;
  }
}

// ======================================================================= PONG
void runPong() {
  if (!titleCard("PONG", "L/R: MOVE", "FIRST TO 7")) return;
  const int PW = 12;
  for (;;) {
    float px = 26, cx = 26, bx, by, vx, vy, speed;
    int me = 0, cpu = 0, returns = 0, serveWait = 40;
    bool restart = false, serveDown = true;
    auto serve = [&]() {
      bx = 31; by = 23; speed = 1.2f;
      vx = (rnd() % 2 ? 1 : -1) * 0.6f;
      vy = serveDown ? speed : -speed;
      serveWait = 40;
    };
    serve();
    Frame fr;
    for (;;) {
      in::update();
      if (quitHeld()) return;

      if (in::held(BL)) px -= 2.0f;
      if (in::held(BR)) px += 2.0f;
      px = constrain(px, 0.0f, (float)(W - PW));

      // CPU: tracks the ball when it is heading its way, otherwise drifts to the middle.
      float cpuMax = 1.0f + me * 0.08f;
      float target = vy < 0 && by < 34 ? bx + 1 - PW / 2.0f : (W - PW) / 2.0f;
      cx += constrain(target - cx, -cpuMax, cpuMax);
      cx = constrain(cx, 0.0f, (float)(W - PW));

      if (serveWait > 0) serveWait--;
      else {
        bx += vx; by += vy;
        if (bx < 0) { bx = 0; vx = fabsf(vx); }
        if (bx > W - 2) { bx = W - 2; vx = -fabsf(vx); }
        // player paddle (bottom, y=45)
        if (vy > 0 && by + 2 >= 45 && by + 2 <= 48.5f && bx + 2 > px && bx < px + PW) {
          speed = min(speed + 0.06f, 2.6f);
          float rel = constrain(((bx + 1) - (px + PW / 2.0f)) / (PW / 2.0f), -1.0f, 1.0f);
          vx = speed * rel * 0.75f;
          vy = -sqrtf(speed * speed - vx * vx);
          by = 43;
          returns++;
        }
        // cpu paddle (top, y=1)
        if (vy < 0 && by <= 3 && by >= -0.5f && bx + 2 > cx && bx < cx + PW) {
          float rel = constrain(((bx + 1) - (cx + PW / 2.0f)) / (PW / 2.0f), -1.0f, 1.0f);
          vx = speed * rel * 0.75f;
          vy = sqrtf(speed * speed - vx * vx);
          by = 3;
        }
        if (by > H) { cpu++; serveDown = false; serve(); }
        if (by < -2) { me++; serveDown = true; serve(); }
      }

      clear();
      for (int x = 0; x < 64; x += 4) pixel(x, 24);
      number(1, 16, cpu);
      number(1, 27, me);
      fillRect((int)cx, 1, PW, 2);
      fillRect((int)px, 45, PW, 2);
      if (serveWait == 0 || (serveWait / 5) % 2) fillRect((int)bx, (int)by, 2, 2);
      show();
      if (me >= 7 || cpu >= 7) {
        delay(300);
        clear();
        textCentered(18, me >= 7 ? "YOU WIN!" : "CPU WINS", 1);
        show();
        delay(1200);
        break;
      }
      fr.wait(25);
    }
    if (restart) continue;
    int score = me * 10 + returns + (me >= 7 ? (7 - cpu) * 20 : 0);
    if (!gameOver("pong", score)) return;
  }
}
