// Shark Arcade - games + tools firmware for BLEShark Nano hardware.
// Wi-Fi and Bluetooth are never started; the radios stay off.
#include <Arduino.h>
#include "display.h"
#include "game.h"
#include "hw.h"
#include "bt.h"
#include "ir.h"
#include "tools.h"
#include "ui.h"
#include "wlan.h"

static const char* VERSION = "2.0";

// ------------------------------------------------------------------ serial
static void pinName(uint8_t p, char* b) {
  if (p == PIN_NONE) strcpy(b, "?");
  else if (p == PIN_ABSENT) strcpy(b, "NONE");
  else sprintf(b, "%d", p);
}

static void printInfo() {
  char rx[6], tx[6], bat[6];
  pinName(hw.irRx, rx);
  pinName(hw.irTx, tx);
  pinName(hw.bat, bat);
  static const char* RR[] = {"unknown", "power-on", "external", "software", "PANIC", "int-watchdog", "task-watchdog",
                             "watchdog", "deep-sleep", "BROWNOUT", "sdio"};
  int rr = (int)esp_reset_reason();
  Serial.printf("Shark Arcade %s (last reset: %s)\n", VERSION, rr < 11 ? RR[rr] : "other");
  Serial.printf("Bluetooth breadcrumb: %s\n", btBreadcrumb());
  Serial.printf("OLED 0x%02X SDA=%d SCL=%d\n", hw.addr, hw.sda, hw.scl);
  Serial.printf("Buttons L=%d R=%d S=%d\n", hw.pin[0], hw.pin[1], hw.pin[2]);
  Serial.printf("IR rx=%s tx=%s%s  battery=%s (%d mV, %d%%)\n", rx, tx, hw.irTxInv ? " inverted" : "", bat,
                hwcfg::batteryMilliVolts(), hwcfg::batteryPercent());
  char c[8];
  ui::clk::format(c);
  Serial.printf("Clock %s\n", c);
  Serial.println("Commands: info | time HH:MM | bat (re-detect battery) | recal | rescan | scores-reset");
}

void pollSerial() {
  static char line[32];
  static int n = 0;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\r') continue;
    if (c != '\n' && n < (int)sizeof(line) - 1) { line[n++] = c; continue; }
    line[n] = 0;
    n = 0;
    int h, m;
    if (!strcmp(line, "info")) printInfo();
    else if (sscanf(line, "time %d:%d", &h, &m) == 2 && h >= 0 && h < 24 && m >= 0 && m < 60) {
      ui::clk::set(h, m);
      Serial.println("clock set");
    } else if (!strcmp(line, "bat")) { hwcfg::detectBattery(); printInfo(); }
    else if (!strcmp(line, "wifiscan")) wlanSerialScan();
    else if (!strcmp(line, "hotspot")) wlanSerialHotspot();
    else if (!strncmp(line, "irrecover ", 10)) {  // irrecover <hex flash addr> <slot 1-6>
      uint32_t addr = strtoul(line + 10, nullptr, 16);
      const char* sp = strchr(line + 10, ' ');
      int slot = sp ? atoi(sp + 1) - 1 : 0;
      Serial.println(irRecover(addr, slot) ? "remote recovered" : "recover failed");
    }
    else if (!strncmp(line, "key ", 4)) {  // key l|r|s [ms]  - virtual button press
      int b = line[4] == 'l' ? BL : line[4] == 'r' ? BR : BS;
      int ms = atoi(line + 5);
      in::inject(b, ms > 0 ? ms : 80);
    }
    else if (!strcmp(line, "bt")) { Serial.println("starting bluetooth..."); btDebugStart(); Serial.println("bluetooth started OK"); }
    else if (!strcmp(line, "recal")) hwcfg::calibrateButtons();
    else if (!strcmp(line, "rescan")) { hwcfg::forgetDisplay(); ESP.restart(); }
    else if (!strcmp(line, "scores-reset")) { resetScores(); Serial.println("scores cleared"); }
    else if (line[0]) printInfo();
  }
}

