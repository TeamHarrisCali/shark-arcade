// Screensavers and the boot animation.
#include "ui.h"

using namespace disp;

const char* const SAVER_NAMES[] = {"OFF", "RANDOM", "SHARK", "STARS", "MATRIX", "BOUNCE", "PIPES", "CLOCK", "LIFE"};

// 16x8 shark facing right
static const uint16_t SHARK[] = {0x0600, 0x0E00, 0x8F00, 0xDFF8, 0x7FFE, 0xDFFC, 0x8700, 0x0200};

static void sprite(int x, int y, const uint16_t* rows, int w, int h, bool mirror, bool on = true) {
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++)
      if (rows[j] & (0x8000 >> i)) pixel(mirror ? x + w - 1 - i : x + i, y + j, on);
}

static void drawShark(int x, int y, bool left) {
  sprite(x, y, SHARK, 16, 8, left);
  pixel(left ? x + 4 : x + 11, y + 4, false);  // eye
}

// Returns true when the saver should stop (button or auto sleep).
static bool saverDone() {
  in::update();
  if (in::anyPressed()) return true;
  if (hw.sleepMin && !hwcfg::usbConnected() && millis() - in::lastActivity() > (uint32_t)hw.sleepMin * 60000) {
    hwcfg::sleepNow();
    return true;
  }
  return false;
}

// ---------------------------------------------------------------- SHARK
static void saverShark() {
  float sx = -16, sy = 18, dir = 1, speed = 0.6f;
  struct Bubble { float x, y; bool on; } bub[8] = {};
  uint32_t t = 0;
  while (!saverDone()) {
    t++;
    sx += dir * speed;
    sy += sinf(t * 0.05f) * 0.15f;
    if (sx > 70 || sx < -22) {
      dir = (rnd() % 2) ? 1 : -1;
      sx = dir > 0 ? -18 : 66;
      sy = rndRange(6, 26);
      speed = 0.4f + (rnd() % 5) * 0.15f;
    }
    if (rnd() % 25 == 0)
      for (auto& b : bub)
        if (!b.on) { b = {(float)rndRange(2, 61), 46, true}; break; }
    clear();
    for (auto& b : bub) {
      if (!b.on) continue;
      b.y -= 0.5f;
      b.x += sinf((b.y + t) * 0.2f) * 0.3f;
      if (b.y < 0) b.on = false;
      else circle((int)b.x, (int)b.y, b.y < 20 ? 2 : 1);
    }
    for (int k = 0; k < 5; k++) {  // seaweed
      int bx = 6 + k * 13;
      for (int y = 47; y > 36 + (k % 3) * 2; y--) pixel(bx + (int)(sinf(y * 0.5f + t * 0.06f + k) * 1.5f), y);
    }
    drawShark((int)sx, (int)sy, dir < 0);
    show();
    delay(30);
  }
}

// ---------------------------------------------------------------- STARS
static void saverStars() {
  struct Star { float x, y, z; } s[48];
  for (auto& st : s) st = {(float)rndRange(-500, 500), (float)rndRange(-400, 400), (float)rndRange(10, 100)};
  while (!saverDone()) {
    clear();
    for (auto& st : s) {
      st.z -= 1.2f;
      if (st.z < 2) st = {(float)rndRange(-500, 500), (float)rndRange(-400, 400), 100};
      int px = 32 + (int)(st.x / st.z), py = 24 + (int)(st.y / st.z);
      if (px < 0 || px > 63 || py < 0 || py > 47) { st.z = 0; continue; }
      if (st.z < 25) fillRect(px, py, 2, 2);
      else pixel(px, py);
    }
    show();
    delay(30);
  }
}

// ---------------------------------------------------------------- MATRIX
static void saverMatrix() {
  const int COLS = 16;
  float head[COLS], speed[COLS];
  char ch[COLS][8];
  for (int c = 0; c < COLS; c++) {
    head[c] = -rndRange(0, 40);
    speed[c] = 0.3f + (rnd() % 6) * 0.1f;
    for (int k = 0; k < 8; k++) ch[c][k] = 33 + rnd() % 58;
  }
  while (!saverDone()) {
    clear();
    for (int c = 0; c < COLS; c++) {
      head[c] += speed[c];
      if (head[c] > 48 + 36) { head[c] = -rndRange(0, 20); speed[c] = 0.3f + (rnd() % 6) * 0.1f; }
      int hy = (int)head[c];
      for (int k = 0; k < 6; k++) {
        int y = hy - k * 6;
        if (y < -5 || y > 47) continue;
        if (k > 2 && (c + k) % 2) continue;  // thinner trail
        if (rnd() % 20 == 0) ch[c][k] = 33 + rnd() % 58;
        char s[2] = {ch[c][k], 0};
        text(c * 4, y, s);
      }
    }
    show();
    delay(40);
  }
}

// ---------------------------------------------------------------- BOUNCE
static void saverBounce() {
  float x = 10, y = 10, vx = 0.7f, vy = 0.5f;
  const char* word = "SHARK";
  int w = textWidth(word, 2) + 4, h = 14;
  bool inv = false;
  while (!saverDone()) {
    x += vx; y += vy;
    bool hitX = false, hitY = false;
    if (x < 0 || x + w > 64) { vx = -vx; x += vx; hitX = true; }
    if (y < 0 || y + h > 48) { vy = -vy; y += vy; hitY = true; }
    if (hitX || hitY) inv = !inv;
    clear();
    if (inv) fillRect((int)x, (int)y, w, h);
    else rect((int)x, (int)y, w, h);
    text((int)x + 2, (int)y + 2, word, 2, !inv);
    show();
    delay(30);
  }
}

