// Shared UI: menus, pickers, hold-to-quit bar, clock, idle handling.
#pragma once
#include <Arduino.h>
#include <functional>
#include "display.h"
#include "hw.h"

namespace ui {

constexpr uint32_t HOLD_MS = 900;  // hold S this long = quit / back

using TextFn = std::function<void(int, char*)>;

void begin();                         // installs the overlay hook
void setHoldLabel(const char* label); // "QUIT", "BACK", "SLEEP" or nullptr
bool holdS();                         // S held for HOLD_MS (fires once per press)

void header(const char* title);       // inverted title bar with battery icon
void batteryIcon(int x, int y, bool on);

// Scrolling list. L = up, R = down, tap S = pick (returns index), hold S = back (returns -1).
int menu(const char* title, int count, int sel, TextFn label, TextFn value = nullptr,
         const char* holdLabel = "BACK");

// Icon carousel (main menu): L/R slide between icons, tap S = pick, hold S = hold action (-1).
using IconFn = void (*)(int x, int y, int index);
int carousel(const char* title, int count, int sel, TextFn label, IconFn icon, const char* holdLabel);

// Screen transitions: the next menu slides in from the right (+1) or left (-1).
void setSlide(int dir);
int takeSlide();
void popIn(int x, int y, int w, int h);  // little "box grows from the center" animation

bool confirm(const char* question);
void notice(const char* l1, const char* l2 = "", uint32_t ms = 1200);
// Number picker: L/R change, tap S = OK (true), hold S = cancel (false).
bool pickNumber(const char* title, int& value, int lo, int hi, int step, const char* suffix = "");
// Text editor for short names (A-Z 0-9 and a few symbols).
bool editText(const char* title, char* buf, int maxLen);

// Idle handling for menus: screensaver, auto sleep, low battery.
void idleTick();
void applyBrightness(bool force = false);

// Wall clock (set by hand or over serial; survives sleep, not power-off).
namespace clk {
bool valid();
void set(int hour, int minute);
void markValid();  // system time was set elsewhere (Wi-Fi time sync)
int hour();
int minute();
int second();
void format(char* buf);  // "HH:MM" or "--:--"
}  // namespace clk

}  // namespace ui

// Screensavers (saver.cpp)
constexpr int SAVER_COUNT = 7;
extern const char* const SAVER_NAMES[];  // index 0 = OFF, 1 = RANDOM, 2.. = styles
void runScreensaver(int style);         // returns on any button press (or after sleeping)
void bootAnimation();
