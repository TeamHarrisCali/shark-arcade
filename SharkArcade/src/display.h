// Minimal SSD1306 driver for the 0.66" 64x48 panel (no external libraries).
#pragma once
#include <Arduino.h>

namespace disp {

constexpr int W = 64;
constexpr int H = 48;

// Probe for an SSD1306 on the given pins. Returns the I2C address (0x3C/0x3D) or 0.
uint8_t probe(uint8_t sda, uint8_t scl);
// Start the panel. Call probe() first (it leaves Wire running on those pins).
void begin(uint8_t addr);

void clear();
void show();
void setContrast(uint8_t level);
void setFlip(bool flip);   // rotate 180 degrees (done in software)
void setPower(bool on);    // panel on/off (keeps framebuffer)
void crtOff();             // old-TV "collapse to a dot" animation (remembers the frame)
void crtOn();              // reverse: dot -> line -> the remembered frame

// Called at the start of every show(): draws on top of the frame (hold-to-quit bar etc).
void setOverlay(void (*fn)());

void pixel(int x, int y, bool on = true);
void line(int x0, int y0, int x1, int y1, bool on = true);
void circle(int cx, int cy, int r, bool on = true);
void fillCircle(int cx, int cy, int r, bool on = true);
bool get(int x, int y);
void hline(int x, int y, int w, bool on = true);
void vline(int x, int y, int h, bool on = true);
void rect(int x, int y, int w, int h, bool on = true);
void fillRect(int x, int y, int w, int h, bool on = true);
void invertRect(int x, int y, int w, int h);
// 1-bit bitmap, rows of up to 16 px, MSB = leftmost pixel.
void bitmap(int x, int y, const uint16_t* rows, int w, int h, bool on = true);

// 3x5 font, 4 px advance, 6 px line height. Lower case is drawn as upper case.
int text(int x, int y, const char* s, int scale = 1, bool on = true);
int textWidth(const char* s, int scale = 1);
void textCentered(int y, const char* s, int scale = 1, bool on = true);
void textRight(int xRight, int y, const char* s, int scale = 1, bool on = true);
// Clip box: pixels outside [x0,x1) x [y0,y1) are not drawn. clearClip() restores the full screen.
void setClip(int x0, int y0, int x1, int y1);
void clearClip();
// Text that must stay inside a slot w pixels wide. Fits: drawn as-is. Too long: it scrolls
// back and forth inside the slot (time-based, no state needed) and never spills over.
void marquee(int x, int y, int w, const char* s, int scale = 1, bool on = true);
// Same, centered in the full screen width when it fits.
void marqueeCentered(int y, const char* s, int scale = 1, bool on = true);
void number(int x, int y, long v, int scale = 1);
void numberRight(int xRight, int y, long v, int scale = 1);

}  // namespace disp