// ------------------------------------------------------------------ games menu
static int32_t bestCache[16];

static void gamesMenu() {
  static int sel = 0;
  for (;;) {
    for (int i = 0; i < GAME_COUNT && i < 16; i++)
      bestCache[i] = GAMES[i].scoreKey ? bestScore(GAMES[i].scoreKey) : 0;
    sel = ui::menu("GAMES", GAME_COUNT, sel, [](int i, char* b) { strcpy(b, GAMES[i].name); },
                   [](int i, char* b) {
                     if (i < 16 && bestCache[i] > 0) sprintf(b, "%ld", (long)bestCache[i]);
                     else b[0] = 0;
                   });
    if (sel < 0) return;
    ui::setHoldLabel("QUIT");
    GAMES[sel].run();
    ui::setHoldLabel(nullptr);
    in::waitAllReleased();
  }
}

// ------------------------------------------------------------------ tools menu
static void toolsMenu() {
  static const char* NAMES[] = {"POMODORO", "STOPWATCH", "COUNTDOWN", "DICE", "COIN FLIP"};
  static void (*const RUN[])() = {runPomodoro, runStopwatch, runCountdown, runDice, runCoin};
  static int sel = 0;
  for (;;) {
    sel = ui::menu("TOOLS", 5, sel, [](int i, char* b) { strcpy(b, NAMES[i]); });
    if (sel < 0) return;
    RUN[sel]();
    in::waitAllReleased();
  }
}

// ------------------------------------------------------------------ settings
enum {
  S_BRIGHT, S_FLIP, S_SAVER, S_PREVIEW, S_SAVER_AFTER, S_SLEEP, S_CLOCK, S_NIGHT, S_NIGHT_HOURS, S_NIGHT_LEVEL,
  S_BATTERY, S_LOWBATT, S_BUTTONS, S_IR, S_DISPLAY, S_SCORES, S_INFO, S_COUNT
};

static const uint8_t SAVER_SECS[] = {15, 30, 60, 120, 240};
static const uint8_t SLEEP_MINS[] = {0, 2, 5, 10, 30};
static const uint8_t NIGHT_LEVELS[] = {1, 5, 20, 50};
static const uint8_t LOWBATT[] = {0, 5, 10, 15};

template <size_t N>
static uint8_t cycle(const uint8_t (&arr)[N], uint8_t v) {
  for (size_t i = 0; i < N; i++)
    if (arr[i] == v) return arr[(i + 1) % N];
  return arr[0];
}

static void settingsLabel(int i, char* b) {
  static const char* L[] = {"BRIGHTNESS", "FLIP SCREEN", "SAVER",       "TRY SAVER",     "SAVER AFTER",
                            "AUTO SLEEP", "CLOCK",       "NIGHT DIM",   "DIM HOURS",     "DIM LEVEL",
                            "BATTERY",    "LOW BATT",    "BUTTON SETUP", "IR SETUP",      "FIND DISPLAY",
                            "CLEAR SCORES", "INFO"};
  strcpy(b, L[i]);
}

static void settingsValue(int i, char* b) {
  b[0] = 0;
  switch (i) {
    case S_BRIGHT: sprintf(b, "%d", (hw.brightness + 20) / 25); break;
    case S_FLIP: strcpy(b, hw.flip ? "ON" : "OFF"); break;
    case S_SAVER: strcpy(b, SAVER_NAMES[min<int>(hw.saver, SAVER_COUNT + 1)]); break;
    case S_SAVER_AFTER: sprintf(b, hw.saverSec < 60 ? "%dS" : "%dM", hw.saverSec < 60 ? hw.saverSec : hw.saverSec / 60); break;
    case S_SLEEP: if (hw.sleepMin) sprintf(b, "%dM", hw.sleepMin); else strcpy(b, "OFF"); break;
    case S_CLOCK: ui::clk::format(b); break;
    case S_NIGHT: strcpy(b, hw.nightDim ? "ON" : "OFF"); break;
    case S_NIGHT_HOURS: sprintf(b, "%d-%d", hw.nightFrom, hw.nightTo); break;
    case S_NIGHT_LEVEL: {
      int k = 0;
      for (int j = 0; j < 4; j++) if (NIGHT_LEVELS[j] == hw.nightBright) k = j;
      sprintf(b, "%d", k + 1);
      break;
    }
    case S_BATTERY: {
      int p = hwcfg::batteryPercent();
      if (p >= 0) sprintf(b, "%d%%", p);
      else strcpy(b, hw.bat == PIN_ABSENT ? "NONE" : "?");
      break;
    }
    case S_LOWBATT: if (hw.lowBatt) sprintf(b, "%d%%", hw.lowBatt); else strcpy(b, "OFF"); break;
    case S_IR: if (hw.irRx < PIN_ABSENT) sprintf(b, "%d/%d", hw.irRx, hw.irTx < PIN_ABSENT ? hw.irTx : 0); break;
    default: break;
  }
}

