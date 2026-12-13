// Medi Patch - firmware update over BLE or USB serial (controls 0x10..0x13).
//
// The host sends 0x10 + u32 image size, then 0x11 + u32 offset + bytes for each
// chunk, then 0x12. Every command gets an OTA status reply (packet 0x06) on the
// link it came from, and the host waits for it before sending the next chunk,
// which is the flow control. The image goes to the inactive app partition via
// Update.h; on success the device restarts into it.
//
// Threading: commands are queued by handle_control() (NimBLE host task or link
// task) and executed by service() in the link task only, so the Update object
// is touched by one task and flash writes never run in the sample task or
// block the BLE stack. A flash sector erase still pauses everything for a few
// tens of ms (the cache is off), so hosts stop streaming (0x02) before an update.
#pragma once
#include <Arduino.h>

#include "app_state.h"

namespace ota {

void begin();                                         // creates the command queue
void submit(const uint8_t* d, size_t len, Link from); // any task
void service();                                       // link task, every loop
bool active();                                        // an update is in progress

}  // namespace ota
