#include "ir.h"
#include <LittleFS.h>
#include <esp_flash.h>
#include "ui.h"

using namespace disp;

// =================================================================== signal model
enum Proto : uint8_t { P_RAW = 0, P_NEC, P_SAMSUNG, P_SONY, P_NEC_REPEAT };
static const char* PROTO_NAMES[] = {"RAW", "NEC", "SAMSUNG", "SONY", "NEC RPT"};

constexpr int RAW_MAX = 160;

struct IrSignal {
  uint8_t proto = P_RAW;
  uint8_t bits = 0;
  uint32_t code = 0;
  uint16_t len = 0;  // raw entries (mark, space, mark, ...)
  uint16_t raw[RAW_MAX];
};

struct IrButton {
  char name[9];
  uint8_t used;
  IrSignal sig;
};

constexpr int BTNS = 8, REMOTES = 6;
struct IrRemote {
  char name[11];
  uint8_t used;
  IrButton b[BTNS];
};

static IrRemote cur;  // the remote being viewed/edited (only one in RAM)
static IrSignal tmpSig;
static bool fsOk = false;

static const char* DEFAULT_BTN[BTNS] = {"POWER", "VOL+", "VOL-", "CH+", "CH-", "MUTE", "INPUT", "OK"};

// =================================================================== storage
static void remotePath(int i, char* p) { sprintf(p, "/ir%c.bin", (char)('0' + i)); }

static bool loadRemote(int i, IrRemote& r) {
  memset((void*)&r, 0, sizeof(r));
  if (!fsOk) return false;
  char p[16];
  remotePath(i, p);
  File f = LittleFS.open(p, "r");
  if (!f) return false;
  bool ok = f.read((uint8_t*)&r, sizeof(r)) == sizeof(r);
  f.close();
  if (!ok) memset((void*)&r, 0, sizeof(r));
  return ok && r.used;
}

static void saveRemote(int i, const IrRemote& r) {
  if (!fsOk) return;
  char p[16];
  remotePath(i, p);
  File f = LittleFS.open(p, "w");
  if (!f) return;
  f.write((const uint8_t*)&r, sizeof(r));
  f.close();
}

static void deleteRemote(int i) {
  char p[16];
  remotePath(i, p);
  if (fsOk) LittleFS.remove(p);
}

static bool remoteName(int i, char* out) {
  out[0] = 0;
  if (!fsOk) return false;
  char p[16];
  remotePath(i, p);
  File f = LittleFS.open(p, "r");
  if (!f) return false;
  char hdr[12];
  bool ok = f.read((uint8_t*)hdr, 12) == 12 && hdr[11];
  f.close();
  if (ok) { memcpy(out, hdr, 11); out[10] = 0; }
  return ok;
}

static_assert(sizeof(IrRemote) == 2764, "IrRemote layout changed - irRecover offsets assume 2764 bytes");

bool irRecover(uint32_t addr, int slot) {
  if (!fsOk || slot < 0 || slot >= REMOTES) return false;
  IrRemote r;
  if (esp_flash_read(nullptr, &r, addr, sizeof(r)) != ESP_OK) return false;
  bool nameOk = r.name[0] != 0;
  for (int i = 0; i < 11 && r.name[i]; i++) nameOk &= r.name[i] >= 32 && r.name[i] < 127;
  if (!nameOk || r.used != 1) return false;
  r.name[10] = 0;
  saveRemote(slot, r);
  return true;
}

void irBegin() {
  fsOk = LittleFS.begin(true);
  if (!fsOk) Serial.println("[arcade] LittleFS mount failed - IR remotes can't be saved");
}

// =================================================================== receive
static volatile uint16_t rxBuf[RAW_MAX];
static volatile uint16_t rxLen = 0;
static volatile uint32_t rxLast = 0;
static volatile bool rxStarted = false;
static volatile uint32_t rxEdges = 0;

