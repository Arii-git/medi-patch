// Medi Patch - BLE GATT server (NimBLE-Arduino 2.x).
// Service 4d454449-5041-5443-4800-000000000001
//   ...0002 ECG     notify
//   ...0003 status  notify + read
//   ...0004 control write
//   ...0005 info    read (UTF-8 JSON)
#pragma once
#include <Arduino.h>

namespace ble_link {

bool begin();
bool ready_for_data();                     // connected, subscribed, streaming
bool send_ecg(const uint8_t* p, size_t n);
void send_status(const uint8_t* p, size_t n);
void refresh_info();                       // re-publish the device-info JSON
void poll_rssi();                          // call about once per second

}  // namespace ble_link
