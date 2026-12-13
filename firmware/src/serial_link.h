// Medi Patch - USB serial link: frames are A5 5A len payload xor(payload).
// Payload types: 0x01 ECG, 0x02 status, 0x03 + device-info JSON, 0x05 PONG,
// 0x06 OTA status. Incoming frames carry the same control opcodes as the BLE
// control characteristic (up to 255 bytes, so a 240-byte OTA chunk fits).
#pragma once
#include <Arduino.h>

namespace serial_link {

void begin();
void poll();                                // parse incoming control frames
void send_payload(const uint8_t* p, size_t n);
void send_info();
bool binary_enabled();                      // false in -DWOKWI_TEXT builds
// True if a valid frame arrived within the last `window_ms` (a host is attached).
bool host_active(uint32_t window_ms);

}  // namespace serial_link
