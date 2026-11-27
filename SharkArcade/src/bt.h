// Bluetooth tools: the Nano acts as a BLE keyboard + media remote for your own phone/PC.
// The radio only starts when the Bluetooth menu is opened.
#pragma once
#include <Arduino.h>

bool btConnected();  // false if Bluetooth was never started
bool hidStarted();
void btMenu();
void btDebugStart();  // serial "bt" command: start the stack without the UI
const char* btBreadcrumb();  // last start-up step reached (survives resets)
