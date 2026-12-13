// Medi Patch - identity and the device-info JSON read by the dashboard.
#pragma once
#include <Arduino.h>

namespace device_info {

void begin();
const char* short_id();      // "A1B2" from the last two MAC bytes
const char* ble_name();      // "MediPatch-A1B2"
uint8_t reset_reason();      // esp_reset_reason_t of this boot (status byte 17)
const char* reset_name();    // "power-on", "watchdog", "brownout", ...
// {"id":"MP-A1B2","fw":"1.1.0","hw":"POC-A breadboard","adc":"ADS1115",...,
//  "reset":"power-on","ota":true,"hr_onboard":false,"autooff":10}
size_t json(char* out, size_t cap);

}  // namespace device_info