static void IRAM_ATTR rxIsr() {
  uint32_t now = micros();
  rxEdges = rxEdges + 1;
  if (!rxStarted) {
    rxStarted = true;
    rxLast = now;
    return;
  }
  uint32_t d = now - rxLast;
  rxLast = now;
  uint16_t n = rxLen;
  if (n < RAW_MAX) {
    rxBuf[n] = d > 65535 ? 65535 : d;
    rxLen = n + 1;
  }
}

static void rxArm() {
  noInterrupts();
  rxLen = 0;
  rxStarted = false;
  interrupts();
}

static void rxAttach() {
  pinMode(hw.irRx, INPUT_PULLUP);
  rxArm();
  attachInterrupt(digitalPinToInterrupt(hw.irRx), rxIsr, CHANGE);
}

static void rxDetach() { detachInterrupt(digitalPinToInterrupt(hw.irRx)); }

// Poll for a finished frame (15 ms of silence). Returns true and fills sig.
static bool rxPoll(IrSignal& sig) {
  if (!rxStarted || micros() - rxLast < 15000) return false;
  noInterrupts();
  int n = rxLen;
  for (int i = 0; i < n; i++) sig.raw[i] = rxBuf[i];
  rxLen = 0;
  rxStarted = false;
  interrupts();
  if (n < 3) return false;  // noise
  if (n % 2 == 0) n--;      // must end on a mark
  sig.len = n;
  return true;
}

// =================================================================== decode / encode
static bool near(uint32_t v, uint32_t t) { return v > t * 7 / 10 && v < t * 13 / 10; }

static void decode(IrSignal& s) {
  s.proto = P_RAW;
  s.bits = 0;
  s.code = 0;
  const uint16_t* d = s.raw;
  int n = s.len;
  if (n >= 3 && n <= 4 && near(d[0], 9000) && near(d[1], 2250)) { s.proto = P_NEC_REPEAT; return; }
  bool nec = n >= 67 && near(d[0], 9000) && near(d[1], 4500);
  bool sam = n >= 67 && near(d[0], 4500) && near(d[1], 4500);
  if (nec || sam) {
    uint32_t c = 0;
    for (int i = 0; i < 32; i++) c = (c << 1) | (d[3 + 2 * i] > 1100 ? 1 : 0);
    s.proto = nec ? P_NEC : P_SAMSUNG;
    s.bits = 32;
    s.code = c;
    return;
  }
  if (n >= 25 && near(d[0], 2400) && near(d[1], 600)) {
    int bits = (n - 1) / 2;
    if (bits == 12 || bits == 15 || bits == 20) {
      uint32_t c = 0;
      for (int i = 0; i < bits; i++) c = (c << 1) | (d[2 + 2 * i] > 900 ? 1 : 0);
      s.proto = P_SONY;
      s.bits = bits;
      s.code = c;
    }
  }
}

// Build raw timings for a known protocol (one frame). Returns the carrier frequency.
static uint32_t encode(const IrSignal& s, uint16_t* out, int& n) {
  n = 0;
  if (s.proto == P_NEC || s.proto == P_SAMSUNG) {
    out[n++] = s.proto == P_NEC ? 9000 : 4500;
    out[n++] = 4500;
    for (int i = 31; i >= 0; i--) {
      out[n++] = 560;
      out[n++] = (s.code >> i) & 1 ? 1690 : 560;
    }
    out[n++] = 560;
    return 38000;
  }
  if (s.proto == P_SONY) {
    out[n++] = 2400;
    out[n++] = 600;
    for (int i = s.bits - 1; i >= 0; i--) {
      out[n++] = (s.code >> i) & 1 ? 1200 : 600;
      out[n++] = 600;
    }
    n--;  // no trailing space
    return 40000;
  }
  memcpy(out, s.raw, s.len * 2);
  n = s.len;
  return 38000;
}

