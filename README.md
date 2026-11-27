# Shark Arcade

> **AI-generated project.** All of the code and documentation in this repository were written by an AI coding assistant ([Claude Code](https://claude.com/claude-code)), directed and tested on real hardware by a human. Review it before relying on it.

**Turning a pocket Wi-Fi/Bluetooth pentest gadget into a pocket arcade and everyday tool.**

The [BLEShark Nano](https://docs.infishark.com/) is a palm-sized wireless security multi-tool built around a Seeed XIAO ESP32-C3, a tiny 0.66" OLED and three buttons. Shark Arcade is a from-scratch replacement firmware that drops every attack feature and keeps the hardware: 13 games, desk tools, a Bluetooth presentation clicker and media remote, a learning IR remote, and a set of Wi-Fi diagnostics, all driven by three buttons on a 64×48 pixel screen.

> Not affiliated with InfiShark. Flashing this replaces the stock firmware; you can go back with InfiShark's web flasher at flasher.infishark.com.

## What it does

| Area | Highlights |
|---|---|
| **Games (13)** | Flappy, Runner, Breakout (8 levels), Pong vs CPU, Snake, Invaders, Blocks, 2048, Mines, Dungeon (a tiny roguelike), Simon, Reaction timer, Game of Life. High scores are saved. |
| **Tools** | Pomodoro, stopwatch with laps, countdown, dice (D4–D100, 2D6), coin flip |
| **Bluetooth** | Shows up as a keyboard + media keys + mouse: slide clicker with timer, media remote, 8 one-press macro keys (Copy, Lock PC, Teams mute…), mouse jiggler |
| **Infrared** | Finds its own IR pins, learns remotes (NEC / Samsung / Sony / raw), 6 saved remotes × 8 keys, TV presets, signal analyzer with waveform |
| **Wi-Fi** | Phone-based setup page, scanner, signal meter for finding dead spots, channel congestion graph, one-tap network check (ping, DNS, public IP, speed), NAT hotspot/repeater with a built-in phone test page, firmware update from a browser, NTP clock sync |
| **System** | Auto-detects the display, buttons and battery-sense pin on first boot; battery gauge; light sleep; 7 screensavers; night dimming; animated menus; long text scrolls instead of overlapping |

Everything works with **L / R / S**: L and R move, tap S to pick, **hold S anywhere to go back or quit**.

## Hardware

| Part | Detail |
|---|---|
| MCU | Seeed XIAO ESP32-C3 (RISC-V, 160 MHz, 2.4 GHz Wi-Fi + BLE 5) |
| Display | 0.66" 64×48 SSD1306 over I2C (column offset 32) |
| Input | 3 buttons |
| Other | IR LED + IR receiver, LiPo with a 1:2 sense divider |

The vendor never published the wiring, so the firmware **discovers it**: it scans I2C pin pairs for the display, asks you to press each button, finds the battery divider by testing ADC pins against the internal pulls, and finds the IR LED by firing each free pin and listening for its own reflection. On the unit this was developed on: OLED SDA 6 / SCL 7, buttons 9 / 20 / 8, battery 4, IR RX 10 / TX 21.

## Build and flash

Requires [PlatformIO](https://platformio.org/).

```sh
cd SharkArcade
pio run -t upload            # add --upload-port COMx if needed
```

After the first install, updates can also be uploaded from a browser: **WI-FI → FW UPDATE** on the device.

The full user manual (every screen, every control, serial commands) is in [`SharkArcade/README.md`](SharkArcade/README.md).

## How it was built

The whole firmware was written in a series of sessions with an AI coding assistant ([Claude Code](https://claude.com/claude-code)), with the device plugged in and tested on real hardware throughout. A few habits made that work on a device with a 64×48 screen and no debugger:

- **Drive it over serial.** A `key l|r|s [ms]` command injects virtual button presses, so menus can be walked and bugs reproduced from the PC exactly as a user would hit them.
- **Read the crash dump instead of guessing.** ESP-IDF saves a core dump to flash on every panic; reading it back with `esptool` and resolving addresses with `addr2line` against the ELF pinpointed each crash to a line.
- **Breadcrumbs that survive resets** (`RTC_NOINIT_ATTR`) for crashes that happen while nothing is listening on USB.

### Bugs worth knowing about (ESP32 Arduino core 3.x)

| Symptom | Cause | Fix |
|---|---|---|
| Media keys crashed the device | The Arduino BLE library (NimBLE mode) silently refuses a second characteristic with the same UUID, but HID needs one Input Report (0x2A4D) per report ID. The second one was never registered, and `notify()` asserted. | Insert the extra report characteristics into the service's map directly. |
| Bluetooth crashed on start | `BLEHIDDevice::manufacturer("x")` writes to a characteristic that only `manufacturer()` (no argument) creates. | Call both, in that order. |
| Random panic `udp_new_ip_type … Required to lock TCPIP core` | SNTP left running keeps a DNS lookup pending; the framework's `hostByName()` clears the DNS cache without the lwIP lock, firing that callback on the wrong thread. | Stop SNTP as soon as the clock is set. |
| Hotspot: phones connected but "no internet" | The upstream network handed out a DNS server that wasn't reachable for NATed clients. | Offer 1.1.1.1 with 8.8.8.8 as backup (switchable to the router's DNS). |
| USB stopped responding after sleep | ESP32-C3 light sleep drops the USB-Serial/JTAG link, and it doesn't always come back. | Only blank the screen while USB is connected. |
| Not a bug, a limit | The C3's USB is fixed-function serial/JTAG, so it can't be a USB Wi-Fi adapter. | The NAT hotspot is the substitute. |

## Project layout

```
BLE-Shark-Nano-Reference.md   notes on the original device and its stock features
SharkArcade/
  platformio.ini              board, partitions (min_spiffs: two 1.9 MB app slots for OTA)
  README.md                   full user manual
  src/display.*               SSD1306 driver, 3x5 font, clipping, scrolling text, CRT effect
  src/hw.*                    pin discovery, debounced input, battery, sleep, settings
  src/ui.*                    menus, carousel, pickers, clock, screensaver/idle handling
  src/game*.cpp, dungeon.cpp  the games
  src/tools.*                 timers, dice, coin
  src/bt.*                    BLE HID keyboard / media / mouse tools
  src/ir.*                    IR learning, replay, presets, analyzer
  src/wlan.*                  Wi-Fi tools, setup portal, hotspot, OTA
```

## Notes

- Wi-Fi and Bluetooth are off unless a Wi-Fi or Bluetooth tool is open (plus a few seconds at power-on for clock sync if a network is saved).
- Saved Wi-Fi passwords live unencrypted in the device's settings flash. Clear them before lending the device out.
- Use the network tools only on networks you own or manage.

## License

[MIT](LICENSE)