static void batterySettings() {
  static const uint8_t PINS[] = {2, 3, 4};
  int sel = 0;
  for (;;) {
    sel = ui::menu("BATTERY", 5, sel,
                   [](int i, char* b) {
                     if (i == 0) strcpy(b, "AUTO DETECT");
                     else if (i == 4) strcpy(b, "NO BATTERY");
                     else sprintf(b, "GPIO%d", PINS[i - 1]);
                   },
                   [](int i, char* b) {
                     b[0] = 0;
                     if (i >= 1 && i <= 3) {
                       uint8_t p = PINS[i - 1];
                       if (hwcfg::pinInUse(p) && p != hw.bat) { strcpy(b, "IN USE"); return; }
                       int mv = hwcfg::readMilliVolts(p) * 2;
                       sprintf(b, "%s%d.%02dV", p == hw.bat ? "*" : "", mv / 1000, mv % 1000 / 10);
                     }
                   });
    if (sel < 0) return;
    if (sel == 0) {
      ui::notice("DETECTING...", "", 300);
      hwcfg::detectBattery();
      char b[20];
      if (hw.bat < PIN_ABSENT) sprintf(b, "GPIO%d", hw.bat);
      else strcpy(b, "NOT FOUND");
      ui::notice("BATTERY PIN", b, 1500);
    } else if (sel == 4) {
      hw.bat = PIN_ABSENT;
      hwcfg::save();
    } else {
      uint8_t p = PINS[sel - 1];
      if (!hwcfg::pinInUse(p) || p == hw.bat) {
        hw.bat = p;
        hwcfg::save();
      }
    }
  }
}

static void infoScreen() {
  in::waitAllReleased();
  char b[28], rx[6], tx[6], bat[6];
  pinName(hw.irRx, rx);
  pinName(hw.irTx, tx);
  pinName(hw.bat, bat);
  for (;;) {
    in::update();
    if (in::anyPressed()) break;
    disp::clear();
    ui::header("INFO");
    snprintf(b, sizeof(b), "SHARK ARCADE %s", VERSION);
    disp::text(0, 9, b);
    snprintf(b, sizeof(b), "BTN L%d R%d S%d", hw.pin[0], hw.pin[1], hw.pin[2]);
    disp::text(0, 16, b);
    snprintf(b, sizeof(b), "OLED %d/%d BAT %s", hw.sda, hw.scl, bat);
    disp::text(0, 23, b);
    snprintf(b, sizeof(b), "IR RX%s TX%s%s", rx, tx, hw.irTxInv ? "I" : "");
    disp::text(0, 30, b);
    int mv = hwcfg::batteryMilliVolts();
    if (mv > 0) snprintf(b, sizeof(b), "CELL %d.%02dV", mv / 1000, mv % 1000 / 10);
    else strcpy(b, "CELL ?");
    disp::text(0, 37, b);
    snprintf(b, sizeof(b), "%uK", (unsigned)(ESP.getFreeHeap() / 1024));
    disp::textRight(63, 37, b);
    disp::show();
    delay(50);
  }
  in::waitAllReleased();
}

