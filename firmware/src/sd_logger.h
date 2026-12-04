// Medi Patch - raw packet logging to microSD (build with -DWITH_SD).
// Files are /MP_<boot>_<n>.bin holding back-to-back ECG packets, exactly the
// bytes sent over BLE. Convert with tools/sd_to_csv.py.
#pragma once
#include <Arduino.h>

namespace sd_logger {

bool begin();                               // mounts the card, starts the writer task
bool start();                               // opens a new file (0x03)
void stop();                                // flushes and closes (0x04)
void push(const uint8_t* pkt, size_t n);    // non-blocking, drops if the buffer is full

}  // namespace sd_logger