// =================================================================== transmit
static void txRaw(uint8_t pin, bool inv, const uint16_t* d, int n, uint32_t freq) {
  ledcAttach(pin, freq, 8);
  ledcOutputInvert(pin, inv);
  ledcWrite(pin, 0);
  uint32_t t = micros();
  for (int i = 0; i < n; i++) {
    ledcWrite(pin, i % 2 == 0 ? 85 : 0);  // ~33% duty carrier during marks
    t += d[i];
    while ((int32_t)(micros() - t) < 0) {}
  }
  ledcWrite(pin, 0);
  ledcDetach(pin);
  pinMode(pin, OUTPUT);
  digitalWrite(pin, inv ? HIGH : LOW);
}

static void sendSignal(const IrSignal& s) {
  if (hw.irTx >= PIN_ABSENT) return;
  static uint16_t buf[RAW_MAX];
  int n;
  uint32_t f = encode(s, buf, n);
  int frames = s.proto == P_SONY ? 3 : 1;
  for (int k = 0; k < frames; k++) {
    uint32_t t0 = millis();
    txRaw(hw.irTx, hw.irTxInv, buf, n, f);
    if (k + 1 < frames) while (millis() - t0 < 45) {}
  }
}

static void describe(const IrSignal& s, char* l1, char* l2) {
  sprintf(l1, "%s", PROTO_NAMES[s.proto]);
  if (s.proto == P_RAW) sprintf(l2, "%d EDGES", s.len + 1);
  else if (s.proto == P_NEC_REPEAT) strcpy(l2, "HELD");
  else if (s.proto == P_SONY) sprintf(l2, "%03lX/%d", (unsigned long)s.code, s.bits);
  else sprintf(l2, "%08lX", (unsigned long)s.code);
}

// =================================================================== pin setup
static bool irReady() { return hw.irRx < PIN_ABSENT && hw.irTx < PIN_ABSENT; }

static bool findReceiver() {
  hw.irRx = PIN_NONE;
  uint8_t pins[16];
  int n = 0;
  for (int i = 0; i < hwcfg::NCAND; i++) {
    uint8_t p = hwcfg::CAND[i];
    if (!hwcfg::pinInUse(p)) { pins[n++] = p; pinMode(p, INPUT_PULLUP); }
  }
  delay(20);
  uint8_t last[16];
  uint16_t edges[16] = {0};
  for (int i = 0; i < n; i++) last[i] = digitalRead(pins[i]);
  uint32_t windowStart = millis(), lastUi = 0;
  in::waitAllReleased();
  ui::setHoldLabel("CANCEL");
  for (;;) {
    for (int i = 0; i < n; i++) {
      uint8_t v = digitalRead(pins[i]);
      if (v != last[i]) { last[i] = v; edges[i]++; }
    }
    if (millis() - windowStart > 400) {
      for (int i = 0; i < n; i++) {
        if (edges[i] >= 16 && digitalRead(pins[i]) == HIGH) {
          hw.irRx = pins[i];
          hwcfg::releaseUnusedPins();
          ui::setHoldLabel(nullptr);
          return true;
        }
        edges[i] = 0;
      }
      windowStart = millis();
    }
    if (millis() - lastUi > 50) {
      lastUi = millis();
      in::update();
      if (ui::holdS()) { ui::setHoldLabel(nullptr); hwcfg::releaseUnusedPins(); return false; }
      clear();
      ui::header("IR SETUP 1/2");
      textCentered(11, "POINT ANY TV");
      textCentered(18, "REMOTE AT THE");
      textCentered(25, "NANO AND PRESS");
      textCentered(32, "ITS BUTTONS");
      if ((millis() / 400) % 2) textCentered(41, "LISTENING...");
      show();
      delay(1);  // let the idle task run (watchdog)
    }
  }
}

