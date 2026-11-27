// Infrared: pin discovery, learning, replay, TV presets, saved remotes, analyzer.
#pragma once
#include <Arduino.h>

void irBegin();        // mount storage
void irMenu();         // top-level IR REMOTE menu
void irSetupPins();    // find the IR receiver / LED pins
bool irRecover(uint32_t flashAddr, int slot);  // copy a remote saved at a raw flash address into a slot
