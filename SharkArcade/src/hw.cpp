#include "hw.h"
#include <Preferences.h>
#include <driver/gpio.h>
#include <esp_sleep.h>
#include "display.h"

HwConfig hw;

// GPIOs the XIAO ESP32-C3 exposes (18/19 = USB, 11-17 = flash: never touched).
const uint8_t hwcfg::CAND[] = {2, 3, 4, 5, 6, 7, 8, 9, 10, 20, 21};
const int hwcfg::NCAND = sizeof(hwcfg::CAND);
using hwcfg::CAND;
using hwcfg::NCAND;

static const char* NS = "arcade";

// =================================================================== settings

static void loadConfig() {
  Preferences p;
  p.begin(NS, true);
  hw.sda = p.getUChar("sda", PIN_NONE);
  hw.scl = p.getUChar("scl", PIN_NONE);
  hw.addr = p.getUChar("addr", 0);
  for (int i = 0; i < 3; i++) {
    char k[4] = {'p', char('0' + i), 0};
    hw.pin[i] = p.getUChar(k, PIN_NONE);
    k[0] = 'a';
    hw.activeLevel[i] = p.getUChar(k, LOW);
    k[0] = 'u';
    hw.pull[i] = p.getUChar(k, INPUT_PULLUP);
  }
  hw.irRx = p.getUChar("irRx", PIN_NONE);
  hw.irTx = p.getUChar("irTx", PIN_NONE);
  hw.irTxInv = p.getBool("irInv", false);
  hw.bat = p.getUChar("bat", PIN_NONE);
  hw.brightness = p.getUChar("bright", 160);
  hw.flip = p.getBool("flip", false);
  hw.saver = p.getUChar("saver", 1);
  hw.saverSec = p.getUChar("saverSec", 60);
  hw.sleepMin = p.getUChar("sleepMin", 5);
  hw.nightDim = p.getBool("night", false);
  hw.nightFrom = p.getUChar("nFrom", 21);
  hw.nightTo = p.getUChar("nTo", 7);
  hw.nightBright = p.getUChar("nBright", 5);
  hw.lowBatt = p.getUChar("lowBatt", 5);
  p.end();
}

void hwcfg::save() {
  Preferences p;
  p.begin(NS, false);
  p.putUChar("sda", hw.sda);
  p.putUChar("scl", hw.scl);
  p.putUChar("addr", hw.addr);
  for (int i = 0; i < 3; i++) {
    char k[4] = {'p', char('0' + i), 0};
    p.putUChar(k, hw.pin[i]);
    k[0] = 'a';
    p.putUChar(k, hw.activeLevel[i]);
    k[0] = 'u';
    p.putUChar(k, hw.pull[i]);
  }
  p.putUChar("irRx", hw.irRx);
  p.putUChar("irTx", hw.irTx);
  p.putBool("irInv", hw.irTxInv);
  p.putUChar("bat", hw.bat);
  p.putUChar("bright", hw.brightness);
  p.putBool("flip", hw.flip);
  p.putUChar("saver", hw.saver);
  p.putUChar("saverSec", hw.saverSec);
  p.putUChar("sleepMin", hw.sleepMin);
  p.putBool("night", hw.nightDim);
  p.putUChar("nFrom", hw.nightFrom);
  p.putUChar("nTo", hw.nightTo);
  p.putUChar("nBright", hw.nightBright);
  p.putUChar("lowBatt", hw.lowBatt);
  p.end();
}

void hwcfg::forgetDisplay() {
  hw.sda = hw.scl = PIN_NONE;
  hw.addr = 0;
  save();
}

void hwcfg::applyDisplaySettings() {
  disp::setContrast(hw.brightness);
  disp::setFlip(hw.flip);
}

static bool validPin(uint8_t p) { return p < PIN_ABSENT; }

bool hwcfg::pinInUse(uint8_t p) {
  return p == hw.sda || p == hw.scl || p == hw.pin[0] || p == hw.pin[1] || p == hw.pin[2] ||
         p == hw.irRx || p == hw.irTx || p == hw.bat;
}

