#include "display.h"
#include <Wire.h>

namespace disp {

static uint8_t buf[W * H / 8];  // page layout: byte (y/8)*W + x, bit y%8
static uint8_t addr_ = 0x3C;
static bool flip_ = false;

// ---------------------------------------------------------------- I2C / panel

static void cmd(uint8_t c) {
  Wire.beginTransmission(addr_);
  Wire.write(0x00);
  Wire.write(c);
  Wire.endTransmission();
}

uint8_t probe(uint8_t sda, uint8_t scl) {
  Wire.end();
  if (!Wire.begin((int)sda, (int)scl, 400000)) return 0;
  Wire.setTimeOut(20);
  const uint8_t addrs[] = {0x3C, 0x3D};
  for (uint8_t a : addrs) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) return a;
  }
  return 0;
}

void begin(uint8_t addr) {
  addr_ = addr;
  // 64x48 "ER" panel: 48-row multiplex, visible columns are 32..95 of the controller.
  static const uint8_t init[] = {
      0xAE,        // display off
      0xD5, 0x80,  // clock divide
      0xA8, 0x2F,  // multiplex 48
      0xD3, 0x00,  // display offset 0
      0x40,        // start line 0
      0x8D, 0x14,  // charge pump on
      0x20, 0x00,  // horizontal addressing
      0xA1,        // segment remap
      0xC8,        // COM scan descending
      0xDA, 0x12,  // COM pins
      0x81, 0xCF,  // contrast
      0xD9, 0xF1,  // pre-charge
      0xDB, 0x40,  // VCOMH
      0xA4,        // resume from RAM
      0xA6,        // normal (not inverted)
      0xAF,        // display on
  };
  for (uint8_t c : init) cmd(c);
  clear();
  show();
}

void setContrast(uint8_t level) {
  cmd(0x81);
  cmd(level);
}

void setFlip(bool flip) { flip_ = flip; }

void setPower(bool on) { cmd(on ? 0xAF : 0xAE); }

static uint8_t rev8(uint8_t b) {
  b = (b & 0xF0) >> 4 | (b & 0x0F) << 4;
  b = (b & 0xCC) >> 2 | (b & 0x33) << 2;
  b = (b & 0xAA) >> 1 | (b & 0x55) << 1;
  return b;
}

static void (*overlay_)() = nullptr;
void setOverlay(void (*fn)()) { overlay_ = fn; }

void show() {
  if (overlay_) overlay_();
  cmd(0x21); cmd(32); cmd(32 + W - 1);   // column window
  cmd(0x22); cmd(0);  cmd(H / 8 - 1);    // page window
  const int total = sizeof(buf);
  const int chunk = 32;
  for (int i = 0; i < total; i += chunk) {
    Wire.beginTransmission(addr_);
    Wire.write(0x40);
    for (int j = i; j < i + chunk && j < total; j++) {
      // When flipped, emit the buffer in reverse order with each byte bit-reversed.
      Wire.write(flip_ ? rev8(buf[total - 1 - j]) : buf[j]);
    }
    Wire.endTransmission();
  }
}

// ---------------------------------------------------------------- CRT effect
static uint8_t snap[W * H / 8];

static bool snapGet(int x, int y) { return snap[(y >> 3) * W + x] & (1 << (y & 7)); }

static void squash(int h) {  // draw the snapshot squeezed to h rows around the middle
  clear();
  int top = H / 2 - h / 2;
  for (int y = 0; y < h; y++) {
    int sy = y * H / h;
    for (int x = 0; x < W; x++)
      if (snapGet(x, sy)) pixel(x, top + y);
  }
  if (h <= 6) hline(0, H / 2, W);  // bright scan line
}

void crtOff() {
  memcpy(snap, buf, sizeof(buf));
  for (int h = H - 8; h > 0; h -= 8) { squash(h); show(); delay(14); }
  for (int w = W; w > 0; w -= 10) {
    clear();
    hline(W / 2 - w / 2, H / 2, w);
    show();
    delay(14);
  }
  clear();
  fillRect(W / 2 - 1, H / 2 - 1, 2, 2);
  show();
  delay(70);
  clear();
  show();
}

