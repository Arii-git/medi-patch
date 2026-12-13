// Medi Patch - BLE GATT server (NimBLE-Arduino 2.x).
// Service 4d454449-5041-5443-4800-000000000001
//   ...0002 ECG     notify
//   ...0003 status  notify + read
//   ...0004 control write (up to 244 bytes: OTA chunks)
//   ...0005 info    read (UTF-8 JSON)
//   ...0006 aux     notify: replies to the host (PONG 0x05, OTA status 0x06)
#pragma once
#include <Arduino.h>

namespace ble_link {

bool begin();
bool ready_for_data();                     // connected, subscribed, streaming
bool send_ecg(const uint8_t* p, size_t n);
void send_status(const uint8_t* p, size_t n);
void refresh_info();                       // re-publish the device-info JSON
void poll_rssi();                          // call about once per second
void send_aux(const uint8_t* p, size_t n);  // PONG / OTA status to the connected host

}  // namespace ble_link