// =================================================================== display

static bool tryPins(uint8_t sda, uint8_t scl) {
  uint8_t a = disp::probe(sda, scl);
  if (!a) return false;
  hw.sda = sda;
  hw.scl = scl;
  hw.addr = a;
  return true;
}

void hwcfg::initDisplay() {
  loadConfig();
  bool found = false;
  if (validPin(hw.sda) && validPin(hw.scl)) found = tryPins(hw.sda, hw.scl);

  while (!found) {
    Serial.println("[arcade] scanning for the OLED...");
    static const uint8_t likely[][2] = {{6, 7}, {5, 6}, {4, 5}, {8, 9}, {7, 6}, {6, 5}, {5, 4}, {9, 8}};
    for (auto& pr : likely)
      if ((found = tryPins(pr[0], pr[1]))) break;
    for (int i = 0; i < NCAND && !found; i++)
      for (int j = 0; j < NCAND && !found; j++)
        if (i != j) found = tryPins(CAND[i], CAND[j]);
    if (!found) {
      Serial.println("[arcade] no SSD1306 found on any pin pair, retrying in 3 s");
      delay(3000);
    }
  }
  Serial.printf("[arcade] OLED at 0x%02X  SDA=%d SCL=%d\n", hw.addr, hw.sda, hw.scl);
  disp::begin(hw.addr);
  applyDisplaySettings();
  save();
}

// =================================================================== buttons

static bool isDisplayPin(uint8_t p) { return p == hw.sda || p == hw.scl; }

static bool buttonsValid() {
  for (int i = 0; i < 3; i++) {
    if (!validPin(hw.pin[i]) || isDisplayPin(hw.pin[i])) return false;
    for (int j = 0; j < i; j++)
      if (hw.pin[i] == hw.pin[j]) return false;
  }
  return true;
}

void hwcfg::releaseUnusedPins() {
  for (int i = 0; i < NCAND; i++) {
    uint8_t p = CAND[i];
    if (isDisplayPin(p) || p == hw.pin[0] || p == hw.pin[1] || p == hw.pin[2]) continue;
    if (p == hw.irTx) {
      pinMode(p, OUTPUT);
      digitalWrite(p, hw.irTxInv ? HIGH : LOW);  // IR LED off
      continue;
    }
    pinMode(p, INPUT);  // no pull: don't feed current into unknown circuits
  }
  for (int i = 0; i < 3; i++)
    if (validPin(hw.pin[i])) pinMode(hw.pin[i], hw.pull[i]);
}

static void calScreen(const char* l1, const char* l2, const char* big, const char* foot) {
  disp::clear();
  disp::fillRect(0, 0, 64, 7);
  disp::textCentered(1, "BUTTON SETUP", 1, false);
  disp::textCentered(10, l1);
  disp::textCentered(17, l2);
  disp::textCentered(26, big, 2);
  disp::textCentered(41, foot);
  disp::show();
}

