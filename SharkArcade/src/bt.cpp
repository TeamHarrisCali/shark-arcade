#include "bt.h"
#include <BLEDevice.h>
#include <BLEHIDDevice.h>
#include <BLESecurity.h>
#include <BLEServer.h>
#include <Preferences.h>
#include "host/ble_store.h"
#include "ui.h"

using namespace disp;

static const char* BT_NAME = "Shark Arcade";

// =================================================================== HID core
static const uint8_t REPORT_MAP[] = {
    // Keyboard, report 1: modifiers, reserved, 6 keys
    0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x85, 0x01,
    0x05, 0x07, 0x19, 0xE0, 0x29, 0xE7, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02,
    0x95, 0x01, 0x75, 0x08, 0x81, 0x01,
    0x95, 0x06, 0x75, 0x08, 0x15, 0x00, 0x25, 0x65, 0x05, 0x07, 0x19, 0x00, 0x29, 0x65, 0x81, 0x00,
    0xC0,
    // Consumer control (media keys), report 2: one 16-bit usage
    0x05, 0x0C, 0x09, 0x01, 0xA1, 0x01, 0x85, 0x02,
    0x15, 0x00, 0x26, 0xFF, 0x03, 0x19, 0x00, 0x2A, 0xFF, 0x03, 0x75, 0x10, 0x95, 0x01, 0x81, 0x00,
    0xC0,
    // Mouse, report 3: buttons (3 bits + pad), X, Y, wheel (relative)
    0x05, 0x01, 0x09, 0x02, 0xA1, 0x01, 0x85, 0x03, 0x09, 0x01, 0xA1, 0x00,
    0x05, 0x09, 0x19, 0x01, 0x29, 0x03, 0x15, 0x00, 0x25, 0x01, 0x95, 0x03, 0x75, 0x01, 0x81, 0x02,
    0x95, 0x01, 0x75, 0x05, 0x81, 0x03,
    0x05, 0x01, 0x09, 0x30, 0x09, 0x31, 0x09, 0x38, 0x15, 0x81, 0x25, 0x7F, 0x75, 0x08, 0x95, 0x03, 0x81, 0x06,
    0xC0, 0xC0,
};

// ---- Workaround for the Arduino BLE library in NimBLE mode ----
// BLEService::addCharacteristic() silently refuses a second characteristic with the same UUID, but HID
// needs one Input Report characteristic (UUID 0x2A4D) per report ID. Only the first got registered, so
// notify() on the second asserted (getService() == nullptr) and crashed. We add the extra reports straight
// into the service's characteristic map (which the service registers from at start), reaching the private
// member with the standard explicit-instantiation access technique (no #define hacks).
template <typename Tag, typename Tag::type M>
struct Rob {
  friend typename Tag::type get(Tag) { return M; }
};
struct SvcChrMap {
  typedef BLECharacteristicMap BLEService::*type;
  friend type get(SvcChrMap);
};
template struct Rob<SvcChrMap, &BLEService::m_characteristicMap>;

