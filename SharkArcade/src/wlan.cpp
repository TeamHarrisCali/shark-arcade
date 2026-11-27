#include "wlan.h"
#include <DNSServer.h>
#include <HTTPClient.h>
#include <HTTPUpdateServer.h>
#include <Preferences.h>
#include <Update.h>
#include <WebServer.h>
#include <WiFi.h>
#include "esp_sntp.h"
#include "lwip/ip_addr.h"
#include "ping/ping_sock.h"
#include "ui.h"

using namespace disp;

// =================================================================== settings
constexpr int MAX_NETS = 5;
struct Net { char ssid[33]; char pass[65]; };
static Net nets[MAX_NETS];
static int nNets = 0;
static char tz[48] = "PST8PDT,M3.2.0,M11.1.0";
static bool bootSync = true;
static char apKey[65] = "";  // key for the Nano's own network (setup page, hotspot, firmware update)

static void randomDigits(char* out, int n);
static void stopNtp();

static void loadNets() {
  Preferences p;
  p.begin("wifi", true);
  nNets = min<int>(p.getUChar("n", 0), MAX_NETS);
  for (int i = 0; i < nNets; i++) {
    char k[4] = {'s', char('0' + i), 0};
    p.getString(k, nets[i].ssid, sizeof(nets[i].ssid));
    k[0] = 'p';
    p.getString(k, nets[i].pass, sizeof(nets[i].pass));
  }
  String t = p.getString("tz", tz);
  strncpy(tz, t.c_str(), sizeof(tz) - 1);
  bootSync = p.getBool("boot", true);
  // one fixed key for all the Nano's own networks; keeps the old hotspot key if there was one
  String k = p.getString("apKey", p.getString("hsKey", ""));
  p.end();
  if (k.length() < 8) {
    randomDigits(apKey, 8);
    Preferences w;
    w.begin("wifi", false);
    w.putString("apKey", apKey);
    w.end();
  } else strncpy(apKey, k.c_str(), sizeof(apKey) - 1);
}

static void saveApKey(const char* k) {
  strncpy(apKey, k, sizeof(apKey) - 1);
  apKey[sizeof(apKey) - 1] = 0;
  Preferences p;
  p.begin("wifi", false);
  p.putString("apKey", apKey);
  p.end();
}


static void saveNets() {
  Preferences p;
  p.begin("wifi", false);
  p.putUChar("n", nNets);
  for (int i = 0; i < MAX_NETS; i++) {
    char k[4] = {'s', char('0' + i), 0};
    if (i < nNets) p.putString(k, nets[i].ssid);
    else p.remove(k);
    k[0] = 'p';
    if (i < nNets) p.putString(k, nets[i].pass);
    else p.remove(k);
  }
  p.putString("tz", tz);
  p.putBool("boot", bootSync);
  p.end();
}

static void applyTz() {
  setenv("TZ", tz, 1);
  tzset();
}

// Add or update a network. Returns false if the list is full.
static bool addNet(const char* ssid, const char* pass) {
  int slot = -1;
  for (int i = 0; i < nNets; i++)
    if (!strcmp(nets[i].ssid, ssid)) slot = i;
  if (slot < 0) {
    if (nNets >= MAX_NETS) return false;
    slot = nNets++;
  }
  strncpy(nets[slot].ssid, ssid, 32);
  nets[slot].ssid[32] = 0;
  strncpy(nets[slot].pass, pass, 64);
  nets[slot].pass[64] = 0;
  saveNets();
  return true;
}

static void delNet(int i) {
  if (i < 0 || i >= nNets) return;
  for (int k = i; k < nNets - 1; k++) nets[k] = nets[k + 1];
  nNets--;
  saveNets();
}

// =================================================================== radio
static bool radioUp = false;

static void radioOn(wifi_mode_t mode) {
  if (!radioUp) {
    setCpuFrequencyMhz(160);
    hwcfg::setRadioActive(hwcfg::RADIO_WIFI, true);
    WiFi.setHostname("shark-arcade");
    radioUp = true;
  }
  WiFi.mode(mode);
}

static void radioOff() {
  if (!radioUp) return;
  WiFi.softAPdisconnect(true);
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  radioUp = false;
  hwcfg::setRadioActive(hwcfg::RADIO_WIFI, false);
  setCpuFrequencyMhz(80);
}

// Name of our own access point, e.g. SHARK-A1B2 (upper case: the screen font has no lower case).
static void apName(char* out) {
  uint8_t m[6];
  WiFi.macAddress(m);
  sprintf(out, "SHARK-%02X%02X", m[4], m[5]);
}

static void randomDigits(char* out, int n) {
  for (int i = 0; i < n; i++) out[i] = '0' + rnd() % 10;
  out[n] = 0;
}

// Strongest saved network in the last scan (n results). Returns saved index or -1.
static int pickBest(int n) {
  int best = -1, bestRssi = -1000;
  for (int i = 0; i < n; i++)
    for (int j = 0; j < nNets; j++)
      if (WiFi.SSID(i) == nets[j].ssid && WiFi.RSSI(i) > bestRssi) {
        best = j;
        bestRssi = WiFi.RSSI(i);
      }
  return best;
}

// =================================================================== drawing helpers
static void busy(const char* title, const char* l1, const char* l2 = "") {
  clear();
  ui::header(title);
  marqueeCentered(15, l1);
  marqueeCentered(23, l2);
  int t = millis() / 120;
  for (int i = 0; i < 8; i++) {  // spinner
    float a = i * 0.785f;
    int x = 32 + (int)(cosf(a) * 5), y = 38 + (int)(sinf(a) * 5);
    if ((i + t) % 8 < 3) fillRect(x - 1, y - 1, 2, 2);
    else pixel(x, y);
  }
  show();
}

static void signalBars(int x, int y, int rssi) {  // 4 bars, 11x8
  int lvl = rssi >= -55 ? 4 : rssi >= -67 ? 3 : rssi >= -75 ? 2 : rssi >= -85 ? 1 : 0;
  for (int i = 0; i < 4; i++) {
    int h = 2 + i * 2;
    if (i < lvl) fillRect(x + i * 3, y + 8 - h, 2, h);
    else pixel(x + i * 3, y + 7);
  }
}

