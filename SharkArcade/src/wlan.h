// Wi-Fi tools: saved networks (set up from a phone), time sync, scanner, signal meter,
// channel graph, network check, hotspot/repeater, firmware update from a browser.
// The radio is only on while a tool is open (and for a few seconds at boot for time sync).
#pragma once
#include <Arduino.h>

void wlanBegin();     // load settings, apply time zone, start the boot time sync
void wlanTick();      // background work (boot time sync); called from the display overlay
void wlanMenu();      // the WI-FI menu
void wlanSerialScan();  // serial "wifiscan" command
void wlanSerialHotspot();  // serial "hotspot" command (runs the hotspot screen)
