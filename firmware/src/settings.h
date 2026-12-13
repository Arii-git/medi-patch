// Medi Patch - user settings kept in NVS (Preferences namespace "mp").
// Changed from the host with control 0x09 (auto power-off) and 0x0A (on-patch
// heart rate); they survive power-off and reflashing the app.
#pragma once
#include <Arduino.h>

namespace settings {

void begin();                          // loads the stored values (defaults if none)
uint8_t auto_off_min();                // 0 = never, else 5, 10 or 30
bool set_auto_off_min(uint8_t minutes);  // false if not an allowed value
bool hr_onboard();
void set_hr_onboard(bool on);

}  // namespace settings