static const char* encName(int e) {
  switch (e) {
    case WIFI_AUTH_OPEN: return "OPEN";
    case WIFI_AUTH_WEP: return "WEP";
    case WIFI_AUTH_WPA_PSK: return "WPA";
    case WIFI_AUTH_WPA2_PSK: return "WPA2";
    case WIFI_AUTH_WPA_WPA2_PSK: return "WPA/2";
    case WIFI_AUTH_WPA2_ENTERPRISE: return "WPA2-E";
    case WIFI_AUTH_WPA3_PSK: return "WPA3";
    case WIFI_AUTH_WPA2_WPA3_PSK: return "WPA2/3";
    default: return "?";
  }
}

static void ipStr(IPAddress ip, char* b) { sprintf(b, "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]); }

// =================================================================== connect (with UI)
static bool connectUi(const char* title) {
  stopNtp();
  if (radioUp && WiFi.status() == WL_CONNECTED) return true;
  loadNets();
  if (!nNets) {
    ui::notice("NO NETWORKS", "ADD IN NETWORKS", 1800);
    return false;
  }
  radioOn(WIFI_STA);
  busy(title, "SCANNING...");
  int n = WiFi.scanNetworks();
  int best = pickBest(n);
  WiFi.scanDelete();
  if (best < 0) {
    radioOff();
    ui::notice("NO SAVED NETWORK", "IN RANGE", 1800);
    return false;
  }
  WiFi.begin(nets[best].ssid, nets[best].pass);
  uint32_t t0 = millis();
  in::waitAllReleased();
  ui::setHoldLabel("CANCEL");
  for (;;) {
    in::update();
    wl_status_t st = WiFi.status();
    if (st == WL_CONNECTED) break;
    bool cancel = ui::holdS();
    if (cancel || st == WL_CONNECT_FAILED || millis() - t0 > 20000) {
      ui::setHoldLabel(nullptr);
      radioOff();
      if (!cancel) ui::notice(st == WL_CONNECT_FAILED ? "WRONG PASSWORD?" : "CAN'T CONNECT", nets[best].ssid, 2000);
      return false;
    }
    busy(title, "CONNECTING TO", nets[best].ssid);  // long names scroll
    delay(30);
  }
  ui::setHoldLabel(nullptr);
  Serial.printf("[wifi] connected to %s, ip %s\n", nets[best].ssid, WiFi.localIP().toString().c_str());
  return true;
}

// =================================================================== time sync
static bool timeIsReal() { return time(nullptr) > 1700000000; }

static void startNtp() { configTzTime(tz, "pool.ntp.org", "time.google.com", "time.cloudflare.com"); }

// Stop the SNTP client completely. Left running, it keeps a DNS lookup pending; the framework's
// hostByName() then clears the DNS cache without the lwIP lock, which fires that lookup on the
// wrong thread and panics ("udp_new_ip_type ... Required to lock TCPIP core").
static void stopNtp() {
  if (esp_sntp_enabled()) esp_sntp_stop();
}

// Background boot sync: scan -> connect -> NTP -> radio off. Gives up after 30 s.
enum BgState { BG_IDLE, BG_SCAN, BG_CONNECT, BG_NTP };
static BgState bg = BG_IDLE;
static uint32_t bgStart = 0;

static void bgStop() {
  stopNtp();
  if (bg == BG_IDLE) return;
  bg = BG_IDLE;
  radioOff();
}

void wlanBegin() {
  loadNets();
  applyTz();
  if (!bootSync || !nNets) return;
  radioOn(WIFI_STA);
  WiFi.scanNetworks(true);
  bg = BG_SCAN;
  bgStart = millis();
}

void wlanTick() {
  if (bg == BG_IDLE) return;
  if (millis() - bgStart > 30000) {
    Serial.println("[wifi] boot time sync gave up");
    bgStop();
    return;
  }
  switch (bg) {
    case BG_SCAN: {
      int n = WiFi.scanComplete();
      if (n == WIFI_SCAN_RUNNING) return;
      int best = n > 0 ? pickBest(n) : -1;
      WiFi.scanDelete();
      if (best < 0) { bgStop(); return; }
      WiFi.begin(nets[best].ssid, nets[best].pass);
      bg = BG_CONNECT;
      break;
    }
    case BG_CONNECT:
      if (WiFi.status() == WL_CONNECTED) { startNtp(); bg = BG_NTP; }
      break;
    case BG_NTP:
      if (timeIsReal()) {
        ui::clk::markValid();
        Serial.println("[wifi] time synced at boot");
        bgStop();
      }
      break;
    default: break;
  }
}

static void syncTimeUi() {
  if (!connectUi("SYNC TIME")) return;
  startNtp();
  uint32_t t0 = millis();
  bool ok = false;
  while (millis() - t0 < 12000) {
    if (timeIsReal()) { ok = true; break; }
    busy("SYNC TIME", "ASKING TIME", "SERVERS...");
    delay(50);
  }
  stopNtp();
  radioOff();
  if (ok) {
    ui::clk::markValid();
    char b[8];
    ui::clk::format(b);
    ui::notice("TIME SYNCED", b, 1500);
  } else ui::notice("SYNC FAILED", "NO ANSWER", 1500);
}

// =================================================================== scanner
struct Ap { char ssid[33]; int8_t rssi; uint8_t ch, enc; uint8_t bssid[6]; };
constexpr int MAX_APS = 40;
static Ap aps[MAX_APS];
static int nAps = 0;

static void doScan(const char* title) {
  busy(title, "SCANNING...");
  radioOn(radioUp && WiFi.getMode() == WIFI_AP_STA ? WIFI_AP_STA : WIFI_STA);
  int n = WiFi.scanNetworks(false, true);
  nAps = 0;
  for (int i = 0; i < n && nAps < MAX_APS; i++) {
    Ap& a = aps[nAps++];
    strncpy(a.ssid, WiFi.SSID(i).c_str(), 32);
    a.ssid[32] = 0;
    a.rssi = WiFi.RSSI(i);
    a.ch = WiFi.channel(i);
    a.enc = WiFi.encryptionType(i);
    memcpy(a.bssid, WiFi.BSSID(i), 6);
  }
  WiFi.scanDelete();
  // strongest first
  for (int i = 1; i < nAps; i++)
    for (int j = i; j > 0 && aps[j].rssi > aps[j - 1].rssi; j--) std::swap(aps[j], aps[j - 1]);
}

static void apLabel(int i, char* b) {
  if (aps[i].ssid[0]) snprintf(b, 20, "%s", aps[i].ssid);
  else strcpy(b, "(HIDDEN)");
}

static void signalMeter(const Ap& target);

static void apDetails(const Ap& a) {
  in::waitAllReleased();
  ui::setHoldLabel("BACK");
  for (;;) {
    in::update();
    if (ui::holdS()) break;
    if (in::tapped(BS)) {
      signalMeter(a);
      ui::setHoldLabel("BACK");
    }
    clear();
    ui::header(a.ssid[0] ? a.ssid : "(HIDDEN)");  // long names scroll in the title bar
    char b[24];
    snprintf(b, sizeof(b), "CH %d  %s", a.ch, encName(a.enc));
    text(0, 10, b);
    snprintf(b, sizeof(b), "%d DBM  %d%%", a.rssi, constrain(2 * (a.rssi + 100), 0, 100));
    text(0, 18, b);
    signalBars(52, 16, a.rssi);
    snprintf(b, sizeof(b), "%02X%02X%02X%02X%02X%02X", a.bssid[0], a.bssid[1], a.bssid[2], a.bssid[3], a.bssid[4],
             a.bssid[5]);
    text(0, 26, b);
    textCentered(39, "S: SIGNAL METER");
    show();
    delay(20);
  }
  ui::setHoldLabel(nullptr);
}

static void scanner() {
  doScan("SCANNER");
  int sel = 0;
  for (;;) {
    sel = ui::menu(
        "NETWORKS", nAps + 1, sel,
        [](int i, char* b) {
          if (i == 0) strcpy(b, "RESCAN");
          else apLabel(i - 1, b);
        },
        [](int i, char* b) {
          if (i == 0) sprintf(b, "%d", nAps);
          else sprintf(b, "%d", aps[i - 1].rssi);
        });
    if (sel < 0) break;
    if (sel == 0) doScan("SCANNER");
    else apDetails(aps[sel - 1]);
  }
  radioOff();
}

// =================================================================== signal meter
static void signalMeter(const Ap& target) {
  int8_t hist[64];
  memset(hist, -127, sizeof(hist));
  int last = -127, lostFor = 0;
  in::waitAllReleased();
  ui::setHoldLabel("BACK");
  for (;;) {
    in::update();
    if (ui::holdS()) break;
    in::touch();  // keep the screen on while walking around
    // quick scan of just this channel
    int n = WiFi.scanNetworks(false, true, false, 110, target.ch);
    int rssi = -127;
    for (int i = 0; i < n; i++)
      if (!memcmp(WiFi.BSSID(i), target.bssid, 6)) rssi = WiFi.RSSI(i);
    WiFi.scanDelete();
    if (rssi > -127) { last = rssi; lostFor = 0; }
    else lostFor++;
    memmove(hist, hist + 1, sizeof(hist) - 1);
    hist[63] = rssi;

    clear();
    ui::header(target.ssid[0] ? target.ssid : "(HIDDEN)");
    char b[16];
    if (lostFor > 3) textCentered(11, "LOST", 2);
    else {
      snprintf(b, sizeof(b), "%d", last);
      text(1, 10, b, 2);
      text(textWidth(b, 2) + 4, 15, "DBM");
      int q = constrain(2 * (last + 100), 0, 100);
      snprintf(b, sizeof(b), "%d%%", q);
      textRight(63, 10, b);
      signalBars(52, 16, last);
    }
    // graph: -95 (bottom) .. -30 (top)
    rect(0, 26, 64, 22);
    for (int x = 0; x < 64; x++) {
      if (hist[x] <= -127) continue;
      int h = constrain((hist[x] + 95) * 20 / 65, 0, 20);
      vline(x, 47 - h, h);
    }
    for (int y = 28; y < 47; y += 5) pixel(1, y);  // scale ticks
    show();
  }
  ui::setHoldLabel(nullptr);
}

static void signalMeterPick() {
  doScan("SIGNAL METER");
  if (!nAps) { ui::notice("NO NETWORKS", "FOUND", 1500); radioOff(); return; }
  int sel = ui::menu("PICK NETWORK", nAps, 0, [](int i, char* b) { apLabel(i, b); },
                     [](int i, char* b) { sprintf(b, "%d", aps[i].rssi); });
  if (sel >= 0) signalMeter(aps[sel]);
  radioOff();
}

// =================================================================== channel graph
static void channels() {
  for (;;) {
    doScan("CHANNELS");
    float load[15] = {0};
    int count[15] = {0};
    for (int i = 0; i < nAps; i++) {
      int c = aps[i].ch;
      if (c < 1 || c > 13) continue;
      count[c]++;
      float w = constrain(aps[i].rssi + 100, 0, 70);
      for (int k = c - 2; k <= c + 2; k++)
        if (k >= 1 && k <= 13) load[k] += k == c ? w : w * 0.5f;
    }
    float maxLoad = 1;
    for (int c = 1; c <= 13; c++) maxLoad = max(maxLoad, load[c]);
    int best = 1;
    for (int c : {1, 6, 11})
      if (load[c] < load[best]) best = c;

    in::waitAllReleased();
    ui::setHoldLabel("BACK");
    bool rescan = false;
    for (;;) {
      in::update();
      if (ui::holdS()) { ui::setHoldLabel(nullptr); radioOff(); return; }
      if (in::tapped(BS)) { rescan = true; break; }
      clear();
      ui::header("CHANNELS");
      for (int c = 1; c <= 13; c++) {
        int x = 6 + (c - 1) * 4;
        int h = (int)(load[c] * 24 / maxLoad);
        if (count[c]) fillRect(x, 34 - h, 3, h);   // has its own APs: solid
        else rect(x, 34 - h, 3, max(h, 1));        // only overlap from neighbours
      }
      hline(4, 35, 56);
      text(6, 37, "1");
      text(26, 37, "6");
      text(44, 37, "11");
      char b[24];
      snprintf(b, sizeof(b), "BEST %d  APS %d", best, nAps);
      textCentered(43, b);
      int bx = 6 + (best - 1) * 4 + 1;
      if ((millis() / 300) % 2) { pixel(bx, 8); hline(bx - 1, 9, 3); }
      show();
      delay(20);
    }
    ui::setHoldLabel(nullptr);
    if (!rescan) break;
  }
  radioOff();
}

// =================================================================== network check
static volatile uint32_t pingOk = 0, pingSum = 0;
static volatile bool pingDone = false;

static void onPingOk(esp_ping_handle_t h, void*) {
  uint32_t t = 0;
  esp_ping_get_profile(h, ESP_PING_PROF_TIMEGAP, &t, sizeof(t));
  pingOk = pingOk + 1;
  pingSum = pingSum + t;
}
static void onPingEnd(esp_ping_handle_t, void*) { pingDone = true; }

// Returns average ms, or -1 if no replies. lost = number of lost packets.
static int pingHost(IPAddress ip, int count, int& lost) {
  esp_ping_config_t cfg = ESP_PING_DEFAULT_CONFIG();
  ip_addr_t target;
  IP_ADDR4(&target, ip[0], ip[1], ip[2], ip[3]);
  cfg.target_addr = target;
  cfg.count = count;
  cfg.interval_ms = 250;
  cfg.timeout_ms = 1000;
  esp_ping_callbacks_t cbs = {};
  cbs.on_ping_success = onPingOk;
  cbs.on_ping_end = onPingEnd;
  esp_ping_handle_t h;
  pingOk = 0;
  pingSum = 0;
  pingDone = false;
  if (esp_ping_new_session(&cfg, &cbs, &h) != ESP_OK) { lost = count; return -1; }
  esp_ping_start(h);
  uint32_t t0 = millis();
  while (!pingDone && millis() - t0 < (uint32_t)count * 1300 + 1000) delay(20);
  esp_ping_stop(h);
  esp_ping_delete_session(h);
  lost = count - pingOk;
  return pingOk ? (int)(pingSum / pingOk) : -1;
}

struct Row { const char* label; char value[24]; };

static void netCheck() {
  if (!connectUi("NET CHECK")) return;
  static Row rows[] = {{"NETWORK", ""},  {"SIGNAL", ""},    {"IP ADDRESS", ""}, {"GATEWAY", ""},
                       {"DNS SERVER", ""}, {"PING GATEWAY", ""}, {"PING 1.1.1.1", ""}, {"DNS LOOKUP", ""},
                       {"PUBLIC IP", ""}, {"DOWNLOAD", ""}};
  const int N = sizeof(rows) / sizeof(rows[0]);
  for (;;) {
    for (auto& r : rows) strcpy(r.value, "...");
    int step = 0, top = 0;
    bool userScrolled = false, quit = false;
    in::waitAllReleased();
    ui::setHoldLabel("BACK");
    auto draw = [&](int progress) {
      clear();
      ui::header("NET CHECK");
      for (int k = 0; k < 3 && top + k < N; k++) {
        int y = 9 + k * 13;
        Row& r = rows[top + k];
        text(0, y, r.label);
        if (top + k == step && step < N && progress >= 0) {  // running: progress bar under label
          rect(0, y + 7, 64, 4);
          fillRect(1, y + 8, progress * 62 / 100, 2);
        } else textRight(63, y + 6, r.value);
      }
      if (top > 0) pixel(62, 9);
      if (top + 3 < N) pixel(62, 46);
      show();
    };
    auto pollUi = [&]() -> bool {  // returns true if the user wants out
      in::update();
      if (ui::holdS()) return true;
      if (in::repeat(BL) && top > 0) { top--; userScrolled = true; }
      if (in::repeat(BR) && top < N - 3) { top++; userScrolled = true; }
      return false;
    };
    while (!quit) {
      if (pollUi()) { quit = true; break; }
      if (!userScrolled) top = constrain(step - 1, 0, N - 3);
      draw(step < N ? 0 : -1);
      if (step >= N) {
        if (in::tapped(BS)) break;  // run again
        delay(20);
        continue;
      }
      char* v = rows[step].value;
      switch (step) {
        case 0: snprintf(v, 24, "%.16s", WiFi.SSID().c_str()); break;
        case 1: snprintf(v, 24, "%d DBM CH%d", (int)WiFi.RSSI(), (int)WiFi.channel()); break;
        case 2: ipStr(WiFi.localIP(), v); break;
        case 3: ipStr(WiFi.gatewayIP(), v); break;
        case 4: ipStr(WiFi.dnsIP(0), v); break;
        case 5:
        case 6: {
          int lost;
          int ms = pingHost(step == 5 ? WiFi.gatewayIP() : IPAddress(1, 1, 1, 1), 4, lost);
          if (ms < 0) strcpy(v, "NO REPLY");
          else if (lost) snprintf(v, 24, "%dMS %d LOST", ms, lost);
          else snprintf(v, 24, "%d MS", ms);
          break;
        }
        case 7: {
          IPAddress ip;
          uint32_t t0 = millis();
          if (WiFi.hostByName("www.google.com", ip)) snprintf(v, 24, "OK %lu MS", (unsigned long)(millis() - t0));
          else strcpy(v, "FAILED");
          break;
        }
        case 8: {
          HTTPClient http;
          http.setTimeout(5000);
          http.begin("http://api.ipify.org");
          if (http.GET() == 200) snprintf(v, 24, "%.16s", http.getString().c_str());
          else strcpy(v, "FAILED");
          http.end();
          break;
        }
        case 9: {
          HTTPClient http;
          http.setTimeout(6000);
          http.begin("http://speedtest.tele2.net/1MB.zip");
          int code = http.GET();
          if (code != 200) { snprintf(v, 24, "FAILED (%d)", code); http.end(); break; }
          NetworkClient* s = http.getStreamPtr();
          int total = http.getSize();
          static uint8_t buf[1460];
          uint32_t got = 0, t0 = millis(), lastDraw = 0;
          while (http.connected() && (total < 0 || (int)got < total) && millis() - t0 < 12000) {
            int a = s->available();
            if (a > 0) got += s->readBytes(buf, min<int>(a, sizeof(buf)));
            else delay(1);
            if (millis() - lastDraw > 120) {
              lastDraw = millis();
              if (pollUi()) { quit = true; break; }
              draw(total > 0 ? (int)((uint64_t)got * 100 / total) : 0);
            }
          }
          http.end();
          uint32_t ms = max<uint32_t>(1, millis() - t0);
          float mbps = got * 8.0f / (ms * 1000.0f);
          if (got < 1000) strcpy(v, "FAILED");
          else snprintf(v, 24, "%.1f MBIT/S", mbps);
          break;
        }
      }
      Serial.printf("[netcheck] %s: %s\n", rows[step].label, v);
      step++;
      if (step == N) Serial.println("[netcheck] done");
    }
    ui::setHoldLabel(nullptr);
    if (quit) break;
  }
  radioOff();
}

// =================================================================== setup portal (from a phone)
static String htmlEscape(const char* s) {
  String o;
  for (; *s; s++) {
    switch (*s) {
      case '&': o += "&amp;"; break;
      case '<': o += "&lt;"; break;
      case '>': o += "&gt;"; break;
      case '"': o += "&quot;"; break;
      case '\'': o += "&#39;"; break;
      default: o += *s;
    }
  }
  return o;
}

static const char* const TZ_NAMES[] = {"Pacific", "Mountain", "Arizona", "Central", "Eastern", "Alaska", "Hawaii", "UTC"};
static const char* const TZ_VALUES[] = {"PST8PDT,M3.2.0,M11.1.0", "MST7MDT,M3.2.0,M11.1.0", "MST7",
                                        "CST6CDT,M3.2.0,M11.1.0", "EST5EDT,M3.2.0,M11.1.0", "AKST9AKDT,M3.2.0,M11.1.0",
                                        "HST10", "UTC0"};

static void runPortal() {
  loadNets();
  radioOn(WIFI_AP_STA);
  busy("NETWORKS", "LOOKING FOR", "NETWORKS...");
  int n = WiFi.scanNetworks();
  String seen[16];
  int seenRssi[16];
  bool seenOpen[16];
  int nSeen = 0;
  for (int i = 0; i < n && nSeen < 16; i++) {  // results come strongest first
    String s = WiFi.SSID(i);
    if (!s.length()) continue;
    bool dup = false;
    for (int k = 0; k < nSeen; k++) dup |= seen[k] == s;
    if (dup) continue;
    seen[nSeen] = s;
    seenRssi[nSeen] = WiFi.RSSI(i);
    seenOpen[nSeen] = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
    nSeen++;
  }
  WiFi.scanDelete();
  Serial.printf("[wifi] portal: %d networks listed\n", nSeen);

  char ssid[16];
  apName(ssid);
  String pass = apKey;  // the key this session started with (a change applies next time)
  WiFi.softAP(ssid, apKey);
  delay(200);
  DNSServer dns;
  dns.start(53, "*", WiFi.softAPIP());
  WebServer srv(80);
  String msg;
  bool changed = false;

  auto page = [&]() {
    String h;
    h.reserve(4096);
    h += F("<!doctype html><html><head><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
           "<title>Shark Arcade Wi-Fi</title><style>body{font-family:sans-serif;max-width:420px;margin:16px auto;padding:0 12px;"
           "background:#111;color:#eee}h1{font-size:20px}h2{font-size:16px;margin-top:24px}input,select,button{font-size:16px;"
           "padding:8px;margin:4px 0;width:100%;box-sizing:border-box;border-radius:6px;border:1px solid #555;background:#222;color:#eee}"
           "button{background:#1e6fd9;border:0}.del{background:#a33;width:auto;padding:4px 10px;margin-left:8px}"
           ".row{display:flex;justify-content:space-between;align-items:center;padding:6px 0;border-bottom:1px solid #333}"
           ".msg{background:#264;padding:8px;border-radius:6px}"
           ".net{display:flex;justify-content:space-between;background:#222;border:1px solid #444;text-align:left}"
           ".net.on{border-color:#1e6fd9;background:#16304f}</style>"
           "<script>function pick(b){document.querySelectorAll('.net').forEach(e=>e.classList.remove('on'));"
           "b.classList.add('on');document.getElementById('s').value=b.dataset.s;document.getElementById('p').focus();}</script>"
           "</head><body><h1>Shark Arcade Wi-Fi</h1>");
    if (msg.length()) h += "<p class=msg>" + htmlEscape(msg.c_str()) + "</p>";
    h += F("<h2>Saved networks</h2>");
    if (!nNets) h += F("<p>None yet.</p>");
    for (int i = 0; i < nNets; i++) {
      h += "<div class=row><span>" + htmlEscape(nets[i].ssid) + "</span><form method=post action=/del style='margin:0'>"
           "<input type=hidden name=i value=" + String(i) + "><button class=del>Delete</button></form></div>";
    }
    h += F("<h2>Add a network</h2>");
    if (nSeen) {
      h += F("<p style='color:#aaa;margin:4px 0'>Tap a network, or type the name below:</p>");
      for (int i = 0; i < nSeen; i++) {
        int bars = seenRssi[i] >= -55 ? 4 : seenRssi[i] >= -67 ? 3 : seenRssi[i] >= -75 ? 2 : 1;
        h += "<button type=button class=net data-s=\"" + htmlEscape(seen[i].c_str()) +
             "\" onclick=\"pick(this)\"><span>" + htmlEscape(seen[i].c_str()) + "</span><span>" +
             String("▂▄▆█").substring(0, bars * 3) +  // each bar glyph is 3 UTF-8 bytes
(seenOpen[i] ? " open" : " 🔒") + "</span></button>";
      }
    } else h += F("<p style='color:#aaa'>No networks found nearby. Type the name below.</p>");
    h += F("<form method=post action=/add><input id=s name=s placeholder='Network name' required maxlength=32>"
           "<input id=p name=p type=password placeholder='Password (blank if open)' maxlength=63>"
           "<button>Save network</button></form><h2>Time</h2><form method=post action=/tz><select name=z>");
    for (int i = 0; i < 8; i++) {
      h += "<option value=" + String(i);
      if (!strcmp(tz, TZ_VALUES[i])) h += " selected";
      h += ">" + String(TZ_NAMES[i]) + "</option>";
    }
    h += F("</select><label><input type=checkbox name=b value=1 style='width:auto'");
    if (bootSync) h += " checked";
    h += F("> Sync the clock at power-on</label><button>Save time settings</button></form>"
           "<h2>Shark network key</h2><p style='color:#aaa;margin:4px 0'>Used to join the Nano's own network "
           "(this setup page, hotspot, firmware update). 8-63 characters. The Nano's screen shows letters in capitals, "
           "so digits or capitals are easiest to read back.</p><form method=post action=/key>"
           "<input name=k required minlength=8 maxlength=63 value=\"");
    h += htmlEscape(apKey);
    h += F("\"><button>Save key</button></form>"
           "<p style='color:#888'>Up to 5 networks. When done, hold the middle button on the Nano.</p></body></html>");
    return h;
  };
  auto back = [&]() {
    srv.sendHeader("Location", "/", true);
    srv.send(303, "text/plain", "");
  };
  srv.on("/", HTTP_GET, [&]() { srv.send(200, "text/html", page()); });
  srv.on("/add", HTTP_POST, [&]() {
    String s = srv.arg("s"), p = srv.arg("p");
    s.trim();
    if (!s.length() || s.length() > 32) msg = "Network name must be 1-32 characters.";
    else if (p.length() && (p.length() < 8 || p.length() > 63)) msg = "Wi-Fi passwords are 8-63 characters.";
    else if (!addNet(s.c_str(), p.c_str())) msg = "List is full (5). Delete one first.";
    else { msg = "Saved " + s + "."; changed = true; }
    back();
  });
  srv.on("/del", HTTP_POST, [&]() {
    int i = srv.arg("i").toInt();
    if (i >= 0 && i < nNets) { msg = String("Deleted ") + nets[i].ssid + "."; delNet(i); changed = true; }
    back();
  });
  srv.on("/key", HTTP_POST, [&]() {
    String k = srv.arg("k");
    if (k.length() < 8 || k.length() > 63) msg = "The key must be 8-63 characters.";
    else {
      saveApKey(k.c_str());
      msg = "Key saved. It takes effect the next time the Nano starts its network.";
    }
    back();
  });
  srv.on("/tz", HTTP_POST, [&]() {
    int z = srv.arg("z").toInt();
    if (z >= 0 && z < 8) strcpy(tz, TZ_VALUES[z]);
    bootSync = srv.arg("b") == "1";
    saveNets();
    applyTz();
    msg = "Time settings saved.";
    back();
  });
  srv.onNotFound([&]() {  // captive portal: send every other URL to the setup page
    srv.sendHeader("Location", "http://192.168.4.1/", true);
    srv.send(302, "text/plain", "");
  });
  srv.begin();
  Serial.printf("[wifi] setup portal up: join %s\n", ssid);

  in::waitAllReleased();
  ui::setHoldLabel("DONE");
  for (;;) {
    dns.processNextRequest();
    srv.handleClient();
    in::update();
    in::touch();
    if (ui::holdS()) break;
    clear();
    ui::header("PHONE SETUP");
    char b[24];
    text(0, 9, "1 JOIN WI-FI:");
    text(4, 16, ssid);
    text(4, 23, "KEY");
    marquee(20, 23, 44, pass.c_str());
    text(0, 31, "2 PAGE OPENS, OR");
    text(4, 38, "192.168.4.1");
    snprintf(b, sizeof(b), "SAVED %d/%d", nNets, MAX_NETS);
    text(0, 43, WiFi.softAPgetStationNum() ? "PHONE CONNECTED" : b);
    show();
    delay(5);
  }
  ui::setHoldLabel(nullptr);
  srv.stop();
  dns.stop();
  radioOff();
  if (changed) ui::notice("SAVED", "", 700);
}

static void networksMenu() {
  int sel = 0;
  for (;;) {
    loadNets();
    sel = ui::menu("NETWORKS", nNets + 1, sel,
                   [](int i, char* b) {
                     if (i == 0) strcpy(b, "ADD (PHONE)");
                     else snprintf(b, 20, "%s", nets[i - 1].ssid);
                   },
                   [](int i, char* b) { strcpy(b, i == 0 ? "" : "DEL"); });
    if (sel < 0) return;
    if (sel == 0) runPortal();
    else if (ui::confirm("DELETE NETWORK?")) delNet(sel - 1);
  }
}

// =================================================================== firmware update
static void firmwareUpdate() {
  loadNets();
  bool ownAp = true;
  if (nNets) ownAp = !connectUi("FW UPDATE");
  char ssid[16], code[7];
  apName(ssid);
  randomDigits(code, 6);
  if (ownAp) {
    radioOn(WIFI_AP);
    WiFi.softAP(ssid, apKey);
    delay(200);
  }
  WebServer srv(80);
  HTTPUpdateServer updater;
  updater.setup(&srv, "/update", "admin", code);
  srv.on("/", HTTP_GET, [&]() {
    srv.sendHeader("Location", "/update", true);
    srv.send(302, "text/plain", "");
  });
  srv.begin();
  IPAddress ip = ownAp ? WiFi.softAPIP() : WiFi.localIP();
  Serial.printf("[wifi] firmware update page at http://%s/update\n", ip.toString().c_str());

  in::waitAllReleased();
  ui::setHoldLabel("CANCEL");
  for (;;) {
    srv.handleClient();
    in::update();
    in::touch();
    if (!Update.isRunning() && ui::holdS()) break;
    clear();
    ui::header("FW UPDATE");
    char b[24];
    if (Update.isRunning()) {
      int pct = Update.size() ? (int)((uint64_t)Update.progress() * 100 / Update.size()) : 0;
      textCentered(14, "UPLOADING");
      snprintf(b, sizeof(b), "%d%%", pct);
      textCentered(22, b, 1);
      rect(2, 30, 60, 6);
      fillRect(3, 31, pct * 58 / 100, 4);
      textCentered(40, "DON'T SWITCH OFF");
    } else {
      int y = 9;
      if (ownAp) {
        snprintf(b, sizeof(b), "JOIN %s", ssid);
        text(0, y, b);
        text(0, y + 7, "KEY");
        marquee(16, y + 7, 48, apKey);
        y += 14;
      } else {
        text(0, y, "ON THE SAME WI-FI");
        y += 7;
      }
      text(0, y, "BROWSE TO:");
      ipStr(ip, b);
      text(0, y + 7, b);
      text(0, y + 14, "/UPDATE");
      snprintf(b, sizeof(b), "ADMIN / %s", code);
      text(0, min(y + 21, 43), b);
    }
    show();
    delay(5);
  }
  ui::setHoldLabel(nullptr);
  srv.stop();
  radioOff();
}

// =================================================================== hotspot / repeater
static void hotspot() {
  bgStop();  // never share the radio with the background time sync
  if (!connectUi("HOTSPOT")) return;
  char ssid[16];
  apName(ssid);
  WiFi.setSleep(false);  // power save on the uplink makes forwarding very slow

  // DNS to hand out: the uplink's own DNS server, or a public one if it has none.
  IPAddress dns = WiFi.dnsIP(0);
  if (dns == IPAddress(0, 0, 0, 0)) dns = IPAddress(1, 1, 1, 1);
  const IPAddress apIp(192, 168, 71, 1), mask(255, 255, 255, 0), lease(192, 168, 71, 10);
  // Same order as the framework's WiFiExtender example: begin -> config -> create -> wait -> NAT.
  bool okBegin = WiFi.AP.begin();
  bool okCfg = WiFi.AP.config(apIp, apIp, mask, lease, IPAddress(1, 1, 1, 1));
  bool okCreate = WiFi.AP.create(ssid, apKey, WiFi.channel());
  bool okStart = WiFi.AP.waitStatusBits(ESP_NETIF_STARTED_BIT, 2000);
  bool okNat = WiFi.AP.enableNAPT(true);
  WiFi.STA.setDefault();  // traffic from hotspot clients must leave through the uplink, not the AP
  NetworkInterface* def = Network.getDefaultInterface();
  Serial.printf("[hotspot] default route via %s\n", def ? def->desc() : "(none)");
  esp_netif_dns_info_t offered = {};
  esp_netif_get_dns_info(WiFi.AP.netif(), ESP_NETIF_DNS_MAIN, &offered);
  Serial.printf("[hotspot] begin=%d config=%d create=%d started=%d nat=%d\n", okBegin, okCfg, okCreate, okStart, okNat);
  Serial.printf("[hotspot] uplink %s ip %s gw %s dns %s ch %d\n", WiFi.SSID().c_str(), WiFi.localIP().toString().c_str(),
                WiFi.gatewayIP().toString().c_str(), WiFi.dnsIP(0).toString().c_str(), (int)WiFi.channel());
  Serial.printf("[hotspot] ap %s %s, dns offered to clients %s\n", ssid, WiFi.AP.localIP().toString().c_str(),
                IPAddress(offered.ip.u_addr.ip4.addr).toString().c_str());
  if (!(okBegin && okCfg && okCreate && okStart && okNat)) {
    radioOff();
    ui::notice("HOTSPOT FAILED", okNat ? "AP SETUP" : "NAT", 1800);
    return;
  }
  // Keep NAT in step with the uplink (re-enable after it reconnects), and log clients joining.
  network_event_handle_t evId = Network.onEvent([](arduino_event_id_t e, arduino_event_info_t info) {
    switch (e) {
      case ARDUINO_EVENT_WIFI_STA_GOT_IP:
        WiFi.AP.enableNAPT(true);
        Serial.println("[hotspot] uplink back, NAT on");
        break;
      case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
        Serial.println("[hotspot] uplink lost");
        break;
      case ARDUINO_EVENT_WIFI_AP_STAIPASSIGNED:
        Serial.printf("[hotspot] client got %s\n", IPAddress(info.wifi_ap_staipassigned.ip.addr).toString().c_str());
        break;
      default: break;
    }
  });

  // Does the uplink itself reach the internet? (A login-page network won't.)
  auto checkUplink = []() -> int {  // 1 ok, 0 no internet, -1 login page
    HTTPClient http;
    http.setTimeout(4000);
    http.begin("http://connectivitycheck.gstatic.com/generate_204");
    int code = http.GET();
    http.end();
    Serial.printf("[hotspot] uplink internet check: HTTP %d\n", code);
    return code == 204 ? 1 : code > 0 ? -1 : 0;
  };
  int uplinkNet = checkUplink();

  // DNS handed to clients. Default: 1.1.1.1 with 8.8.8.8 as backup. L switches to the uplink router's
  // DNS (for networks that block public DNS). Phones pick up a change when they rejoin.
  static const char* const DNS_NAMES[] = {"1.1.1.1+8.8.8.8", "ROUTER"};
  int dnsMode = 0;
  uint32_t dnsShownUntil = 0;
  auto applyDns = [&](int mode) {
    IPAddress main = mode == 0 ? IPAddress(1, 1, 1, 1) : dns;
    WiFi.AP.config(apIp, apIp, mask, lease, main);  // restarts the DHCP server with the new main DNS
    esp_err_t backupErr = ESP_OK;
    if (mode == 0) {
      esp_netif_dns_info_t b = {};
      b.ip.type = ESP_IPADDR_TYPE_V4;
      b.ip.u_addr.ip4.addr = static_cast<uint32_t>(IPAddress(8, 8, 8, 8));
      backupErr = esp_netif_set_dns_info(WiFi.AP.netif(), ESP_NETIF_DNS_BACKUP, &b);
    }
    WiFi.AP.enableNAPT(true);
    Serial.printf("[hotspot] DNS for clients: %s (backup 8.8.8.8: %s)\n", main.toString().c_str(),
                  mode != 0 ? "n/a" : backupErr == ESP_OK ? "set" : esp_err_to_name(backupErr));
  };
  applyDns(0);

  // Test page for a phone on the hotspot: http://192.168.71.1 -> reports results back to the Nano.
  WebServer srv(80);
  char testResult[24] = "";
  String testPage = F(
        "<!doctype html><meta name=viewport content='width=device-width,initial-scale=1'>"
        "<title>Shark hotspot test</title><body style='font-family:sans-serif;background:#111;color:#eee;padding:12px'>"
        "<h2>Shark hotspot test</h2><div id=o>Testing...</div><script>"
        "async function t(u){const c=new AbortController();const k=setTimeout(()=>c.abort(),7000);const s=Date.now();"
        // /cdn-cgi/trace answers plain HTTP with no redirect, so the IP tests never need DNS.
        // (redirect:'manual' is not allowed together with no-cors - it made every test fail instantly.)
        "try{await fetch(u+'?'+s,{mode:'no-cors',cache:'no-store',signal:c.signal});return Date.now()-s}"
        "catch(e){return -1}finally{clearTimeout(k)}}"
        "(async()=>{const r={ip:await t('http://1.1.1.1/cdn-cgi/trace'),ip2:await t('http://1.0.0.1/cdn-cgi/trace'),"
        "dns:await t('http://connectivitycheck.gstatic.com/generate_204')};"
        "const f=v=>v<0?'<b style=color:#f66>FAILED</b>':'<b style=color:#6f6>OK</b> ('+v+' ms)';"
        "document.getElementById('o').innerHTML='Internet by IP (1.1.1.1): '+f(r.ip)+'<br>Internet by IP (1.0.0.1): '+f(r.ip2)"
        "+'<br>Internet by name (google check): '+f(r.dns)+'<p>Results were sent to the Nano.</p>';"
        "fetch('/report?ip='+r.ip+'&dns='+r.dns+'&gw='+r.ip2)})()</script>");
  srv.on("/", HTTP_GET, [&]() { srv.send(200, "text/html", testPage); });
  srv.on("/report", HTTP_GET, [&]() {
    int ip = srv.arg("ip").toInt(), dn = srv.arg("dns").toInt(), gw = srv.arg("gw").toInt();
    Serial.printf("[hotspot] phone test: 1.1.1.1 %d ms, 1.0.0.1 %d ms, by-name %d ms (-1 = failed)\n", ip, gw, dn);
    snprintf(testResult, sizeof(testResult), "IP%s%s DNS%s", ip >= 0 ? "+" : "-", gw >= 0 ? "+" : "-", dn >= 0 ? "+" : "-");
    in::touch();  // wake the screen so the result shows
    srv.send(200, "text/plain", "ok");
  });
  srv.begin();

  uint32_t start = millis();
  bool screenOff = false;
  in::waitAllReleased();
  ui::setHoldLabel("STOP");
  for (;;) {
    srv.handleClient();
    in::update();
    if (in::pressed(BL) && !screenOff) {
      dnsMode = (dnsMode + 1) % 2;
      applyDns(dnsMode);
      dnsShownUntil = millis() + 2500;
    }
    if (screenOff) {
      if (in::anyPressed() || millis() - in::lastActivity() < 500) {  // button, or a phone test result
        disp::setPower(true);
        screenOff = false;
        in::waitAllReleased();
        in::touch();
      }
      delay(50);
      continue;
    }
    if (ui::holdS()) break;
    if (in::tapped(BS)) {  // re-check the uplink's internet
      busy("HOTSPOT", "CHECKING", "INTERNET...");
      uplinkNet = checkUplink();
    }
    if (millis() - in::lastActivity() > 30000) {
      disp::setPower(false);
      screenOff = true;
      continue;
    }
    clear();
    ui::header("HOTSPOT");
    char b[24];
    snprintf(b, sizeof(b), "SSID %s", ssid);
    text(0, 9, b);
    text(0, 16, "KEY");
    marquee(16, 16, 48, apKey);  // long keys scroll in their slot
    bool up = WiFi.status() == WL_CONNECTED;
    text(0, 24, "VIA");
    if (up) {
      marquee(16, 24, 33, WiFi.SSID().c_str());  // stops 3 px short of the signal bars
      signalBars(52, 21, WiFi.RSSI());
    } else text(16, 24, "(LOST)");
    snprintf(b, sizeof(b), "CLIENTS %d", WiFi.softAPgetStationNum());
    text(0, 32, b);
    uint32_t m = (millis() - start) / 60000;
    snprintf(b, sizeof(b), "%luH%02luM", (unsigned long)(m / 60), (unsigned long)(m % 60));
    textRight(63, 32, b);
    if (millis() < dnsShownUntil) {
      text(0, 40, DNS_NAMES[dnsMode]);  // DNS now offered; phones need to rejoin
    } else if (testResult[0]) {
      text(0, 40, testResult);  // phone test, e.g. "IP+ DNS- GW+"
    } else {
      text(0, 40, uplinkNet > 0 ? "NET OK" : uplinkNet < 0 ? "LOGIN?" : "NO NET");
      textRight(63, 40, "S:TEST");
    }
    show();
    delay(50);
  }
  if (screenOff) disp::setPower(true);
  ui::setHoldLabel(nullptr);
  Network.removeEvent(evId);
  WiFi.AP.enableNAPT(false);
  radioOff();
}

// =================================================================== menu + serial
void wlanSerialHotspot() {  // serial "hotspot" command, for testing
  hotspot();
}

void wlanSerialScan() {
  bgStop();
  radioOn(WIFI_STA);
  int n = WiFi.scanNetworks(false, true);
  Serial.printf("[wifi] %d networks\n", n);
  for (int i = 0; i < n; i++)
    Serial.printf("  %4d dBm  ch%2d  %-6s  %s\n", (int)WiFi.RSSI(i), (int)WiFi.channel(i), encName(WiFi.encryptionType(i)),
                  WiFi.SSID(i).length() ? WiFi.SSID(i).c_str() : "(hidden)");
  WiFi.scanDelete();
  radioOff();
}

static void sharkKeyScreen() {
  in::waitAllReleased();
  ui::setHoldLabel("BACK");
  for (;;) {
    in::update();
    if (ui::holdS()) break;
    if (in::pressed(BL)) {
      ui::setHoldLabel(nullptr);
      if (ui::confirm("NEW RANDOM KEY?")) {
        char k[9];
        randomDigits(k, 8);
        saveApKey(k);
      }
      in::waitAllReleased();
      ui::setHoldLabel("BACK");
    }
    clear();
    ui::header("SHARK KEY");
    char ssid[16];
    apName(ssid);
    text(0, 10, "NETWORK");
    text(4, 17, ssid);
    text(0, 26, "KEY");
    marquee(4, 33, 60, apKey);
    textCentered(42, "L: NEW  (PHONE: SET)");
    show();
    delay(20);
  }
  ui::setHoldLabel(nullptr);
}

void wlanMenu() {
  bgStop();
  loadNets();
  int sel = 0;
  for (;;) {
    sel = ui::menu(
        "WI-FI", 10, sel,
        [](int i, char* b) {
          static const char* L[] = {"SCANNER", "SIGNAL METER", "CHANNELS", "NET CHECK", "HOTSPOT",
                                    "FW UPDATE", "SYNC TIME", "NETWORKS", "BOOT SYNC", "SHARK KEY"};
          strcpy(b, L[i]);
        },
        [](int i, char* b) {
          b[0] = 0;
          if (i == 6) ui::clk::format(b);
          if (i == 7) sprintf(b, "%d", nNets);
          if (i == 8) strcpy(b, bootSync ? "ON" : "OFF");
        });
    if (sel < 0) return;
    switch (sel) {
      case 0: scanner(); break;
      case 1: signalMeterPick(); break;
      case 2: channels(); break;
      case 3: netCheck(); break;
      case 4: hotspot(); break;
      case 5: firmwareUpdate(); break;
      case 6: syncTimeUi(); break;
      case 7: networksMenu(); break;
      case 8: bootSync = !bootSync; saveNets(); break;
      case 9: sharkKeyScreen(); break;
    }
    loadNets();
  }
}
