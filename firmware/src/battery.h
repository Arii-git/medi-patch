// Medi Patch - LiPo voltage via the A0 divider (2 x 220 kOhm).
#pragma once
#include <Arduino.h>

namespace battery {

void begin();
uint16_t read_mv();             // average of 16 readings, x2 for the divider
uint8_t percent(uint16_t mv);   // 4.20 V = 100 %, 3.30 V = 0 %

}  // namespace battery