// Test-fire a pin and see whether our own receiver hears it (bounce off a hand/wall).
static bool pinHeardByReceiver(uint8_t pin, bool inv) {
  IrSignal s;
  s.proto = P_NEC;
  s.code = 0x20DF10EF;
  s.bits = 32;
  static uint16_t buf[RAW_MAX];
  int n;
  uint32_t f = encode(s, buf, n);
  pinMode(pin, OUTPUT);
  digitalWrite(pin, inv ? HIGH : LOW);
  delay(5);
  rxEdges = 0;
  attachInterrupt(digitalPinToInterrupt(hw.irRx), rxIsr, CHANGE);
  rxArm();
  for (int k = 0; k < 2; k++) {
    txRaw(pin, inv, buf, n, f);
    delay(30);
  }
  detachInterrupt(digitalPinToInterrupt(hw.irRx));
  pinMode(pin, INPUT);
  return rxEdges >= 20;
}

static bool findLed() {
  hw.irTx = PIN_NONE;
  uint8_t pins[16];
  int n = 0;
  for (int i = 0; i < hwcfg::NCAND; i++) {
    uint8_t p = hwcfg::CAND[i];
    if (!hwcfg::pinInUse(p)) pins[n++] = p;
  }
  // 1) automatic: reflection test
  for (int pass = 0; pass < 2 && hw.irTx == PIN_NONE; pass++) {
    for (int i = 0; i < n; i++) {
      for (int inv = 0; inv < 2; inv++) {
        in::update();
        clear();
        ui::header("IR SETUP 2/2");
        textCentered(11, "HOLD YOUR HAND");
        textCentered(18, "5CM IN FRONT");
        textCentered(25, "OF THE NANO");
        char b[20];
        snprintf(b, sizeof(b), "TESTING GPIO%d%s", pins[i], inv ? "I" : "");
        textCentered(36, b);
        show();
        if (pass == 0 && i == 0 && inv == 0) delay(2500);  // time to get the hand in place
        if (pinHeardByReceiver(pins[i], inv)) {
          hw.irTx = pins[i];
          hw.irTxInv = inv;
          return true;
        }
      }
    }
  }
  // 2) manual: look at the LED through a phone camera
  int i = 0, inv = 0;
  in::waitAllReleased();
  ui::setHoldLabel("CANCEL");
  static uint16_t burst[] = {9000, 4500, 9000, 4500, 9000};
  uint32_t lastBurst = 0;
  for (;;) {
    in::update();
    if (ui::holdS()) { ui::setHoldLabel(nullptr); return false; }
    if (in::tapped(BS)) {
      hw.irTx = pins[i];
      hw.irTxInv = inv;
      ui::setHoldLabel(nullptr);
      return true;
    }
    if (in::pressed(BR)) { if (++inv > 1) { inv = 0; i = (i + 1) % n; } }
    if (in::pressed(BL)) { if (--inv < 0) { inv = 1; i = (i + n - 1) % n; } }
    if (millis() - lastBurst > 300) {
      lastBurst = millis();
      txRaw(pins[i], inv, burst, 5, 38000);
      pinMode(pins[i], INPUT);
    }
    clear();
    ui::header("IR LED (MANUAL)");
    textCentered(9, "VIEW THE LED WITH");
    textCentered(16, "A PHONE CAMERA");
    char b[20];
    snprintf(b, sizeof(b), "GPIO%d%s", pins[i], inv ? " INV" : "");
    textCentered(25, b, 1);
    textCentered(33, "FLASHING? S=YES");
    textCentered(40, "L/R: OTHER PIN");
    show();
    delay(20);
  }
}

