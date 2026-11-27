# BLEShark Nano - Reference Document

**Product:** BLEShark Nano (model BLSN001, FCC ID 2BO2S-BLSN001)  
**Maker:** InfiShark Technologies Inc., Thornhill, ON, Canada  
**Type:** Pocket-sized wireless security research multi-tool  
**Radios:** Wi-Fi 2.4 GHz, Bluetooth Low Energy, Infrared  
**Sources:** docs.infishark.com, hackaday.io/project/199277, fccid.io (user manual)

---

## What it is

The BLEShark Nano is a palm-sized multi-tool built for wireless security research, pentesting, and experimentation. It lets you scan, analyze, and test Wi-Fi, Bluetooth Low Energy, and infrared signals from a single handheld device - either from its built-in screen and buttons, or tethered to a computer over USB-C via its SDK/CLI. It is aimed at pentesters, developers, and beginners, and is sold as a tool for ethical hacking, research, and personal use (unauthorized network attacks are illegal).

## Hardware specs

| Item | Detail |
|---|---|
| Microcontroller | XIAO ESP32-C3, 32-bit RISC-V single-core, up to 160 MHz |
| Storage | SPIFFS (configs and payloads) |
| Display | 0.66" 64×48 SSD1306 OLED |
| Battery | 500 mAh, ~10 hours average |
| Power input | 5 V DC, at least 0.5 A (USB-C) |
| Charging indicator | Red LED on top-left of USB-C port; must flip side switch ON to charge |
| Power control | Side slide switch (ON/OFF) |
| Case | 3D-printed, 4 × M3×12 Phillips-head screws |
| Operating temperature | 0°C to 50°C |
| RF exposure | Minimum 20 cm between the radiator and your body |
| Compliance notes | FCC Part 15 Class B digital device; manual carries a prototype/evaluation-purpose disclaimer |

## User interface

### Screen and buttons
- **Display:** small monochrome OLED (64×48) - simple text/menu navigation, not graphics-heavy.
- **Controls:** three buttons, labelled **[L]**, **[R]**, **[S]**:
  - **[L] / [R]** - move through lists, change values
  - **[S]** - select, change/enter a row, or save
- Toggles flip on press; numbers, pickers, and text fields open a small editor where [L]/[R] change the value and [S] saves.

### Main menu structure
The device boots to a **boot screen** (configurable - see Settings). Main menu entries include:

- **Config** - settings editor and file transfer portal
- **Wi-Fi** - scanning, connect tool, AP spam, deauth, captive/evil portal, handshake capture
- **BLE Tools** - BLE scan, BLE spam, Bad-BT
- **IR Menu** - TV-B-Gone, remote, receiver, transmit
- **Shiver / Node Menu** - mesh pairing, execute, sync, chat
- **Apps** - Mini Keypad, TxtViewer, Scroller, Stopwatch, Timer
- **Games** - Flappy Bird, Space Invaders, Pong, Breakout, T-Rex, Racer

### On-device settings (Config -> Settings)
All settings editable on the device, no computer needed. Grouped by category:

**Shiver:** Mesh (on/off), Name (up to 8 chars, falls back to eFuse ID), Devices (paired list)

**WiFi:** WiFi Nets (saved network list), Auto Crack, Deauth Dly (0-50 ms), AP Count (10-500), Evil SSID (up to 32 chars), Portal SSID (up to 32 chars)

**Bluetooth:** Key Delay (1-100 ms), BT Name (up to 20 chars), Keypad (8 Mini Keypad macro slots, up to 24 chars each, e.g. `ctrl+alt+delete`)

**IR:** Remotes (rename/delete captured IR remotes)

**Display:** Brightness (5-255, step 5), Boot Screen (Main Menu, BLE Spam, Node Menu, IR Menu, Wi-Fi, BLE Tools, Games), Screensaver (toggle, timeout, style)

**System:** Emergency (Emergency Mode on/off), Low Batt (5-25%), Updates (Auto Update, Beta), Upload AP (SSID/username/password/Rand Pass for Config -> Transfer)

Bottom of the list: **Reset All** (factory defaults).

### Config -> Transfer (file portal)
Opens the device's own Wi-Fi network; connect a phone/laptop, open the captive portal (or go to **nano.place**), then:

**Upload:** DuckyScript files (Bad-BT), text files (TxtViewer), captive-portal HTML, custom Wi-Fi name lists (CSV)

**Download:** Handshake PCAP (ZIP), Settings JSON (backup/transfer), Portal JSON (captured credentials), Portal HTML, Wi-Fi names CSV

With a Shiver mesh, handshakes, settings, and portal submissions can also be moved between Nanos wirelessly.

