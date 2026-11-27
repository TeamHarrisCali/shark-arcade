# Shark Arcade

Games and tools firmware for the BLEShark Nano hardware
(Seeed XIAO ESP32-C3, 0.66" 64x48 SSD1306 OLED, three buttons L / S / R, IR LED + receiver, LiPo battery).
All pentest features are gone. Wi-Fi is only on while a WI-FI tool is open, plus a few seconds at power-on for time sync if you've saved a network. Bluetooth only starts when you open the BLUETOOTH menu (keyboard / media remote for your own devices).

## Controls everywhere

| Action | Buttons |
|---|---|
| Move up / down in menus | L / R |
| Pick | tap S (middle) |
| **Back / quit** (menus, games, tools) | **hold S** about 1 second (a bar fills along the top) |
| Sleep (main menu) | hold S, or pick SLEEP. Any button wakes it. |

## Main menu

An icon carousel (L/R to slide, tap S to open): **GAMES**, **TOOLS**, **BLUETOOTH**, **IR REMOTE**, **SETTINGS**, **SLEEP**.
List menus slide in when you open them and slide back when you go back. The highlight glides between rows, and long names scroll sideways.
Sleep and wake play an old-TV "collapse to a dot" effect.

### Bluetooth

Opening BLUETOOTH turns the radio on. The Nano shows up as a keyboard called **Shark Arcade**: pair it from your phone or PC's Bluetooth settings (no PIN). It stays on, and stays connected, until you pick **BT OFF**, which restarts the Nano. While Bluetooth is on, Sleep only blanks the screen so the connection isn't dropped.

| Tool | Controls |
|---|---|
| Clicker | Pick a mode first. **Slides**: L/R = previous/next (arrow keys), S = black screen (B). It shows the slide number and a presentation timer. **Pages**: Page Up/Down. **Scroll**: arrow Up/Down. In Pages/Scroll, S = Space. |
| Media | L/R = volume down/up (hold to repeat), tap S = play/pause, double-tap S = next track |
| Macro keys | 8 one-press shortcuts, sent with tap S. Defaults: Copy, Paste, Undo, Alt+Tab, Lock PC, Teams mute, Snip, Desktop. *EDIT KEYS...* lets you pick any slot from 28 shortcuts (Ctrl/Win combos, Teams and Zoom mute and camera, Task Manager, F5, Enter, Esc...). |
| Jiggler | Nudges the mouse 1 px and straight back every 15 s / 30 s / 1 min / 2 min / 4 min (L/R), so the PC doesn't go idle. Tap S = pause/resume. The screen blanks after 30 s and keeps jiggling, and any button wakes it. |
| Pairing | Shows the connection status. S = forget all paired devices. |

### Wi-Fi

2.4 GHz only (the ESP32-C3 has no 5 GHz). It can't act as a USB Wi-Fi adapter, because the C3's USB port only does serial.

| Tool | What it does |
|---|---|
| Networks | **ADD (PHONE)**: the Nano starts its own network (`SHARK-xxxx`, key shown on screen). Join it from your phone and a setup page opens, or browse to 192.168.4.1. Add up to 5 networks (with case-sensitive passwords), delete them, pick a time zone, and turn power-on time sync on or off. Hold S when done. Selecting a saved network on the Nano deletes it. |
| Scanner | Nearby networks, strongest first, with signal in dBm. Pick one for channel, security, BSSID and full name. S = signal meter. |
| Signal meter | Large live dBm reading, % and a 64-sample graph for one access point (tracked by BSSID). Screen stays on, so you can walk the space to find dead spots. |
| Channels | Load per 2.4 GHz channel (solid bar = has its own access points, outline = overlap from neighbours) and the best of 1 / 6 / 11. S = rescan. |
| Net check | Connects to the strongest saved network and checks: SSID, signal and channel, IP, gateway, DNS, ping gateway, ping 1.1.1.1, DNS lookup, public IP (api.ipify.org) and a 1 MB download speed test (speedtest.tele2.net). L/R scroll, S re-runs. |
| Hotspot | Joins a saved network and shares it as `SHARK-xxxx` (Shark key, NAT on 192.168.71.x). Clients get DNS **1.1.1.1 with 8.8.8.8 as backup**. L switches to the uplink router's DNS for networks that block public DNS; phones pick it up when they rejoin. Shows clients, uptime and whether the uplink reaches the internet (S = re-test; "UPLINK LOGIN?" means the network wants a sign-in page). **Phone test page:** browse to http://192.168.71.1 while connected; it checks the internet by IP and by name and shows the result on the Nano (e.g. `IP++ DNS+`). The screen blanks after 30 s and keeps sharing. Expect a few Mbps. |
| Shark key | One key for all the Nano's own networks (setup page, hotspot, firmware update). Set it on the phone setup page (8-63 characters), or press L here for a new random one. It takes effect the next time the Nano starts its network. |
| FW update | Hosts an update page: on your saved Wi-Fi if one is in range, otherwise on its own network. Browse to the IP shown + `/update`, log in as `admin` with the 6-digit code on screen, and upload `.pio\build\bleshark\firmware.bin`. It restarts into the new version. |
| Sync time | Connects, gets the time from pool.ntp.org, and turns Wi-Fi off. |
| Boot sync | On/off: sync the clock in the background at power-on (gives up after 30 s). |

Saved Wi-Fi passwords are stored in the Nano's settings flash (not encrypted). Delete them before you lend or give away the Nano.

The Nano presents three HID reports: keyboard, media keys and mouse. If you paired it before this version, remove "Shark Arcade" from the phone or PC and pair again, because hosts cache the old report layout.

### Games (13)

| Game | Controls | Notes |
|---|---|---|
| Flappy | S flap | Gap narrows as you score |
| Runner | S jump, L duck (in the air: fast fall) | T-Rex style |
| Breakout | L/R move, S launch | 8 levels (two-hit and unbreakable bricks), extra ball every 3 levels, then loops faster |
| Pong | L/R move | You vs CPU, first to 7 |
| Snake | L turn left, R turn right | Turns are relative to the snake |
| Invaders | L/R move, S fire | |
| Blocks | L/R move, S rotate, L+R hard drop | Tetris-style |
| 2048 | L left, R right, S down, L+R up | Moves happen when you let go |
| Mines | L/R move cursor, S open, L+R flag | 10x7, 10 mines; best = fastest time |
| Dungeon | L/R turn, S step / attack | Roguelike: find the stairs, potions heal, level up from kills |
| Simon | repeat the pattern on L / S / R | |
| Reaction | press any button on GO | 5 rounds, best = lowest average ms |
| Life | L/R speed, S new seed | Toy, no score |

High scores are saved and shown in the games list.

### Tools

| Tool | Controls |
|---|---|
| Pomodoro | S start/pause, L/R set focus minutes (before starting), then L reset, R skip. 25/5 with a 15-minute break every 4. Screen flashes at the end. |
| Stopwatch | S start/stop, L lap (running) or reset (stopped) |
| Countdown | L/R set time, S start/pause, L reset. Flashes when done. |
| Dice | L/R pick D4/D6/2D6/D8/D10/D12/D20/D100, S roll |
| Coin flip | S flip, L clear tally |

### IR Remote

- **TV PRESETS**: Samsung, LG and Sony (power, volume, channel, mute, input). These codes are standard but untested on your TVs.
- **MY REMOTES**: 6 remote profiles, 8 keys each (POWER, VOL+, VOL-, CH+, CH-, MUTE, INPUT, OK by default). Pick an empty key to learn it: point the real remote at the Nano and press the key. Then **S** saves, **L** retries, **R** test-sends. You can rename keys and remotes or delete a remote.
- **ANALYZER**: shows the protocol (NEC / Samsung / Sony / raw), the code, timing and a waveform of any remote you point at it. **S** replays the last signal.
- **IR SETUP**: finds the pins (runs automatically the first time):
  1. Point any remote at the Nano and press buttons, which finds the receiver.
  2. Hold your hand about 5 cm in front of the Nano, and it test-fires each pin until the receiver hears its own LED.
  3. If that fails, it switches to manual: watch the LED through a phone camera (IR shows up as purple) and press **S** when it flashes.

### Settings

Brightness, Flip screen, Screensaver (Off / Random / Shark / Stars / Matrix / Bounce / Pipes / Clock / Life), Preview saver, Saver after (15 s to 4 min), Auto sleep (2 to 30 min, or never), Clock, Night dim (on/off, hours, level), Battery (auto-detect / pick the pin / none, with live voltages), Low batt sleep (off / 5 / 10 / 15 %), Button setup, IR setup, Find display, Clear scores, Info.

**Clock:** the ESP32 has no battery-backed clock. The time survives sleep, but not switching the Nano off. Set it in Settings > Clock, or over USB serial with `time HH:MM`.

**Night dim:** between the set hours (default 21 to 7) the screen drops to the night level. It needs the clock set.

## Power

- **Sleep** is ESP32 light sleep with the screen off, which draws about half a milliamp. Any button wakes it, and the clock keeps running.
- The screensaver starts after the "saver after" time in any menu. The Nano then sleeps after the "auto sleep" time.
- While it's plugged into a computer, sleep only blanks the screen, so COM3 stays usable. Real light sleep drops the USB link, which sometimes needed a power cycle to recover.
- **Battery** is read through a 1:2 divider on the pin found at first boot (GPIO4 on this unit). A battery icon is shown in the title bars. At the low-battery level it shows a warning and sleeps.

## Hardware found on this unit

| What | GPIO |
|---|---|
| OLED SDA / SCL | 6 / 7 (I2C 0x3C) |
| Buttons L / R / S | 9 / 20 / 8 (active low) |
| Battery sense | 4 |
| IR receiver / LED | found by IR SETUP |

To redo button setup: **Settings > Button setup**, or hold any button while switching on.

## Build and flash (this PC)

```powershell
cd SharkArcade   # from the repository root
py -3.11 -m platformio run -t upload --upload-port COM3
```

Uploading keeps your settings, scores and remotes. Only `-t erase` wipes them.
If you see *"Could not open COM3 ... Access is denied"*, another program has the port open.
To go back to stock: InfiShark's web flasher, flasher.infishark.com.

## Serial console (115200 baud)

`py -3.11 -m platformio device monitor`. Commands: `info`, `time HH:MM`, `bat` (re-detect battery), `recal`, `rescan`, `scores-reset`, `wifiscan`, `bt` (start Bluetooth), `key l|r|s [ms]` (virtual button press, for testing), `irrecover <hexaddr> <slot>` (one-off rescue of a remote from raw flash).

**Partition layout:** since the Wi-Fi version this uses `min_spiffs.csv`: two 1.9 MB app slots (needed for browser updates) and a 128 KB file area for IR remotes. Settings, scores and pins live in NVS and aren't affected by the switch. IR remotes saved under the old layout can be rescued from raw flash with `irrecover` (find the block's address first by reading the old file area with esptool).
Serial only works while the Nano is awake, and only in menus.