void irSetupPins() {
  uint8_t oldRx = hw.irRx, oldTx = hw.irTx;
  bool oldInv = hw.irTxInv;
  hw.irRx = hw.irTx = PIN_NONE;
  if (!findReceiver()) {
    hw.irRx = oldRx; hw.irTx = oldTx; hw.irTxInv = oldInv;
    return;
  }
  char b[20];
  snprintf(b, sizeof(b), "GPIO%d", hw.irRx);
  ui::notice("RECEIVER FOUND", b, 1200);
  if (!findLed()) {
    hw.irTx = oldTx == hw.irRx ? PIN_NONE : oldTx;
    hw.irTxInv = oldInv;
    hwcfg::save();
    ui::notice("NO LED FOUND", "RX SAVED", 1500);
    return;
  }
  hwcfg::save();
  hwcfg::releaseUnusedPins();
  snprintf(b, sizeof(b), "RX%d TX%d%s", hw.irRx, hw.irTx, hw.irTxInv ? "I" : "");
  ui::notice("IR READY", b, 1500);
}

static bool ensurePins(bool needTx) {
  if (hw.irRx < PIN_ABSENT && (!needTx || hw.irTx < PIN_ABSENT)) return true;
  ui::notice("IR NOT SET UP", "LET'S FIND IT", 1200);
  irSetupPins();
  return hw.irRx < PIN_ABSENT && (!needTx || hw.irTx < PIN_ABSENT);
}

// =================================================================== learn
// Capture one button press into s. Returns false if cancelled.
static bool learn(IrSignal& s, const char* what) {
  if (!ensurePins(false)) return false;
  for (;;) {
    rxAttach();
    in::waitAllReleased();
    ui::setHoldLabel("CANCEL");
    bool got = false;
    uint32_t t0 = millis();
    while (!got) {
      in::update();
      if (ui::holdS() || millis() - t0 > 30000) { rxDetach(); ui::setHoldLabel(nullptr); return false; }
      got = rxPoll(s);
      if (got) {
        decode(s);
        if (s.proto == P_NEC_REPEAT) got = false;  // ignore key-held repeats
      }
      clear();
      ui::header("LEARN");
      textCentered(11, what);
      textCentered(20, "POINT REMOTE AT");
      textCentered(27, "NANO, PRESS KEY");
      if ((millis() / 400) % 2) textCentered(38, "LISTENING...");
      show();
      delay(5);
    }
    rxDetach();
    ui::setHoldLabel(nullptr);
    // review
    char l1[20], l2[20];
    describe(s, l1, l2);
    in::waitAllReleased();
    for (;;) {
      in::update();
      if (in::tapped(BS)) { in::waitAllReleased(); return true; }
      if (in::pressed(BL)) break;  // retry
      if (in::pressed(BR) && irReady()) sendSignal(s);
      clear();
      ui::header("GOT IT");
      textCentered(10, l1);
      textCentered(18, l2);
      textCentered(28, "S:SAVE L:AGAIN");
      if (irReady()) textCentered(36, "R:TEST SEND");
      show();
      delay(15);
    }
  }
}

// =================================================================== presets
struct Preset { const char* name; uint8_t proto, bits; uint32_t codes[7]; };
static const char* PRESET_KEYS[7] = {"POWER", "VOL+", "VOL-", "CH+", "CH-", "MUTE", "INPUT"};
static const Preset PRESETS[] = {
    {"SAMSUNG", P_SAMSUNG, 32, {0xE0E040BF, 0xE0E0E01F, 0xE0E0D02F, 0xE0E048B7, 0xE0E008F7, 0xE0E0F00F, 0xE0E0807F}},
    {"LG", P_NEC, 32, {0x20DF10EF, 0x20DF40BF, 0x20DFC03F, 0x20DF00FF, 0x20DF807F, 0x20DF906F, 0x20DFD02F}},
    {"SONY", P_SONY, 12, {0xA90, 0x490, 0xC90, 0x090, 0x890, 0x290, 0xA50}},
};
static const int NPRESETS = sizeof(PRESETS) / sizeof(PRESETS[0]);

static void sendingFlash(const char* what) {
  clear();
  fillRect(0, 0, 64, 48);
  textCentered(15, "SENDING", 1, false);
  textCentered(25, what, 1, false);
  show();
}