void hwcfg::calibrateButtons() {
  for (;;) {
    uint8_t pins[NCAND];
    int n = 0;
    for (int i = 0; i < NCAND; i++) {
      uint8_t p = CAND[i];
      if (isDisplayPin(p) || p == hw.irRx || p == hw.irTx || p == hw.bat) continue;
      pins[n++] = p;
    }
    for (int i = 0; i < n; i++) pinMode(pins[i], INPUT_PULLUP);
    delay(50);

    uint8_t idle[NCAND];
    uint32_t since[NCAND] = {0};
    uint8_t toggles[NCAND] = {0};
    bool excluded[NCAND] = {false};
    for (int i = 0; i < n; i++) idle[i] = digitalRead(pins[i]);

    static const char* names[3] = {"LEFT", "RIGHT", "SELECT"};
    static const char* hints[3] = {"L BUTTON", "R BUTTON", "S (MIDDLE)"};
    char foot[24] = "";

    for (int step = 0; step < 3; step++) {
      calScreen("PRESS + HOLD", hints[step], names[step], foot);
      int found = -1;
      while (found < 0) {
        uint32_t now = millis();
        for (int i = 0; i < n; i++) {
          if (excluded[i]) continue;
          bool active = digitalRead(pins[i]) != idle[i];
          if (active) {
            if (!since[i]) since[i] = now;
            else if (now - since[i] >= 80) { found = i; break; }
          } else {
            if (since[i] && ++toggles[i] > 6) excluded[i] = true;  // flickering pin (IR receiver)
            since[i] = 0;
          }
        }
        delay(2);
      }
      hw.pin[step] = pins[found];
      hw.activeLevel[step] = idle[found] == HIGH ? LOW : HIGH;
      hw.pull[step] = INPUT_PULLUP;
      excluded[found] = true;
      Serial.printf("[arcade] %s = GPIO%d (active %s)\n", names[step], pins[found],
                    hw.activeLevel[step] == LOW ? "low" : "high");

      calScreen("GOT IT", "RELEASE", "OK", foot);
      uint32_t upSince = 0;
      for (;;) {
        bool up = digitalRead(pins[found]) == idle[found];
        if (up) {
          if (!upSince) upSince = millis();
          else if (millis() - upSince > 120) break;
        } else upSince = 0;
        delay(2);
      }
      for (int i = 0; i < n; i++) since[i] = 0;
      snprintf(foot, sizeof(foot), "L%d R%d S%d", hw.pin[0], step >= 1 ? hw.pin[1] : 0,
               step >= 2 ? hw.pin[2] : 0);
    }

    releaseUnusedPins();
    char l2[24];
    snprintf(l2, sizeof(l2), "L%d R%d S%d", hw.pin[0], hw.pin[1], hw.pin[2]);
    disp::clear();
    disp::fillRect(0, 0, 64, 7);
    disp::textCentered(1, "BUTTON SETUP", 1, false);
    disp::textCentered(10, l2);
    disp::textCentered(22, "S = SAVE");
    disp::textCentered(30, "L = REDO");
    disp::show();
    in::waitAllReleased();
    for (;;) {
      in::update();
      if (in::pressed(BS)) {
        save();
        Serial.printf("[arcade] buttons saved: L=%d R=%d S=%d\n", hw.pin[0], hw.pin[1], hw.pin[2]);
        in::waitAllReleased();
        return;
      }
      if (in::pressed(BL)) break;
      delay(10);
    }
    in::waitAllReleased();
  }
}

void hwcfg::initButtons(bool forceCalibrate) {
  if (forceCalibrate || !buttonsValid()) {
    calibrateButtons();
    return;
  }
  releaseUnusedPins();
  in::update();
  if (in::held(BL) || in::held(BR) || in::held(BS)) {
    uint32_t t0 = millis();
    while (millis() - t0 < 1500) {
      in::update();
      if (!in::held(BL) && !in::held(BR) && !in::held(BS)) return;
      disp::clear();
      disp::textCentered(14, "KEEP HOLDING");
      disp::textCentered(22, "FOR BUTTON");
      disp::textCentered(30, "SETUP");
      disp::show();
      delay(20);
    }
    calScreen("", "RELEASE ALL", "...", "");
    in::waitAllReleased();
    calibrateButtons();
  }
}

// =================================================================== battery

static const uint8_t ADC_PINS[] = {2, 3, 4};  // ADC1 pins the XIAO exposes
static int batMv = -1;
static uint32_t batNext = 0;

int hwcfg::readMilliVolts(uint8_t pin) {
  uint32_t sum = 0;
  for (int i = 0; i < 16; i++) sum += analogReadMilliVolts(pin);
  return sum / 16;
}