// ---------------------------------------------------------------- PIPES
static void saverPipes() {
  int x = 32, y = 24, dir = 0, len = 0;
  static const int DX[] = {2, 0, -2, 0}, DY[] = {0, 2, 0, -2};
  clear();
  while (!saverDone()) {
    for (int k = 0; k < 2; k++) {
      if (rnd() % 6 == 0) {
        int nd = (dir + (rnd() % 2 ? 1 : 3)) % 4;
        fillRect(x - 1, y - 1, 3, 3);  // joint
        dir = nd;
      }
      int nx = x + DX[dir], ny = y + DY[dir];
      if (nx < 1 || nx > 62 || ny < 1 || ny > 46) {
        dir = (dir + 2) % 4;
        continue;
      }
      line(x, y, nx, ny);
      x = nx; y = ny;
      if (++len > 500) { clear(); len = 0; x = rndRange(4, 60); y = rndRange(4, 44); }
    }
    show();
    delay(25);
  }
}

// ---------------------------------------------------------------- CLOCK
static void saverClock() {
  float x = 3, y = 14, vx = 0.15f, vy = 0.1f;
  while (!saverDone()) {
    char b[8];
    ui::clk::format(b);
    int w = textWidth(b, 3), h = 15;
    x += vx; y += vy;
    if (x < 0 || x + w > 64) vx = -vx;
    if (y < 0 || y + h + 8 > 48) vy = -vy;
    clear();
    text((int)x, (int)y, b, 3);
    if (ui::clk::valid() && ui::clk::second() % 2) fillRect((int)x + 27, (int)y + 3, 3, 9, false);  // blink colon
    int pct = hwcfg::batteryPercent();
    if (pct >= 0) {
      char p[16];
      snprintf(p, sizeof(p), "%d%%", pct);
      text((int)x, (int)y + h + 3, p);
    } else if (!ui::clk::valid()) text((int)x, (int)y + h + 3, "SET CLOCK");
    show();
    delay(50);
  }
}

// ---------------------------------------------------------------- LIFE
static void saverLife() {
  const int GW = 32, GH = 24;
  static uint8_t g[GH][GW], n[GH][GW];
  auto seed = [&]() { for (int yy = 0; yy < GH; yy++) for (int xx = 0; xx < GW; xx++) g[yy][xx] = rnd() % 100 < 30; };
  seed();
  uint32_t last = 0, stable = 0, lastPop = 0;
  while (!saverDone()) {
    if (millis() - last > 120) {
      last = millis();
      uint32_t pop = 0;
      for (int yy = 0; yy < GH; yy++)
        for (int xx = 0; xx < GW; xx++) {
          int c = 0;
          for (int dy = -1; dy <= 1; dy++)
            for (int dx = -1; dx <= 1; dx++)
              if (dx || dy) c += g[(yy + dy + GH) % GH][(xx + dx + GW) % GW];
          n[yy][xx] = c == 3 || (c == 2 && g[yy][xx]);
          pop += n[yy][xx];
        }
      memcpy(g, n, sizeof(g));
      stable = pop == lastPop ? stable + 1 : 0;
      lastPop = pop;
      if (pop == 0 || stable > 40) { seed(); stable = 0; }
    }
    clear();
    for (int yy = 0; yy < GH; yy++)
      for (int xx = 0; xx < GW; xx++)
        if (g[yy][xx]) fillRect(xx * 2, yy * 2, 2, 2);
    show();
    delay(20);
  }
}

void runScreensaver(int style) {
  switch (style) {
    case 2: saverShark(); break;
    case 3: saverStars(); break;
    case 4: saverMatrix(); break;
    case 5: saverBounce(); break;
    case 6: saverPipes(); break;
    case 7: saverClock(); break;
    default: saverLife(); break;
  }
}

// ---------------------------------------------------------------- boot animation
void bootAnimation() {
  uint32_t t0 = millis();
  const char* sub = "ARCADE";
  for (;;) {
    in::update();
    uint32_t t = millis() - t0;
    if (t > 2600 || (t > 200 && in::anyPressed())) break;
    clear();
    int f = t / 25;
    // waves
    for (int x = 0; x < 64; x++) {
      int wy = 40 + (int)(sinf((x + f * 1.5f) * 0.25f) * 1.5f);
      pixel(x, wy);
      if ((x + f) % 7 == 0) pixel(x, wy + 3);
    }
    // shark crosses 0..1300 ms, revealing the title behind it
    int sx = -18 + (int)(t * 100 / 1300);
    int sy = 4 + (int)(sinf(t * 0.008f) * 1.5f);
    text(4, 4, "SHARK", 2);
    if (t < 1300) fillRect(max(0, sx + 6), 0, 64, 16, false);
    if (t < 1500) drawShark(sx, sy, false);
    // "ARCADE" letters drop in one by one
    for (int i = 0; i < 6; i++) {
      int start = 1200 + i * 120;
      if ((int)t < start) continue;
      float k = min(1.0f, (t - start) / 250.0f);
      int y = 20 + (int)(-18 * (1 - k) * (1 - k)) + (k > 0.85f ? (int)((1 - k) * 8) : 0);
      char c[2] = {sub[i], 0};
      text(9 + i * 8, y, c, 2);
    }
    // sparkle when done
    if (t > 2100) {
      int s = (t / 80) % 4;
      pixel(60 - s, 3 + s); pixel(60 + s, 3 + s); pixel(60, 3 + s * 2); pixel(60, 3);
    }
    show();
    delay(20);
  }
  in::waitAllReleased();
}