## Code layout

| File | What it is |
|---|---|
| `src/display.*` | SSD1306 64x48 driver, framebuffer, 3x5 font, lines and circles, overlay hook |
| `src/hw.*` | Pin discovery, button calibration, debounced input (taps, long holds, L/R chords), battery, light sleep, settings and scores |
| `src/ui.*` | Menus, hold-to-quit bar, number and text pickers, clock, night dim, idle / screensaver / sleep |
| `src/saver.cpp` | Screensavers and the boot animation |
| `src/game.*` | Game list, title and game-over screens, `LRPad` helper |
| `src/games_a.cpp` | Flappy, Runner, Breakout (levels), Pong |
| `src/games_b.cpp` | Snake, Invaders, Blocks, Life |
| `src/games_c.cpp` | 2048, Mines, Simon, Reaction |
| `src/dungeon.cpp` | Dungeon |
| `src/tools.*` | Pomodoro, Stopwatch, Countdown, Dice, Coin |
| `src/bt.*` | BLE HID keyboard + media keys (NimBLE), clicker, media remote, macro keys, pairing |
| `src/wlan.*` | Wi-Fi: saved networks + phone setup page, time sync, scanner, signal meter, channels, net check, hotspot (NAT), browser firmware update |
| `src/ir.*` | IR pin setup, capture and replay, NEC/Samsung/Sony decoding, presets, saved remotes (LittleFS), analyzer |
| `src/main.cpp` | Boot, main menu, settings, serial commands |

To add a game: write `void runMyGame()` (call `quitHeld()` once per frame), declare it in `game.h`, and add a row to `GAMES[]` in `game.cpp`.
