// Hardware discovery, button input, battery, sleep and saved settings.
#pragma once
#include <Arduino.h>

enum Btn { BL = 0, BR = 1, BS = 2 };

constexpr uint8_t PIN_NONE = 0xFF;     // not detected yet
constexpr uint8_t PIN_ABSENT = 0xFE;   // looked for, not found

struct HwConfig {
  // OLED
  uint8_t sda = PIN_NONE, scl = PIN_NONE, addr = 0;
  // buttons L, R, S
  uint8_t pin[3] = {PIN_NONE, PIN_NONE, PIN_NONE};
  uint8_t activeLevel[3] = {LOW, LOW, LOW};
  uint8_t pull[3] = {INPUT_PULLUP, INPUT_PULLUP, INPUT_PULLUP};
  // infrared
  uint8_t irRx = PIN_NONE, irTx = PIN_NONE;
  bool irTxInv = false;
  // battery sense (ADC pin with a 1:2 divider)
  uint8_t bat = PIN_NONE;
  // display / power settings
  uint8_t brightness = 160;
  bool flip = false;
  uint8_t saver = 1;        // 0 = off, 1 = random, 2.. = fixed style
  uint8_t saverSec = 60;    // idle seconds before the screensaver
  uint8_t sleepMin = 5;     // idle minutes before sleep (0 = never)
  bool nightDim = false;
  uint8_t nightFrom = 21, nightTo = 7, nightBright = 5;
  uint8_t lowBatt = 5;      // % at which the Nano goes to sleep
};

extern HwConfig hw;

namespace hwcfg {
void initDisplay();                 // find the display (saved pins first, then scan)
void initButtons(bool forceCalibrate);
void calibrateButtons();
void save();
void forgetDisplay();
void applyDisplaySettings();
bool pinInUse(uint8_t p);           // display, buttons, IR or battery
void releaseUnusedPins();
extern const uint8_t CAND[];        // GPIOs the XIAO exposes
extern const int NCAND;

// Battery
void detectBattery();               // sets hw.bat (or PIN_ABSENT)
int readMilliVolts(uint8_t pin);    // averaged ADC reading at the pin
int batteryMilliVolts();            // smoothed cell voltage, -1 if no sense pin
int batteryPercent();               // 0..100, -1 if unknown
void batteryTick();                 // call often; samples every 2 s

// Light sleep until a button is pressed (display off, ~0.5 mA).
void sleepNow();
// True while a computer is talking to the USB port (auto-sleep is skipped then).
bool usbConnected();
// While a radio is on, "sleep" only blanks the screen so the connection survives.
enum : uint8_t { RADIO_BT = 1, RADIO_WIFI = 2 };
void setRadioActive(uint8_t radio, bool on);
}  // namespace hwcfg

namespace in {
void update();                 // call once per frame
bool held(int b);
bool pressed(int b);           // went down this frame
bool released(int b);          // went up this frame
bool repeat(int b);            // pressed, then auto-repeat while held
uint32_t heldFor(int b);       // ms held (0 if up)
bool anyPressed();
bool longHold(int b, uint32_t ms);  // fires once per press when held this long
bool holdFired(int b);         // this press already triggered longHold
bool tapped(int b);            // released without a long hold having fired
// L/R chord reader for turn-based games: on release returns 1=L, 2=R, 3=L+R together, else 0.
int chord();
void waitAllReleased();
uint32_t lastActivity();
void touch();                  // count as activity (resets idle timers)
void inject(int b, uint32_t ms);  // virtual button press (serial "key" command, for testing)
}  // namespace in

uint32_t rnd();
int rndRange(int lo, int hi);  // inclusive

// High scores (stored in flash).
int32_t bestScore(const char* key);
bool submitScore(const char* key, int32_t score, bool lowerIsBetter = false);
void resetScores();
