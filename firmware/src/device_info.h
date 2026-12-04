// Medi Patch - identity and the device-info JSON read by the dashboard.
#pragma once
#include <Arduino.h>

namespace device_info {

void begin();
const char* short_id();      // "A1B2" from the last two MAC bytes
const char* ble_name();      // "MediPatch-A1B2"
// {"id":"MP-A1B2","fw":"0.1.0","hw":"POC-A breadboard","adc":"ADS1115",...}
size_t json(char* out, size_t cap);

}  // namespace device_info