### Other UI features
- **Easy setup:** on-device Wi-Fi picker, on-screen keyboard, optional automatic multi-device setup
- **Web Flasher:** install/recover setup firmware from a browser at flasher.infishark.com
- **Auto firmware updates:** OTA check on boot; downloads and installs automatically when near a known Wi-Fi network
- **Emergency Mode:** instantly launches Flappy Bird to exit pentesting mode
- **Screensaver:** five styles - DVD, Cube, Matrix, Life, Pipes

## Features by category

### Pentesting (Wi-Fi / BLE)
- **BLESpam** - spoof BLE advertisements targeting Android, iOS, Windows, or all at once (creates popups on nearby devices)
- **Wi-Fi AP Spam** - broadcast hundreds of fake networks with custom SSIDs
- **Deauth Testing** - inject deauthentication frames on 2.4 GHz networks
- **Deauth Attack Checker** - detect nearby deauth attacks
- **Captive Portal** - custom captive portal on the Nano's own Wi-Fi
- **Evil Portal** - login-style phishing pages for red-team demos
- **Bad-BT** - Bluetooth keyboard emulation with DuckyScript injection (wireless Rubber-Ducky style)
- **Handshake Capture** - record WPA handshakes or PMKIDs (single AP, whole network, or auto-sweep)
- **Crack PSK** - try common passwords against a saved capture
- **Wi-Fi Router** - share upstream network through the Nano's AP and manage clients
- **Detect** - look for recognizable BLE and Wi-Fi devices nearby
- **Wi-Fi Scan** - survey nearby 2.4 GHz APs (SSID, signal, per-device bars)
- **BLE Scan** - discover nearby BLE devices with on-device manufacturer lookup

### Infrared (IR)
- **TV-B-Gone** - turn off almost any TV using a built-in IR code database
- **Remote** - customizable buttons to replace a TV remote
- **Receiver** - decode signals from IR remotes/devices
- **Transmit App** - send IR commands from up to 5 remotes with 8 buttons each

### Shiver mesh (up to 16 paired Nanos)
- **Execute** - dispatch Wi-Fi, BLE, IR, and management commands across all paired devices at once
- **Sync** - copy handshakes, settings, captive-portal JSONs, or files between Nanos
- **Chat** - short text messages between Nanos on the mesh
- **Pair** - wirelessly link multiple Nanos into a private mesh

### Built-in apps
- **Scroller** - control short-video apps (e.g. TikTok) over BLE, with Modify Mode for cursor movement
- **TxtViewer** - scroll through plain text files
- **Mini Keypad** - custom Bluetooth keypad with macro support
- **PC Monitor** - view CPU/GPU/memory stats over BLE (in development)
- **Stopwatch** - millisecond-accurate
- **Timer** - custom timers with flashing screen alerts

### Games
Flappy Bird, Space Invaders, Pong, Breakout, T-Rex, Racer

### Host SDK and CLI (USB-C tethered)
Scan and monitor Wi-Fi, run deep recon, capture handshakes, transmit test frames, script BLE GATT and HID, transfer files, flash firmware. The CLI also offers a BLE GATT proxy on compatible firmware.

## Setup and charging

1. Flip the side switch to ON.
2. If it doesn't turn on, charge via USB-C with a 5 V supply (switch must be ON to charge); red LED = charging, off = complete.
3. On first boot, connect to the Wi-Fi network shown on the display, open the captive portal, enter the credentials shown on the device, select your Wi-Fi network and enter its password. The Nano updates automatically and is ready to use.
4. After that, it auto-checks for OTA firmware updates at startup when near a known network.

## Intended use and cautions

- Designed for ethical hacking, research, and personal use. Unauthorized network attacks are illegal and outside the device's intended purpose.
- FCC Part 15 Class B device; keep at least 20 cm from the body; the user manual carries a prototype/evaluation-purpose disclaimer.
- Do not disassemble or modify; use only in clean, dry, room-temperature environments; keep away from children and pets (battery).

## Suggested next steps (for future instruction use)

- Keep this document as the reference for what the BLEShark Nano can do before planning any wireless testing work.
- Confirm which features (esp. IR and Shiver mesh) are present on the specific unit's firmware version, since some were listed as planned/upcoming in early documentation.
- Use only on networks/devices you own or have written permission to test.

---

**Sources:**
- Features Overview - https://docs.infishark.com/docs/basics/features-overview
- Settings - https://docs.infishark.com/docs/settings
- Homepage - https://docs.infishark.com/
- BLEShark Nano: ESP32-Based Multi-tool for Hackers - https://hackaday.io/project/199277-bleshark-nano-esp32-based-multi-tool-for-hackers
- BLEShark Nano Guide (FCC user manual) - https://fccid.io/2BO2S-BLSN001/User-Manual/user-manual-8318819
- InfiShark product page (rate-limited at fetch time) - https://infishark.com/products/bleshark-nano