void crtOn() {
  clear();
  fillRect(W / 2 - 1, H / 2 - 1, 2, 2);
  show();
  delay(40);
  for (int w = 10; w <= W; w += 12) {
    clear();
    hline(W / 2 - w / 2, H / 2, w);
    show();
    delay(12);
  }
  for (int h = 8; h < H; h += 8) { squash(h); show(); delay(12); }
  memcpy(buf, snap, sizeof(buf));
  show();
}

// ---------------------------------------------------------------- drawing

void clear() { memset(buf, 0, sizeof(buf)); }

static int clipX0 = 0, clipY0 = 0, clipX1 = W, clipY1 = H;

void setClip(int x0, int y0, int x1, int y1) {
  clipX0 = max(0, x0);
  clipY0 = max(0, y0);
  clipX1 = min(W, x1);
  clipY1 = min(H, y1);
}

void clearClip() {
  clipX0 = clipY0 = 0;
  clipX1 = W;
  clipY1 = H;
}

void pixel(int x, int y, bool on) {
  if (x < clipX0 || x >= clipX1 || y < clipY0 || y >= clipY1) return;
  uint8_t& b = buf[(y >> 3) * W + x];
  if (on) b |= 1 << (y & 7);
  else b &= ~(1 << (y & 7));
}

bool get(int x, int y) {
  if ((unsigned)x >= (unsigned)W || (unsigned)y >= (unsigned)H) return false;
  return buf[(y >> 3) * W + x] & (1 << (y & 7));
}

void line(int x0, int y0, int x1, int y1, bool on) {
  int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
  int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
  int err = dx + dy;
  for (;;) {
    pixel(x0, y0, on);
    if (x0 == x1 && y0 == y1) break;
    int e2 = 2 * err;
    if (e2 >= dy) { err += dy; x0 += sx; }
    if (e2 <= dx) { err += dx; y0 += sy; }
  }
}

void circle(int cx, int cy, int r, bool on) {
  int x = r, y = 0, err = 1 - r;
  while (x >= y) {
    pixel(cx + x, cy + y, on); pixel(cx - x, cy + y, on);
    pixel(cx + x, cy - y, on); pixel(cx - x, cy - y, on);
    pixel(cx + y, cy + x, on); pixel(cx - y, cy + x, on);
    pixel(cx + y, cy - x, on); pixel(cx - y, cy - x, on);
    y++;
    if (err < 0) err += 2 * y + 1;
    else { x--; err += 2 * (y - x) + 1; }
  }
}

void fillCircle(int cx, int cy, int r, bool on) {
  for (int y = -r; y <= r; y++)
    for (int x = -r; x <= r; x++)
      if (x * x + y * y <= r * r + r) pixel(cx + x, cy + y, on);
}

void hline(int x, int y, int w, bool on) { for (int i = 0; i < w; i++) pixel(x + i, y, on); }
void vline(int x, int y, int h, bool on) { for (int i = 0; i < h; i++) pixel(x, y + i, on); }

void rect(int x, int y, int w, int h, bool on) {
  if (w <= 0 || h <= 0) return;
  hline(x, y, w, on);
  hline(x, y + h - 1, w, on);
  vline(x, y, h, on);
  vline(x + w - 1, y, h, on);
}

void fillRect(int x, int y, int w, int h, bool on) {
  for (int j = 0; j < h; j++) hline(x, y + j, w, on);
}

void invertRect(int x, int y, int w, int h) {
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++) pixel(x + i, y + j, !get(x + i, y + j));
}

void bitmap(int x, int y, const uint16_t* rows, int w, int h, bool on) {
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++)
      if (rows[j] & (0x8000 >> i)) pixel(x + i, y + j, on);
}