static void presetPad(const Preset& p) {
  int sel = 0;
  for (;;) {
    sel = ui::menu(p.name, 7, sel, [](int i, char* b) { strcpy(b, PRESET_KEYS[i]); });
    if (sel < 0) return;
    IrSignal s;
    s.proto = p.proto;
    s.bits = p.bits;
    s.code = p.codes[sel];
    sendingFlash(PRESET_KEYS[sel]);
    sendSignal(s);
    delay(120);
  }
}

static void presetsMenu() {
  if (!ensurePins(true)) return;
  int sel = 0;
  for (;;) {
    sel = ui::menu("TV PRESETS", NPRESETS, sel, [](int i, char* b) { strcpy(b, PRESETS[i].name); });
    if (sel < 0) return;
    presetPad(PRESETS[sel]);
  }
}

// =================================================================== saved remotes
static void learnInto(int slot, int bi) {
  char what[20];
  snprintf(what, sizeof(what), "KEY: %s", cur.b[bi].used ? cur.b[bi].name : DEFAULT_BTN[bi]);
  if (!learn(tmpSig, what)) return;
  IrButton& b = cur.b[bi];
  if (!b.used) strcpy(b.name, DEFAULT_BTN[bi]);
  b.sig = tmpSig;
  b.used = 1;
  saveRemote(slot, cur);
}

static void remotePad(int slot) {
  enum { ITEM_LEARN = BTNS, ITEM_RENAME_BTN, ITEM_RENAME, ITEM_DELETE, ITEM_COUNT };
  int sel = 0;
  for (;;) {
    sel = ui::menu(
        cur.name, ITEM_COUNT, sel,
        [](int i, char* b) {
          static const char* extra[] = {"RE-LEARN KEY", "RENAME KEY", "RENAME REMOTE", "DELETE REMOTE"};
          if (i < BTNS) strcpy(b, cur.b[i].used ? cur.b[i].name : DEFAULT_BTN[i]);
          else strcpy(b, extra[i - BTNS]);
        },
        [](int i, char* b) { strcpy(b, i < BTNS && !cur.b[i].used ? "LEARN" : ""); });
    if (sel < 0) return;
    if (sel < BTNS) {
      if (cur.b[sel].used) {
        if (!ensurePins(true)) continue;
        sendingFlash(cur.b[sel].name);
        sendSignal(cur.b[sel].sig);
        delay(120);
      } else learnInto(slot, sel);
    } else if (sel == ITEM_LEARN || sel == ITEM_RENAME_BTN) {
      int k = ui::menu(sel == ITEM_LEARN ? "WHICH KEY?" : "RENAME KEY", BTNS, 0, [](int i, char* b) {
        strcpy(b, cur.b[i].used ? cur.b[i].name : DEFAULT_BTN[i]);
      });
      if (k < 0) continue;
      if (sel == ITEM_LEARN) learnInto(slot, k);
      else {
        if (!cur.b[k].used) strcpy(cur.b[k].name, DEFAULT_BTN[k]);
        char nm[9];
        strcpy(nm, cur.b[k].used ? cur.b[k].name : DEFAULT_BTN[k]);
        if (ui::editText("KEY NAME", nm, 8)) {
          strcpy(cur.b[k].name, nm);
          saveRemote(slot, cur);
        }
      }
    } else if (sel == ITEM_RENAME) {
      if (ui::editText("REMOTE NAME", cur.name, 10)) saveRemote(slot, cur);
    } else if (sel == ITEM_DELETE) {
      if (ui::confirm("DELETE REMOTE?")) {
        deleteRemote(slot);
        return;
      }
    }
  }
}

