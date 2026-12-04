// Medi Patch - USB serial link: frames are A5 5A len payload xor(payload).
// Payload types: 0x01 ECG, 0x02 status, 0x03 + device-info JSON.
// Incoming frames carry the same control opcodes as the BLE control characteristic.
#pragma once
#include <Arduino.h>

namespace serial_link {

void begin();
void poll();                                // parse incoming control frames
void send_payload(const uint8_t* p, size_t n);
void send_info();
bool binary_enabled();                      // false in -DWOKWI_TEXT builds

}  // namespace serial_link