static BLECharacteristic* extraInputReport(BLEService* svc, uint8_t reportId) {
  BLECharacteristic* c = new BLECharacteristic(BLEUUID((uint16_t)0x2a4d),
                                               BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
  c->setAccessPermissions(ESP_GATT_PERM_READ_ENCRYPTED | ESP_GATT_PERM_WRITE_ENCRYPTED);
  BLEDescriptor* ref = new BLEDescriptor(BLEUUID((uint16_t)0x2908));  // report reference: {id, input}
  ref->setAccessPermissions(ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE);
  uint8_t v[] = {reportId, 0x01};
  ref->setValue(v, 2);
  c->addDescriptor(ref);
  (svc->*get(SvcChrMap())).setByUUID(c, c->getUUID());
  return c;
}

static bool started = false;
static volatile bool connected = false;
static BLEHIDDevice* hid = nullptr;
static BLECharacteristic* kbdIn = nullptr;
static BLECharacteristic* mediaIn = nullptr;
static BLECharacteristic* mouseIn = nullptr;
static uint32_t lastBattUpdate = 0;

class ServerCb : public BLEServerCallbacks {
  void onConnect(BLEServer*) override { connected = true; }
  void onDisconnect(BLEServer*) override { connected = false; }
};

bool btConnected() { return started && connected; }
bool hidStarted() { return started; }

// Breadcrumb kept in RTC memory: survives panics, watchdog and brownout resets (not power-off).
RTC_NOINIT_ATTR static uint32_t crumbMagic;
RTC_NOINIT_ATTR static char crumb[24];
static void setCrumb(const char* m) {
  crumbMagic = 0xB7C0FFEE;
  strncpy(crumb, m, sizeof(crumb) - 1);
  crumb[sizeof(crumb) - 1] = 0;
}
const char* btBreadcrumb() { return crumbMagic == 0xB7C0FFEE ? crumb : "(none)"; }

#define BTLOG(m) do { setCrumb(m); Serial.print("[bt] "); Serial.println(m); } while (0)

static void hidStart() {
  if (started) return;
  BTLOG("init");
  BLEDevice::init(BT_NAME);
  BLEDevice::setPower(ESP_PWR_LVL_N0);  // 0 dBm: plenty for a clicker, gentler on the battery
  BTLOG("createServer");
  BLEServer* server = BLEDevice::createServer();
  server->setCallbacks(new ServerCb());
  server->advertiseOnDisconnect(true);
  BTLOG("BLEHIDDevice");
  hid = new BLEHIDDevice(server);
  kbdIn = hid->inputReport(1);
  mediaIn = extraInputReport(hid->hidService(), 2);
  mouseIn = extraInputReport(hid->hidService(), 3);
  BTLOG("manufacturer");
  hid->manufacturer();       // creates the characteristic (the library doesn't do it for us)...
  hid->manufacturer("DIY");  // ...before this writes to it - calling only this one crashed
  hid->pnp(0x02, 0x303A, 0x4001, 0x0100);
  hid->hidInfo(0x00, 0x01);
  BTLOG("security");
  BLESecurity::setAuthenticationMode(true, false, true);  // bond, no PIN, secure connections
  BTLOG("reportMap");
  hid->reportMap((uint8_t*)REPORT_MAP, sizeof(REPORT_MAP));
  BTLOG("startServices");
  hid->startServices();
  int pct = hwcfg::batteryPercent();
  BTLOG("battery");
  hid->setBatteryLevel(pct >= 0 ? pct : 100);
  BLEAdvertising* adv = server->getAdvertising();
  adv->setAppearance(HID_KEYBOARD);
  adv->addServiceUUID(hid->hidService()->getUUID());
  BTLOG("advertising");
  adv->start();
  started = true;
  hwcfg::setRadioActive(hwcfg::RADIO_BT, true);
  Serial.println("[arcade] Bluetooth on, advertising as 'Shark Arcade'");
  // a non-zero handle means the service registered the characteristic (the crash was an unregistered one)
  Serial.printf("[bt] report handles: kbd=%u media=%u mouse=%u\n", kbdIn->getHandle(), mediaIn->getHandle(),
                mouseIn->getHandle());
}

void btDebugStart() { hidStart(); }

static void btTick() {
  if (!started || millis() - lastBattUpdate < 60000) return;
  lastBattUpdate = millis();
  int pct = hwcfg::batteryPercent();
  if (pct >= 0) hid->setBatteryLevel(pct);
}

// Key codes / modifiers (USB HID usage table)
enum : uint8_t { M_CTRL = 0x01, M_SHIFT = 0x02, M_ALT = 0x04, M_GUI = 0x08 };
enum : uint8_t {
  K_A = 0x04, K_B = 0x05, K_C = 0x06, K_D = 0x07, K_E = 0x08, K_F = 0x09, K_I = 0x0C, K_L = 0x0F, K_M = 0x10,
  K_O = 0x12, K_R = 0x15, K_S = 0x16, K_T = 0x17, K_V = 0x19, K_W = 0x1A, K_X = 0x1B, K_Y = 0x1C, K_Z = 0x1D,
  K_ENTER = 0x28, K_ESC = 0x29, K_TAB = 0x2B, K_SPACE = 0x2C, K_DOT = 0x37, K_F5 = 0x3E, K_PRTSC = 0x46,
  K_PGUP = 0x4B, K_PGDN = 0x4E, K_RIGHT = 0x4F, K_LEFT = 0x50, K_DOWN = 0x51, K_UP = 0x52,
};
enum : uint16_t { C_PLAY = 0xCD, C_NEXT = 0xB5, C_PREV = 0xB6, C_MUTE = 0xE2, C_VOLUP = 0xE9, C_VOLDN = 0xEA };

static void sendKey(uint8_t mod, uint8_t key) {
  if (!btConnected()) return;
  uint8_t r[8] = {mod, 0, key, 0, 0, 0, 0, 0};
  kbdIn->setValue(r, 8);
  kbdIn->notify();
  delay(12);
  memset(r, 0, 8);
  kbdIn->setValue(r, 8);
  kbdIn->notify();
  delay(8);
}

static void sendMedia(uint16_t usage) {
  if (!btConnected()) return;
  uint8_t r[2] = {(uint8_t)(usage & 0xFF), (uint8_t)(usage >> 8)};
  mediaIn->setValue(r, 2);
  mediaIn->notify();
  delay(12);
  r[0] = r[1] = 0;
  mediaIn->setValue(r, 2);
  mediaIn->notify();
  delay(8);
}

static void sendMouse(int8_t dx, int8_t dy) {
  if (!btConnected()) return;
  uint8_t r[4] = {0, (uint8_t)dx, (uint8_t)dy, 0};
  mouseIn->setValue(r, 4);
  mouseIn->notify();
  delay(10);
}

// Common "waiting for a phone/PC" panel. Returns true if connected.
static bool connectionBanner() {
  if (btConnected()) return true;
  textCentered(12, "NOT CONNECTED");
  textCentered(21, "PAIR WITH");
  textCentered(28, "SHARK ARCADE");
  if ((millis() / 500) % 2) textCentered(38, "ADVERTISING...");
  return false;
}

static void btIcon(int x, int y, bool on) {  // 5x7 bluetooth rune
  vline(x + 2, y, 7, on);
  pixel(x + 3, y + 1, on); pixel(x + 4, y + 2, on); pixel(x + 3, y + 3, on);
  pixel(x + 1, y + 2, on); pixel(x, y + 1, on);
  pixel(x + 3, y + 5, on); pixel(x + 4, y + 4, on);
  pixel(x + 1, y + 4, on); pixel(x, y + 5, on);
}

static void btHeader(const char* title) {
  ui::header(title);
  if (btConnected() || (millis() / 400) % 2) btIcon(47, 0, false);
}

// Brief inverted flash with a label after sending something.
static uint32_t flashUntil = 0;
static const char* flashText = "";
static void flash(const char* t) {
  flashText = t;
  flashUntil = millis() + 250;
}
static void drawFlash() {
  if (millis() >= flashUntil) return;
  int w = textWidth(flashText) + 6;
  fillRect((64 - w) / 2, 38, w, 9);
  textCentered(40, flashText, 1, false);
}

// =================================================================== CLICKER
void runClicker() {
  static const char* MODES[] = {"SLIDES", "PAGES", "SCROLL"};
  int mode = ui::menu("CLICKER MODE", 3, 0, [](int i, char* b) { strcpy(b, MODES[i]); },
                      [](int i, char* b) {
                        static const char* K[] = {"<-/->", "PGUP/DN", "UP/DOWN"};
                        strcpy(b, K[i]);
                      });
  if (mode < 0) return;
  static const uint8_t PREV[] = {K_LEFT, K_PGUP, K_UP}, NEXT[] = {K_RIGHT, K_PGDN, K_DOWN};
  int slide = 1;
  uint32_t start = 0;
  bool black = false;
  in::waitAllReleased();
  ui::setHoldLabel("QUIT");
  for (;;) {
    in::update();
    btTick();
    if (ui::holdS()) break;
    if (btConnected()) {
      if (in::repeat(BR)) { sendKey(0, NEXT[mode]); slide++; if (!start) start = millis(); flash("NEXT >"); }
      if (in::repeat(BL)) { sendKey(0, PREV[mode]); if (slide > 1) slide--; flash("< BACK"); }
      if (mode == 0 && in::tapped(BS)) { sendKey(0, K_B); black = !black; flash(black ? "BLACKOUT" : "SHOW"); }
      if (mode != 0 && in::tapped(BS)) { sendKey(0, K_SPACE); flash("SPACE"); }
    }
    in::touch();  // keep the screen awake while presenting
    clear();
    btHeader(MODES[mode]);
    if (connectionBanner()) {
      if (mode == 0) {
        char b[12];
        sprintf(b, "%d", slide);
        textCentered(11, b, 3);
        uint32_t el = start ? (millis() - start) / 1000 : 0;
        sprintf(b, "%02lu:%02lu", (unsigned long)(el / 60), (unsigned long)(el % 60));
        text(0, 30, b);
        textRight(63, 30, black ? "BLACK" : "S:BLACK");
      } else {
        textCentered(12, "L: PREV", 1);
        textCentered(20, "R: NEXT", 1);
        textCentered(28, "S: SPACE", 1);
      }
      drawFlash();
    }
    show();
    delay(10);
  }
  ui::setHoldLabel(nullptr);
}

// =================================================================== MEDIA
void runMedia() {
  in::waitAllReleased();
  ui::setHoldLabel("QUIT");
  uint32_t lastTap = 0;
  bool pendingPlay = false;
  for (;;) {
    in::update();
    btTick();
    if (ui::holdS()) break;
    if (btConnected()) {
      if (in::repeat(BR)) { sendMedia(C_VOLUP); flash("VOL +"); }
      if (in::repeat(BL)) { sendMedia(C_VOLDN); flash("VOL -"); }
      // S: tap = play/pause, double tap = next track
      if (in::tapped(BS)) {
        if (pendingPlay && millis() - lastTap < 350) {
          pendingPlay = false;
          sendMedia(C_NEXT);
          flash("NEXT TRACK");
        } else {
          pendingPlay = true;
          lastTap = millis();
        }
      }
      if (pendingPlay && millis() - lastTap >= 350) {
        pendingPlay = false;
        sendMedia(C_PLAY);
        flash("PLAY/PAUSE");
      }
    }
    clear();
    btHeader("MEDIA");
    if (connectionBanner()) {
      // speaker icon
      fillRect(25, 14, 4, 6);
      for (int i = 0; i < 5; i++) vline(29 + i, 12 - i + 2, 2 + 2 * i + 2);
      for (int a = 0; a < 3; a++) {
        int r = 4 + a * 3;
        for (int k = -r; k <= r; k++)
          if (abs(k) * 10 < r * 7) pixel(34 + (int)sqrtf(r * r - k * k), 17 + k);
      }
      text(0, 28, "L/R VOL");
      textRight(63, 28, "S PLAY");
      textCentered(34, "2X S: NEXT");
      drawFlash();
    }
    show();
    delay(10);
  }
  ui::setHoldLabel(nullptr);
}

// =================================================================== MACRO KEYS
struct Shortcut { const char* name; uint8_t mod, key; };
static const Shortcut SHORTCUTS[] = {
    {"COPY", M_CTRL, K_C},           {"PASTE", M_CTRL, K_V},          {"CUT", M_CTRL, K_X},
    {"UNDO", M_CTRL, K_Z},           {"REDO", M_CTRL, K_Y},           {"SAVE", M_CTRL, K_S},
    {"FIND", M_CTRL, K_F},           {"SELECT ALL", M_CTRL, K_A},     {"NEW TAB", M_CTRL, K_T},
    {"CLOSE TAB", M_CTRL, K_W},      {"REOPEN TAB", M_CTRL | M_SHIFT, K_T},
    {"ALT+TAB", M_ALT, K_TAB},       {"DESKTOP", M_GUI, K_D},         {"LOCK PC", M_GUI, K_L},
    {"SNIP", M_GUI | M_SHIFT, K_S},  {"TASK MGR", M_CTRL | M_SHIFT, K_ESC},
    {"TEAMS MUTE", M_CTRL | M_SHIFT, K_M}, {"TEAMS CAM", M_CTRL | M_SHIFT, K_O},
    {"ZOOM MUTE", M_ALT, K_A},       {"EMOJI", M_GUI, K_DOT},         {"EXPLORER", M_GUI, K_E},
    {"RUN", M_GUI, K_R},             {"SETTINGS", M_GUI, K_I},        {"ENTER", 0, K_ENTER},
    {"ESC", 0, K_ESC},               {"SPACE", 0, K_SPACE},           {"F5", 0, K_F5},
    {"PRINT SCR", 0, K_PRTSC},
};
static const int NSHORT = sizeof(SHORTCUTS) / sizeof(SHORTCUTS[0]);
constexpr int SLOTS = 8;
static uint8_t slots[SLOTS] = {0, 1, 3, 11, 13, 16, 14, 12};  // defaults

static void loadSlots() {
  Preferences p;
  p.begin("bt", true);
  for (int i = 0; i < SLOTS; i++) {
    char k[4] = {'m', char('0' + i), 0};
    uint8_t v = p.getUChar(k, slots[i]);
    slots[i] = v < NSHORT ? v : 0;
  }
  p.end();
}

static void saveSlots() {
  Preferences p;
  p.begin("bt", false);
  for (int i = 0; i < SLOTS; i++) {
    char k[4] = {'m', char('0' + i), 0};
    p.putUChar(k, slots[i]);
  }
  p.end();
}

void runMacros() {
  loadSlots();
  int sel = 0;
  for (;;) {
    sel = ui::menu("MACRO KEYS", SLOTS + 1, sel,
                   [](int i, char* b) { strcpy(b, i < SLOTS ? SHORTCUTS[slots[i]].name : "EDIT KEYS..."); },
                   [](int i, char* b) { strcpy(b, i < SLOTS && !btConnected() ? "--" : ""); });
    if (sel < 0) return;
    if (sel < SLOTS) {
      if (!btConnected()) { ui::notice("NOT CONNECTED", "PAIR FIRST", 1200); continue; }
      const Shortcut& s = SHORTCUTS[slots[sel]];
      sendKey(s.mod, s.key);
      clear();
      fillRect(0, 0, 64, 48);
      textCentered(15, "SENT", 1, false);
      textCentered(25, s.name, 1, false);
      show();
      delay(150);
    } else {
      int slot = ui::menu("WHICH SLOT?", SLOTS, 0, [](int i, char* b) { sprintf(b, "%d %s", i + 1, SHORTCUTS[slots[i]].name); });
      if (slot < 0) continue;
      int pick = ui::menu("SHORTCUT", NSHORT, slots[slot], [](int i, char* b) { strcpy(b, SHORTCUTS[i].name); });
      if (pick >= 0) {
        slots[slot] = pick;
        saveSlots();
      }
    }
  }
}

// =================================================================== JIGGLER
// Nudges the mouse 1 px and straight back every N seconds so the PC doesn't idle.
void runJiggler() {
  static const uint16_t SECS[] = {15, 30, 60, 120, 240};
  static int iv = 2;
  bool running = true, screenOff = false;
  uint32_t count = 0, next = millis() + SECS[iv] * 1000UL;
  in::waitAllReleased();
  ui::setHoldLabel("QUIT");
  for (;;) {
    in::update();
    btTick();
    if (screenOff) {  // any press just wakes the screen
      if (in::anyPressed()) {
        disp::setPower(true);
        screenOff = false;
        in::waitAllReleased();
        in::touch();
      }
      if (running && btConnected() && (int32_t)(millis() - next) >= 0) {
        sendMouse(1, 0);
        sendMouse(-1, 0);
        count++;
        next = millis() + SECS[iv] * 1000UL;
      }
      delay(30);
      continue;
    }
    if (ui::holdS()) break;
    if (in::tapped(BS)) { running = !running; next = millis() + SECS[iv] * 1000UL; }
    if (in::pressed(BL)) { iv = (iv + 4) % 5; next = millis() + SECS[iv] * 1000UL; }
    if (in::pressed(BR)) { iv = (iv + 1) % 5; next = millis() + SECS[iv] * 1000UL; }
    if (running && btConnected() && (int32_t)(millis() - next) >= 0) {
      sendMouse(1, 0);
      sendMouse(-1, 0);
      count++;
      next = millis() + SECS[iv] * 1000UL;
    }
    // blank the screen after 30 s to save power (keeps jiggling)
    if (millis() - in::lastActivity() > 30000) {
      disp::setPower(false);
      screenOff = true;
      continue;
    }

    clear();
    btHeader("JIGGLER");
    if (connectionBanner()) {
      // mouse icon that wiggles while running
      int wob = running ? (int)roundf(sinf(millis() * 0.012f) * 2) : 0;
      int mx = 6 + wob;
      rect(mx, 11, 9, 13);
      vline(mx + 4, 11, 4);
      hline(mx, 15, 9);
      char b[20];
      int32_t left = running ? max<int32_t>(0, (int32_t)(next - millis()) / 1000) : SECS[iv];
      snprintf(b, sizeof(b), "%s", running ? "RUNNING" : "PAUSED");
      text(20, 11, b);
      snprintf(b, sizeof(b), "EVERY %uS", SECS[iv]);
      text(20, 18, b);
      snprintf(b, sizeof(b), "NEXT %ldS #%lu", (long)left, (unsigned long)count);
      text(0, 28, b);
      int w = running ? (int)(62 - 62 * left / SECS[iv]) : 0;
      rect(0, 34, 64, 4);
      fillRect(1, 35, w, 2);
      textCentered(41, running ? "S PAUSE L/R TIME" : "S START L/R TIME");
    }
    show();
    delay(20);
  }
  if (screenOff) disp::setPower(true);
  ui::setHoldLabel(nullptr);
}

// =================================================================== PAIRING
static void pairingScreen() {
  in::waitAllReleased();
  ui::setHoldLabel("BACK");
  for (;;) {
    in::update();
    btTick();
    if (ui::holdS()) break;
    if (in::tapped(BS)) {
      ui::setHoldLabel(nullptr);
      if (ui::confirm("FORGET PAIRINGS?")) {
        ble_store_clear();
        ui::notice("PAIRINGS CLEARED", "RE-PAIR DEVICES", 1500);
      }
      in::waitAllReleased();
      ui::setHoldLabel("BACK");
    }
    clear();
    btHeader("PAIRING");
    textCentered(10, "PAIR FROM YOUR");
    textCentered(17, "PHONE OR PC AS");
    textCentered(24, "SHARK ARCADE");
    if (btConnected()) textCentered(32, "CONNECTED");
    else if ((millis() / 500) % 2) textCentered(32, "WAITING...");
    textCentered(41, "S: FORGET ALL");
    show();
    delay(30);
  }
  ui::setHoldLabel(nullptr);
}

// =================================================================== menu
void btMenu() {
  BTLOG("menu: enter");
  if (!started) {
    ui::notice("BLUETOOTH ON", "STARTING...", 400);
    BTLOG("menu: notice done");
    hidStart();
  }
  BTLOG("menu: showing list");
  int sel = 0;
  for (;;) {
    sel = ui::menu("BLUETOOTH", 6, sel,
                   [](int i, char* b) {
                     static const char* L[] = {"CLICKER", "MEDIA", "MACRO KEYS", "JIGGLER", "PAIRING", "BT OFF"};
                     strcpy(b, L[i]);
                   },
                   [](int i, char* b) { strcpy(b, i == 4 ? (btConnected() ? "OK" : "...") : ""); });
    if (sel < 0) return;  // Bluetooth stays on so the connection survives
    switch (sel) {
      case 0: runClicker(); break;
      case 1: runMedia(); break;
      case 2: runMacros(); break;
      case 3: runJiggler(); break;
      case 4: pairingScreen(); break;
      default:
        if (ui::confirm("TURN BT OFF?")) {
          ui::notice("RESTARTING", "BT OFF", 700);
          ESP.restart();
        }
        break;
    }
  }
}