void hwcfg::detectBattery() {
  int best = -1, bestScore = 1 << 30;
  for (uint8_t p : ADC_PINS) {
    if (p == hw.bat) hw.bat = PIN_NONE;  // allow re-detecting the current one
    if (pinInUse(p)) continue;
    pinMode(p, INPUT);
    int lo = 99999, hi = 0;
    uint32_t sum = 0;
    for (int i = 0; i < 24; i++) {
      int v = analogReadMilliVolts(p);
      lo = min(lo, v);
      hi = max(hi, v);
      sum += v;
      delay(1);
    }
    int avg = sum / 24;
    // A floating pin follows the internal pulls all the way; a divider resists them.
    gpio_pullup_dis((gpio_num_t)p);
    gpio_pulldown_en((gpio_num_t)p);
    delay(5);
    int down = readMilliVolts(p);
    gpio_pulldown_dis((gpio_num_t)p);
    gpio_pullup_en((gpio_num_t)p);
    delay(5);
    int up = readMilliVolts(p);
    gpio_pullup_dis((gpio_num_t)p);
    Serial.printf("[arcade] battery probe GPIO%d: %d mV (noise %d) pulldown %d pullup %d\n", p, avg, hi - lo,
                  down, up);
    bool ok = avg >= 1300 && avg <= 2300 && hi - lo < 150 && down > 250 && up < 3150;
    if (ok && abs(avg - 1850) < bestScore) {
      bestScore = abs(avg - 1850);
      best = p;
    }
  }
  hw.bat = best >= 0 ? best : PIN_ABSENT;
  batMv = -1;
  batNext = 0;
  save();
  Serial.printf("[arcade] battery sense: %s%d\n", best >= 0 ? "GPIO" : "none ", best);
}

void hwcfg::batteryTick() {
  if (!validPin(hw.bat)) return;
  uint32_t now = millis();
  if (now < batNext) return;
  batNext = now + 2000;
  int mv = readMilliVolts(hw.bat) * 2;  // 1:2 divider
  batMv = batMv < 0 ? mv : (batMv * 3 + mv) / 4;
}

int hwcfg::batteryMilliVolts() {
  if (!validPin(hw.bat)) return -1;
  if (batMv < 0) {
    batNext = 0;
    batteryTick();
  }
  return batMv;
}

int hwcfg::batteryPercent() {
  int mv = batteryMilliVolts();
  if (mv < 0) return -1;
  static const int16_t T[][2] = {{4200, 100}, {4100, 90}, {4000, 78}, {3900, 62}, {3800, 42},
                                 {3750, 30},  {3700, 18}, {3600, 8},  {3500, 3},  {3300, 0}};
  if (mv >= T[0][0]) return 100;
  for (int i = 1; i < 10; i++)
    if (mv >= T[i][0])
      return T[i][1] + (mv - T[i][0]) * (T[i - 1][1] - T[i][1]) / (T[i - 1][0] - T[i][0]);
  return 0;
}

// =================================================================== sleep

bool hwcfg::usbConnected() { return (bool)Serial; }

static uint8_t radioActive = 0;  // bitmask of RADIO_BT / RADIO_WIFI
void hwcfg::setRadioActive(uint8_t radio, bool on) {
  if (on) radioActive |= radio;
  else radioActive &= ~radio;
}

void hwcfg::sleepNow() {
  in::waitAllReleased();
  disp::crtOff();
  disp::setPower(false);
  // Screen off only (no light sleep) while a radio is on, or while plugged into a computer:
  // light sleep drops the USB link and it doesn't always come back without a power cycle.
  if (radioActive || usbConnected()) {
    for (;;) {
      in::update();
      if (in::anyPressed()) break;
      delay(30);
    }
    disp::setPower(true);
    disp::crtOn();
    in::touch();
    in::waitAllReleased();
    return;
  }
  for (int b = 0; b < 3; b++) {
    gpio_num_t g = (gpio_num_t)hw.pin[b];
    gpio_sleep_sel_dis(g);  // keep the normal pull-up while asleep
    gpio_wakeup_enable(g, hw.activeLevel[b] == LOW ? GPIO_INTR_LOW_LEVEL : GPIO_INTR_HIGH_LEVEL);
  }
  esp_sleep_enable_gpio_wakeup();
  esp_light_sleep_start();
  for (int b = 0; b < 3; b++) gpio_wakeup_disable((gpio_num_t)hw.pin[b]);
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_GPIO);
  releaseUnusedPins();
  disp::setPower(true);
  disp::crtOn();
  in::touch();
  in::waitAllReleased();
  batNext = 0;
}