static void settingsMenu() {
  int sel = 0;
  for (;;) {
    sel = ui::menu("SETTINGS", S_COUNT, sel, settingsLabel, settingsValue);
    if (sel < 0) return;
    switch (sel) {
      case S_BRIGHT: {
        int lvl = (hw.brightness + 20) / 25;
        lvl = lvl >= 10 ? 1 : lvl + 1;
        hw.brightness = lvl == 10 ? 255 : lvl * 25 + 5;
        break;
      }
      case S_FLIP: hw.flip = !hw.flip; break;
      case S_SAVER: hw.saver = (hw.saver + 1) % (SAVER_COUNT + 2); break;
      case S_PREVIEW:
        in::waitAllReleased();
        runScreensaver(hw.saver >= 2 ? hw.saver : rndRange(2, SAVER_COUNT + 1));
        in::waitAllReleased();
        break;
      case S_SAVER_AFTER: hw.saverSec = cycle(SAVER_SECS, hw.saverSec); break;
      case S_SLEEP: hw.sleepMin = cycle(SLEEP_MINS, hw.sleepMin); break;
      case S_CLOCK: {
        int h = ui::clk::valid() ? ui::clk::hour() : 12, m = ui::clk::valid() ? ui::clk::minute() : 0;
        if (ui::pickNumber("HOUR (0-23)", h, 0, 23, 1) && ui::pickNumber("MINUTE", m, 0, 59, 1)) ui::clk::set(h, m);
        break;
      }
      case S_NIGHT:
        hw.nightDim = !hw.nightDim;
        if (hw.nightDim && !ui::clk::valid()) ui::notice("SET THE CLOCK", "FIRST (CLOCK)", 1500);
        break;
      case S_NIGHT_HOURS: {
        int f = hw.nightFrom, t = hw.nightTo;
        if (ui::pickNumber("DIM FROM (H)", f, 0, 23, 1) && ui::pickNumber("BRIGHT AT (H)", t, 0, 23, 1)) {
          hw.nightFrom = f;
          hw.nightTo = t;
        }
        break;
      }
      case S_NIGHT_LEVEL: hw.nightBright = cycle(NIGHT_LEVELS, hw.nightBright); break;
      case S_BATTERY: batterySettings(); break;
      case S_LOWBATT: hw.lowBatt = cycle(LOWBATT, hw.lowBatt); break;
      case S_BUTTONS: in::waitAllReleased(); hwcfg::calibrateButtons(); break;
      case S_IR: irSetupPins(); break;
      case S_DISPLAY:
        if (ui::confirm("RESCAN + REBOOT?")) { hwcfg::forgetDisplay(); ESP.restart(); }
        break;
      case S_SCORES: if (ui::confirm("CLEAR SCORES?")) resetScores(); break;
      case S_INFO: infoScreen(); break;
    }
    hwcfg::applyDisplaySettings();
    ui::applyBrightness(true);
    hwcfg::save();
  }
}

// ------------------------------------------------------------------ main menu
void setup() {
  Serial.setTxTimeoutMs(0);  // never block on prints when no PC program is reading the USB port
  Serial.begin(115200);
  setCpuFrequencyMhz(80);  // plenty for these games; saves battery
  hwcfg::initDisplay();
  ui::begin();
  hwcfg::initButtons(false);
  if (hw.bat == PIN_NONE) hwcfg::detectBattery();  // first boot after this update
  irBegin();
  wlanBegin();  // time sync runs in the background during the boot animation
  bootAnimation();
  printInfo();
}

