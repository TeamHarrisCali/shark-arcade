#include "ui.h"
#include "wlan.h"
#include <sys/time.h>

namespace ui {

static const char* holdLabel = nullptr;
static int curContrast = -1;
static uint32_t nextBrightCheck = 0;
static uint32_t lowBattQuietUntil = 0;

// ---------------------------------------------------------------- clock
namespace clk {
static bool set_ = false;
bool valid() { return set_; }
void set(int h, int m) {
  struct tm t = {};
  t.tm_year = 2026 - 1900;
  t.tm_mon = 0;
  t.tm_mday = 1;
  t.tm_hour = h;
  t.tm_min = m;
  struct timeval tv = {mktime(&t), 0};
  settimeofday(&tv, nullptr);
  set_ = true;
  nextBrightCheck = 0;
}
void markValid() {
  set_ = true;
  nextBrightCheck = 0;
}
static struct tm now() {
  time_t t = time(nullptr);
  struct tm r;
  localtime_r(&t, &r);
  return r;
}
int hour() { return now().tm_hour; }
int minute() { return now().tm_min; }
int second() { return now().tm_sec; }
void format(char* buf) {
  if (!set_) strcpy(buf, "--:--");
  else sprintf(buf, "%02d:%02d", hour(), minute());
}
}  // namespace clk

// ---------------------------------------------------------------- brightness
static bool isNight() {
  if (!hw.nightDim || !clk::valid()) return false;
  int h = clk::hour();
  if (hw.nightFrom > hw.nightTo) return h >= hw.nightFrom || h < hw.nightTo;
  return h >= hw.nightFrom && h < hw.nightTo;
}

void applyBrightness(bool force) {
  int target = isNight() ? hw.nightBright : hw.brightness;
  if (force || target != curContrast) {
    disp::setContrast(target);
    curContrast = target;
  }
}

// ---------------------------------------------------------------- overlay
static void overlay() {
  wlanTick();
  hwcfg::batteryTick();
  if (millis() >= nextBrightCheck) {
    nextBrightCheck = millis() + 5000;
    applyBrightness();
  }
  if (holdLabel && in::held(BS) && !in::holdFired(BS)) {
    uint32_t h = in::heldFor(BS);
    if (h > 250) {
      char b[20];
      snprintf(b, sizeof(b), "HOLD: %s", holdLabel);
      disp::fillRect(0, 0, 64, 7, false);
      disp::textCentered(1, b);
      int w = min<uint32_t>(64, (h - 250) * 64 / (HOLD_MS - 250));
      disp::invertRect(0, 0, w, 7);
      disp::hline(0, 7, 64, false);
    }
  }
}

void begin() {
  disp::setOverlay(overlay);
  applyBrightness(true);
}

void setHoldLabel(const char* label) { holdLabel = label; }
bool holdS() { return in::longHold(BS, HOLD_MS); }

// ---------------------------------------------------------------- drawing helpers
void batteryIcon(int x, int y, bool on) {
  int pct = hwcfg::batteryPercent();
  if (pct < 0) return;
  disp::rect(x, y, 7, 5, on);
  disp::vline(x + 7, y + 1, 3, on);
  int fill = (pct * 5 + 50) / 100;
  if (pct < 10 && (millis() / 500) % 2) fill = 0;  // blink when nearly empty
  disp::fillRect(x + 1, y + 1, fill, 3, on);
}

void header(const char* title) {
  disp::fillRect(0, 0, 64, 7);
  bool batt = hwcfg::batteryPercent() >= 0;
  disp::marquee(1, 1, batt ? 52 : 62, title, 1, false);  // long titles scroll instead of hitting the icon
  batteryIcon(55, 1, false);
}

// ---------------------------------------------------------------- idle / sleep
}  // namespace ui
void pollSerial();  // main.cpp
namespace ui {

void idleTick() {
  pollSerial();
  uint32_t idle = millis() - in::lastActivity();
  // low battery
  int pct = hwcfg::batteryPercent();
  // Only trust plausible cell voltages, so a wrongly detected sense pin can't cause a sleep loop.
  int mv = hwcfg::batteryMilliVolts();
  if (hw.lowBatt && pct >= 0 && pct <= hw.lowBatt && mv > 3000 && mv < 4100 &&
      millis() > lowBattQuietUntil) {
    notice("BATTERY LOW", "SLEEPING...", 2000);
    hwcfg::sleepNow();
    lowBattQuietUntil = millis() + 10 * 60000;  // don't nag right after waking
    return;
  }
  if (idle < (uint32_t)hw.saverSec * 1000) return;
  if (hw.saver == 0) {
    if (!hwcfg::usbConnected()) {
      hwcfg::sleepNow();
      return;
    }
    // plugged into a PC: just blank the screen so the USB port stays reachable
    disp::setPower(false);
    while (!in::anyPressed()) {
      in::update();
      pollSerial();
      delay(30);
    }
    disp::setPower(true);
    in::touch();
    in::waitAllReleased();
    return;
  }
  const char* prev = holdLabel;
  holdLabel = nullptr;
  int style = hw.saver == 1 ? rndRange(2, SAVER_COUNT + 1) : hw.saver;
  runScreensaver(style);
  holdLabel = prev;
  in::touch();
  in::waitAllReleased();
}

// ---------------------------------------------------------------- menu
static int slideDir = 0;  // +1 = next screen slides in from the right, -1 = from the left
void setSlide(int dir) { slideDir = dir; }
int takeSlide() {
  int d = slideDir;
  slideDir = 0;
  return d;
}

static float ease(float cur, float target, float k = 0.45f) {
  float n = cur + (target - cur) * k;
  return fabsf(target - n) < 0.05f ? target : n;
}

int menu(const char* title, int count, int sel, TextFn label, TextFn value, const char* hl) {
  const int ROWS = 5;
  if (sel >= count) sel = count - 1;
  if (sel < 0) sel = 0;
  int top = count <= ROWS ? 0 : constrain(sel - 2, 0, count - ROWS);
  float topF = top, selF = sel;
  float enterX = takeSlide() * 64.0f;
  uint32_t selSince = millis();
  in::waitAllReleased();
  setHoldLabel(hl);
  for (;;) {
    in::update();
    idleTick();
    int prev = sel;
    if (in::repeat(BL)) sel = (sel + count - 1) % count;
    if (in::repeat(BR)) sel = (sel + 1) % count;
    if (hl && holdS()) {
      setHoldLabel(nullptr);
      in::waitAllReleased();
      setSlide(-1);
      return -1;
    }
    if (in::tapped(BS)) {
      setHoldLabel(nullptr);
      setSlide(1);
      return sel;
    }
    if (sel != prev) selSince = millis();
    if (sel < top) top = sel;
    if (sel >= top + ROWS) top = sel - ROWS + 1;
    if (abs(sel - prev) > 1) { selF = sel; topF = top; }  // wrapped around: jump, don't glide

    selF = ease(selF, sel);
    topF = ease(topF, top);
    enterX = fabsf(enterX) < 0.6f ? 0 : enterX * 0.55f;
    int ox = (int)enterX;

    disp::clear();
    int first = max(0, (int)floorf(topF));
    for (int i = first; i < count && i <= first + ROWS; i++) {
      int y = 9 + (int)roundf((i - topF) * 8);
      if (y < 2 || y > 47) continue;
      char l[24] = "", v[24] = "";
      label(i, l);
      if (value) value(i, v);
      int valueX = v[0] ? 59 - disp::textWidth(v) + 1 : 62;
      int maxChars = (valueX - 7) / 4 + 1;
      bool clipped = (int)strlen(l) > maxChars && maxChars > 0;
      if (clipped && i == sel) {
        // selected + too long: scroll it sideways inside its slot
        int room = valueX - 3 - 2;
        int over = disp::textWidth(l) - room;
        int step = (int)(millis() - selSince) / 70 - 10;  // short pause first
        int cycleLen = over + 20;
        int s = step < 0 ? 0 : step % cycleLen;
        int off = min(s, over);
        disp::text(2 + ox - off, y, l);
        disp::fillRect(ox - 4, y, 6, 5, false);                // left edge
        disp::fillRect(valueX - 3 + ox, y, 3 + 40, 5, false);  // right edge (value redrawn below)
      } else {
        if (clipped) {
          l[maxChars - 1] = '.';
          l[maxChars] = 0;
        }
        disp::text(2 + ox, y, l);
      }
      if (v[0]) disp::text(valueX + ox, y, v);
    }
    // gliding highlight bar (inverts whatever is under it)
    int hy = 8 + (int)roundf((selF - topF) * 8);
    disp::invertRect(ox, max(8, hy), 61, 7 - max(0, 8 - hy));
    // header on top (covers rows sliding under it)
    disp::fillRect(0, 0, 64, 8, false);
    header(title);
    if (count > ROWS) {
      int barH = max(4, 39 * ROWS / count);
      int barY = 8 + (int)((39 - barH) * topF / (count - ROWS));
      disp::vline(63, barY, barH);
    }
    disp::show();
    delay(12);
  }
}

// ---------------------------------------------------------------- carousel
int carousel(const char* title, int count, int sel, TextFn label, IconFn icon, const char* hl) {
  const int GAP = 26;
  float slide = 0;
  float enter = takeSlide() * 64.0f;
  in::waitAllReleased();
  setHoldLabel(hl);
  for (;;) {
    in::update();
    idleTick();
    if (in::repeat(BL)) { sel = (sel + count - 1) % count; slide -= GAP; }
    if (in::repeat(BR)) { sel = (sel + 1) % count; slide += GAP; }
    slide = constrain(slide, -2.0f * GAP, 2.0f * GAP);
    if (hl && holdS()) {
      setHoldLabel(nullptr);
      in::waitAllReleased();
      return -1;
    }
    if (in::tapped(BS)) {
      setHoldLabel(nullptr);
      // quick "press" pulse on the icon
      for (int k = 0; k < 3; k++) {
        disp::invertRect(20, 9, 24, 22);
        disp::show();
        delay(35);
      }
      setSlide(1);
      return sel;
    }
    slide = ease(slide, 0, 0.35f);
    enter = fabsf(enter) < 0.6f ? 0 : enter * 0.55f;
    int ox = (int)(slide + enter);

    disp::clear();
    for (int k = -2; k <= 2; k++) {
      int idx = ((sel + k) % count + count) % count;
      int x = 24 + k * GAP + ox;
      if (x < -16 || x > 64) continue;
      int bob = k == 0 && fabsf(slide) < 1 ? (int)roundf(sinf(millis() * 0.005f)) : 0;
      int y = 12 + bob + (k ? 2 : 0);
      icon(x, y, idx);
      if (k) {  // dim the neighbours with a checkerboard
        for (int yy = y; yy < y + 16; yy++)
          for (int xx = x; xx < x + 16; xx++)
            if ((xx + yy) & 1) disp::pixel(xx, yy, false);
      }
    }
    // selection brackets
    if (fabsf(slide) < 6) {
      const int bx = 21, by = 9, bw = 22, bh = 22;
      disp::hline(bx, by, 4); disp::vline(bx, by, 4);
      disp::hline(bx + bw - 4, by, 4); disp::vline(bx + bw - 1, by, 4);
      disp::hline(bx, by + bh - 1, 4); disp::vline(bx, by + bh - 4, 4);
      disp::hline(bx + bw - 4, by + bh - 1, 4); disp::vline(bx + bw - 1, by + bh - 4, 4);
    }
    char b[24];
    label(sel, b);
    disp::text((64 - disp::textWidth(b)) / 2 + (int)enter, 34, b);
    // page dots
    int dx = 32 - (count * 5 - 2) / 2;
    for (int i = 0; i < count; i++) {
      if (i == sel) disp::fillRect(dx + i * 5, 42, 3, 3);
      else disp::pixel(dx + i * 5 + 1, 43);
    }
    disp::fillRect(0, 0, 64, 8, false);
    header(title);
    if (clk::valid()) {
      char c[8];
      clk::format(c);
      disp::text(31, 1, c, 1, false);
    }
    disp::show();
    delay(12);
  }
}

void popIn(int x, int y, int w, int h) {
  for (int k = 1; k <= 4; k++) {
    int ww = w * k / 4, hh = h * k / 4;
    disp::fillRect(x + (w - ww) / 2, y + (h - hh) / 2, ww, hh, false);
    disp::rect(x + (w - ww) / 2, y + (h - hh) / 2, ww, hh);
    disp::show();
    delay(14);
  }
}

bool confirm(const char* q) {
  in::waitAllReleased();
  setHoldLabel(nullptr);
  popIn(0, 8, 64, 40);
  for (;;) {
    in::update();
    if (in::tapped(BS)) { in::waitAllReleased(); return true; }
    if (in::pressed(BL) || in::pressed(BR)) { in::waitAllReleased(); return false; }
    disp::clear();
    header("CONFIRM");
    disp::marqueeCentered(13, q);
    disp::textCentered(27, "S: YES");
    disp::textCentered(35, "L/R: NO");
    disp::show();
    delay(20);
  }
}

void notice(const char* l1, const char* l2, uint32_t ms) {
  popIn(0, 8, 64, 30);
  // lines wider than the box scroll inside it; stay up long enough to read them once
  auto line = [](int y, const char* s) {
    if (disp::textWidth(s) <= 60) disp::textCentered(y, s);
    else disp::marquee(2, y, 60, s);
  };
  int over = max(disp::textWidth(l1), disp::textWidth(l2)) - 60;
  if (over > 0) ms = max<uint32_t>(ms, 1200 + over * 55 + 800);
  uint32_t t0 = millis();
  while (millis() - t0 < ms) {
    disp::fillRect(0, 8, 64, 30, false);
    disp::rect(0, 8, 64, 30);
    line(15, l1);
    line(24, l2);
    disp::show();
    in::update();
    if (millis() - t0 > 300 && in::anyPressed()) break;
    delay(20);
  }
  in::waitAllReleased();
}

bool pickNumber(const char* title, int& value, int lo, int hi, int step, const char* suffix) {
  int v = constrain(value, lo, hi);
  in::waitAllReleased();
  setHoldLabel("CANCEL");
  for (;;) {
    in::update();
    // accelerate when held
    int s = step * ((in::heldFor(BL) > 1500 || in::heldFor(BR) > 1500) ? 5 : 1);
    if (in::repeat(BL)) v = v - s < lo ? hi : v - s;
    if (in::repeat(BR)) v = v + s > hi ? lo : v + s;
    if (holdS()) { setHoldLabel(nullptr); in::waitAllReleased(); return false; }
    if (in::tapped(BS)) { setHoldLabel(nullptr); value = v; in::waitAllReleased(); return true; }
    disp::clear();
    header(title);
    char b[16];
    snprintf(b, sizeof(b), "%d%s", v, suffix);
    disp::textCentered(17, b, 2);
    disp::text(0, 21, "<");
    disp::textRight(63, 21, ">");
    disp::textCentered(36, "S: OK");
    disp::show();
    delay(15);
  }
}

bool editText(const char* title, char* buf, int maxLen) {
  static const char CH[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789+-.!";
  const int NCH = sizeof(CH) - 1;
  char work[24];
  strncpy(work, buf, sizeof(work) - 1);
  work[sizeof(work) - 1] = 0;
  int len = strlen(work);
  while (len < maxLen) work[len++] = ' ';
  work[maxLen] = 0;
  int pos = 0;
  in::waitAllReleased();
  setHoldLabel("DONE");
  for (;;) {
    in::update();
    const char* p = strchr(CH, work[pos]);
    int ci = p ? p - CH : 0;
    if (in::repeat(BL)) work[pos] = CH[(ci + NCH - 1) % NCH];
    if (in::repeat(BR)) work[pos] = CH[(ci + 1) % NCH];
    if (in::tapped(BS)) pos = (pos + 1) % maxLen;
    if (holdS()) {
      // trim trailing spaces
      int n = maxLen;
      while (n > 0 && work[n - 1] == ' ') n--;
      work[n] = 0;
      if (n == 0) strcpy(work, "?");
      strcpy(buf, work);
      setHoldLabel(nullptr);
      in::waitAllReleased();
      return true;
    }
    disp::clear();
    header(title);
    int w = maxLen * 4;
    int x0 = (64 - w) / 2;
    disp::text(x0, 16, work);
    if ((millis() / 300) % 2) disp::hline(x0 + pos * 4, 22, 3);
    disp::textCentered(29, "L/R:CHAR S:NEXT");
    disp::textCentered(37, "HOLD S: DONE");
    disp::show();
    delay(15);
  }
}

}  // namespace ui
