// Medi Patch - LiPo voltage via the A0 divider (2 x 220 kOhm).
#pragma once
#include <Arduino.h>

namespace battery {

void begin();
uint16_t read_mv();             // average of 16 readings, x2 for the divider
uint8_t percent(uint16_t mv);   // 4.20 V = 100 %, 3.30 V = 0 %

// Call once a second with a fresh reading. Tracks USB power and whether a
// cell is really there (with the switch off on USB, the charger output on
// BAT+ wanders between about 3.6 and 4.3 V).
struct State { uint16_t mv; uint8_t pct; bool usb; bool no_battery; bool charging; };
State update(uint16_t mv);

}  // namespace battery