// 16x16 main menu icons, drawn with primitives
static void mainIcon(int x, int y, int i) {
  using namespace disp;
  switch (i) {
    case 0:  // gamepad
      fillRect(x + 1, y + 4, 14, 8);
      hline(x + 3, y + 3, 10);
      fillRect(x + 1, y + 12, 4, 2);
      fillRect(x + 11, y + 12, 4, 2);
      pixel(x + 1, y + 4, false); pixel(x + 14, y + 4, false);
      hline(x + 3, y + 7, 3, false); vline(x + 4, y + 6, 3, false);  // d-pad
      pixel(x + 11, y + 6, false); pixel(x + 12, y + 8, false); pixel(x + 10, y + 8, false);
      break;
    case 1:  // stopwatch
      circle(x + 8, y + 9, 6);
      hline(x + 6, y + 1, 5);
      vline(x + 8, y + 2, 1);
      line(x + 8, y + 9, x + 8, y + 5);
      line(x + 8, y + 9, x + 11, y + 10);
      pixel(x + 13, y + 3); pixel(x + 14, y + 4);
      break;
    case 2:  // remote + waves
      rect(x + 3, y + 4, 7, 12);
      fillRect(x + 5, y + 6, 3, 2);
      pixel(x + 5, y + 10); pixel(x + 7, y + 10);
      pixel(x + 5, y + 12); pixel(x + 7, y + 12);
      pixel(x + 11, y + 3); pixel(x + 12, y + 2);
      pixel(x + 12, y + 5); pixel(x + 13, y + 4); pixel(x + 14, y + 2); pixel(x + 14, y + 1);
      pixel(x + 13, y + 7); pixel(x + 14, y + 6); pixel(x + 15, y + 4);
      break;
    case 3:  // gear
      fillCircle(x + 8, y + 8, 5);
      fillCircle(x + 8, y + 8, 2, false);
      fillRect(x + 7, y + 1, 3, 2); fillRect(x + 7, y + 13, 3, 2);
      fillRect(x + 1, y + 7, 2, 3); fillRect(x + 13, y + 7, 2, 3);
      fillRect(x + 3, y + 3, 2, 2); fillRect(x + 11, y + 3, 2, 2);
      fillRect(x + 3, y + 11, 2, 2); fillRect(x + 11, y + 11, 2, 2);
      break;
    case 4:  // bluetooth rune in a rounded badge
      fillRect(x + 3, y, 10, 16);
      fillRect(x + 2, y + 1, 12, 14);
      line(x + 8, y + 2, x + 8, y + 13, false);
      line(x + 8, y + 2, x + 11, y + 5, false);
      line(x + 11, y + 5, x + 5, y + 10, false);
      line(x + 8, y + 13, x + 11, y + 10, false);
      line(x + 11, y + 10, x + 5, y + 5, false);
      break;
    case 6:  // wi-fi fan
      fillCircle(x + 8, y + 13, 1);
      for (int r = 4; r <= 12; r += 4)
        for (int a = -45; a <= 45; a += 6) {
          float rad = (a - 90) * 0.01745f;
          int px = x + 8 + (int)roundf(cosf(rad) * r), py = y + 13 + (int)roundf(sinf(rad) * r);
          pixel(px, py);
          pixel(px, py + 1);
        }
      break;
    default:  // moon + z
      fillCircle(x + 7, y + 9, 6);
      fillCircle(x + 10, y + 7, 5, false);
      text(x + 11, y + 1, "Z");
      break;
  }
}

void loop() {
  static int sel = 0;
  int r = ui::carousel(
      "ARCADE", 7, sel,
      [](int i, char* b) {
        static const char* L[] = {"GAMES", "TOOLS", "BLUETOOTH", "WI-FI", "IR REMOTE", "SETTINGS", "SLEEP"};
        strcpy(b, L[i]);
      },
      [](int x, int y, int i) {
        static const uint8_t ICON_OF[] = {0, 1, 4, 6, 2, 3, 5};
        mainIcon(x, y, ICON_OF[i]);
      },
      "SLEEP");
  if (r >= 0) sel = r;
  in::waitAllReleased();
  switch (r) {
    case 0: gamesMenu(); break;
    case 1: toolsMenu(); break;
    case 2: btMenu(); break;
    case 3: wlanMenu(); break;
    case 4: irMenu(); break;
    case 5: settingsMenu(); break;
    default:  // SLEEP item or hold S
      ui::takeSlide();
      hwcfg::sleepNow();
      break;
  }
}