static void remotesMenu() {
  if (!fsOk) { ui::notice("STORAGE ERROR", "CAN'T SAVE", 1500); return; }
  int sel = 0;
  for (;;) {
    static char names[REMOTES][11];
    for (int i = 0; i < REMOTES; i++)
      if (!remoteName(i, names[i])) names[i][0] = 0;
    sel = ui::menu(
        "MY REMOTES", REMOTES, sel, [](int i, char* b) { strcpy(b, names[i][0] ? names[i] : "- EMPTY -"); },
        [](int i, char* b) { strcpy(b, names[i][0] ? "" : "NEW"); });
    if (sel < 0) return;
    if (!loadRemote(sel, cur)) {
      memset((void*)&cur, 0, sizeof(cur));
      snprintf(cur.name, sizeof(cur.name), "REMOTE %c", (char)('1' + sel));
      if (!ui::editText("NAME IT", cur.name, 10)) continue;
      cur.used = 1;
      saveRemote(sel, cur);
    }
    remotePad(sel);
  }
}

// =================================================================== analyzer
static void analyzer() {
  if (!ensurePins(false)) return;
  bool have = false;
  uint32_t count = 0;
  rxAttach();
  in::waitAllReleased();
  ui::setHoldLabel("BACK");
  for (;;) {
    in::update();
    if (ui::holdS()) break;
    if (rxPoll(tmpSig)) {
      decode(tmpSig);
      have = true;
      count++;
      in::touch();
    }
    if (have && in::tapped(BS) && irReady()) {
      rxDetach();
      sendSignal(tmpSig);
      rxAttach();
    }
    clear();
    ui::header("IR ANALYZER");
    if (!have) {
      textCentered(16, "PRESS A KEY ON");
      textCentered(23, "ANY REMOTE");
    } else {
      char l1[20], l2[20], b[24];
      describe(tmpSig, l1, l2);
      text(0, 9, l1);
      textRight(63, 9, l2);
      uint32_t total = 0;
      for (int i = 0; i < tmpSig.len; i++) total += tmpSig.raw[i];
      snprintf(b, sizeof(b), "%luMS", (unsigned long)(total / 1000));  // (count dropped: it collided)
      text(0, 16, b);
      (void)count;
      snprintf(b, sizeof(b), "%u/%u", tmpSig.raw[0], tmpSig.len > 1 ? tmpSig.raw[1] : 0);
      textRight(63, 16, b);
      // waveform: marks high, spaces low, scaled to the screen width
      uint32_t t = 0;
      int lastX = 0, y = 40;
      for (int i = 0; i < tmpSig.len; i++) {
        t += tmpSig.raw[i];
        int x = (int)((uint64_t)t * 63 / max<uint32_t>(total, 1));
        bool mark = i % 2 == 0;
        int yy = mark ? 26 : 40;
        if (yy != y) vline(lastX, 26, 15);
        hline(lastX, yy, x - lastX + 1);
        lastX = x;
        y = yy;
      }
      if (irReady()) textCentered(42, "S: REPLAY");
    }
    show();
    delay(10);
  }
  rxDetach();
  ui::setHoldLabel(nullptr);
  hwcfg::releaseUnusedPins();
}

// =================================================================== menu
void irMenu() {
  int sel = 0;
  for (;;) {
    sel = ui::menu("IR REMOTE", 4, sel,
                   [](int i, char* b) {
                     static const char* L[] = {"TV PRESETS", "MY REMOTES", "ANALYZER", "IR SETUP"};
                     strcpy(b, L[i]);
                   },
                   [](int i, char* b) {
                     if (i == 3) {
                       if (hw.irRx >= PIN_ABSENT) strcpy(b, "NEEDED");
                       else sprintf(b, "%d/%d", hw.irRx, hw.irTx < PIN_ABSENT ? hw.irTx : 0);
                     } else b[0] = 0;
                   });
    if (sel < 0) return;
    switch (sel) {
      case 0: presetsMenu(); break;
      case 1: remotesMenu(); break;
      case 2: analyzer(); break;
      default: irSetupPins(); break;
    }
  }
}