// ---------------------------------------------------------------- 3x5 font
// One string per glyph, ASCII 32..95: 5 rows x 3 columns, '1' = lit.
static const char* const FONT[] = {
    "000000000000000",  // ' '
    "010010010000010",  // !
    "101101000000000",  // "
    "101111101111101",  // #
    "011110010011110",  // $
    "101001010100101",  // %
    "010101010101011",  // &
    "010010000000000",  // '
    "001010010010001",  // (
    "100010010010100",  // )
    "000101010101000",  // *
    "000010111010000",  // +
    "000000000010100",  // ,
    "000000111000000",  // -
    "000000000000010",  // .
    "001001010100100",  // /
    "111101101101111",  // 0
    "010110010010111",  // 1
    "111001111100111",  // 2
    "111001111001111",  // 3
    "101101111001001",  // 4
    "111100111001111",  // 5
    "111100111101111",  // 6
    "111001001010010",  // 7
    "111101111101111",  // 8
    "111101111001111",  // 9
    "000010000010000",  // :
    "000010000010100",  // ;
    "001010100010001",  // <
    "000111000111000",  // =
    "100010001010100",  // >
    "111001011000010",  // ?
    "111101111100111",  // @
    "010101111101101",  // A
    "110101110101110",  // B
    "011100100100011",  // C
    "110101101101110",  // D
    "111100110100111",  // E
    "111100110100100",  // F
    "011100101101011",  // G
    "101101111101101",  // H
    "111010010010111",  // I
    "001001001101010",  // J
    "101101110101101",  // K
    "100100100100111",  // L
    "101111111101101",  // M
    "110101101101101",  // N
    "010101101101010",  // O
    "110101110100100",  // P
    "010101101110011",  // Q
    "110101110101101",  // R
    "011100010001110",  // S
    "111010010010010",  // T
    "101101101101111",  // U
    "101101101101010",  // V
    "101101111111101",  // W
    "101101010101101",  // X
    "101101010010010",  // Y
    "111001010100111",  // Z
    "110100100100110",  // [
    "100100010001001",  // backslash
    "011001001001011",  // ]
    "010101000000000",  // ^
    "000000000000111",  // _
};

static void glyph(int x, int y, char c, int scale, bool on) {
  if (c >= 'a' && c <= 'z') c -= 32;
  if (c < 32 || c > 95) c = '?';
  const char* g = FONT[c - 32];
  for (int r = 0; r < 5; r++)
    for (int col = 0; col < 3; col++)
      if (g[r * 3 + col] == '1') {
        if (scale == 1) pixel(x + col, y + r, on);
        else fillRect(x + col * scale, y + r * scale, scale, scale, on);
      }
}

int text(int x, int y, const char* s, int scale, bool on) {
  for (; *s; s++) {
    glyph(x, y, *s, scale, on);
    x += 4 * scale;
  }
  return x;
}

int textWidth(const char* s, int scale) {
  int n = strlen(s);
  return n ? n * 4 * scale - scale : 0;
}

void textCentered(int y, const char* s, int scale, bool on) {
  text((W - textWidth(s, scale)) / 2, y, s, scale, on);
}

void textRight(int xRight, int y, const char* s, int scale, bool on) {
  text(xRight - textWidth(s, scale) + 1, y, s, scale, on);
}

void marquee(int x, int y, int w, const char* s, int scale, bool on) {
  int tw = textWidth(s, scale);
  if (tw <= w) {
    text(x, y, s, scale, on);
    return;
  }
  const uint32_t PAUSE = 1200, STEP = 55;  // ms: hold at each end, then 1 px per STEP
  int over = tw - w;
  uint32_t cycle = PAUSE + over * STEP + PAUSE + over * STEP;
  uint32_t t = millis() % cycle;
  int off;
  if (t < PAUSE) off = 0;
  else if (t < PAUSE + over * STEP) off = (t - PAUSE) / STEP;
  else if (t < 2 * PAUSE + over * STEP) off = over;
  else off = over - (int)((t - 2 * PAUSE - over * STEP) / STEP);
  // keep the caller's clip (e.g. a list row) and narrow it to this slot
  int ox0 = clipX0, oy0 = clipY0, ox1 = clipX1, oy1 = clipY1;
  setClip(max(ox0, x), max(oy0, y), min(ox1, x + w), min(oy1, y + 5 * scale));
  text(x - off, y, s, scale, on);
  clipX0 = ox0; clipY0 = oy0; clipX1 = ox1; clipY1 = oy1;
}

void marqueeCentered(int y, const char* s, int scale, bool on) {
  int tw = textWidth(s, scale);
  if (tw <= W) text((W - tw) / 2, y, s, scale, on);
  else marquee(0, y, W, s, scale, on);
}

void number(int x, int y, long v, int scale) {
  char b[16];
  snprintf(b, sizeof(b), "%ld", v);
  text(x, y, b, scale);
}

void numberRight(int xRight, int y, long v, int scale) {
  char b[16];
  snprintf(b, sizeof(b), "%ld", v);
  textRight(xRight, y, b, scale);
}

}  // namespace disp