// =================================================================== input

namespace in {
static bool st[3], prev[3], fired[3];
static uint32_t downAt[3], lastChange[3], nextRep[3];
static bool repFired[3];
static uint8_t chordMask = 0;
static int chordOut = 0;
static uint32_t activity = 0;
static uint32_t virtUntil[3];

void inject(int b, uint32_t ms) { virtUntil[b] = millis() + ms; }

void update() {
  uint32_t now = millis();
  for (int b = 0; b < 3; b++) {
    prev[b] = st[b];
    repFired[b] = false;
    if (!validPin(hw.pin[b])) continue;
    bool raw = digitalRead(hw.pin[b]) == hw.activeLevel[b] || (int32_t)(virtUntil[b] - now) > 0;
    if (raw != st[b] && now - lastChange[b] >= 12) {
      st[b] = raw;
      lastChange[b] = now;
      activity = now;
      if (raw) {
        downAt[b] = now;
        nextRep[b] = now + 350;
        fired[b] = false;
      }
    }
    if (st[b] && !prev[b]) repFired[b] = true;
    else if (st[b] && now >= nextRep[b]) {
      repFired[b] = true;
      nextRep[b] = now + 90;
    }
  }
  // chord reader (L/R only)
  chordOut = 0;
  if (st[BL]) chordMask |= 1;
  if (st[BR]) chordMask |= 2;
  if (!st[BL] && !st[BR] && chordMask) {
    chordOut = chordMask;
    chordMask = 0;
  }
}

bool held(int b) { return st[b]; }
bool pressed(int b) { return st[b] && !prev[b]; }
bool released(int b) { return !st[b] && prev[b]; }
bool repeat(int b) { return repFired[b]; }
uint32_t heldFor(int b) { return st[b] ? millis() - downAt[b] : 0; }
bool anyPressed() { return pressed(BL) || pressed(BR) || pressed(BS); }
uint32_t lastActivity() { return activity; }
void touch() { activity = millis(); }
int chord() { return chordOut; }
bool holdFired(int b) { return fired[b]; }

bool longHold(int b, uint32_t ms) {
  if (st[b] && !fired[b] && millis() - downAt[b] >= ms) {
    fired[b] = true;
    return true;
  }
  return false;
}

bool tapped(int b) { return released(b) && !fired[b]; }

void waitAllReleased() {
  uint32_t upSince = 0;
  for (;;) {
    update();
    bool any = st[0] || st[1] || st[2];
    if (!any) {
      if (!upSince) upSince = millis();
      else if (millis() - upSince > 60) break;
    } else upSince = 0;
    delay(5);
  }
  update();
  update();
  chordMask = 0;
  chordOut = 0;
}
}  // namespace in

// =================================================================== misc

static uint32_t rngState = 0;
uint32_t rnd() {
  if (!rngState) rngState = esp_random() | 1;
  rngState ^= rngState << 13;
  rngState ^= rngState >> 17;
  rngState ^= rngState << 5;
  return rngState;
}
int rndRange(int lo, int hi) { return lo + (int)(rnd() % (uint32_t)(hi - lo + 1)); }

int32_t bestScore(const char* key) {
  Preferences p;
  p.begin("scores", true);
  int32_t v = p.getInt(key, 0);
  p.end();
  return v;
}

bool submitScore(const char* key, int32_t score, bool lowerIsBetter) {
  int32_t best = bestScore(key);
  bool better = lowerIsBetter ? (score > 0 && (best == 0 || score < best)) : score > best;
  if (!better) return false;
  Preferences p;
  p.begin("scores", false);
  p.putInt(key, score);
  p.end();
  return true;
}

void resetScores() {
  Preferences p;
  p.begin("scores", false);
  p.clear();
  p.end();
}
