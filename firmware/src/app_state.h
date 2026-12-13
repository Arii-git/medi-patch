// Medi Patch - state shared between tasks. Plain atomics, no locks needed.
#pragma once
#include <Arduino.h>
#include <atomic>

struct AppState {
  std::atomic<bool> streaming{false};     // host asked for data (0x01 / 0x02)
  std::atomic<bool> ble_connected{false};
  std::atomic<bool> ble_subscribed{false};
  std::atomic<bool> serial_host{false};   // a host has talked to us over USB serial
  std::atomic<bool> sd_present{false};
  std::atomic<bool> sd_logging{false};
  std::atomic<bool> imu_ok{false};
  std::atomic<bool> ads_ok{false};
  std::atomic<bool> overflow{false};      // set by producer, cleared on next packet
  std::atomic<uint16_t> fs_hz{250};
  std::atomic<uint32_t> dropped_samples{0};
  std::atomic<uint32_t> unix_offset{0};   // unix time at millis() == 0, from 0x05
  std::atomic<int8_t> rssi_dbm{0};
  std::atomic<uint16_t> battery_mv{0};
  std::atomic<uint8_t> battery_pct{0};
};

extern AppState g_state;

// Where a control command came from, so replies (PONG, OTA status) go back
// over the same transport: BLE Aux notifications or USB serial frames.
enum class Link : uint8_t { Ble, Serial };

// Implemented in main.cpp, called by BLE and serial when a control write arrives.
// BLE calls it from the NimBLE host task, serial from the link task.
void handle_control(const uint8_t* data, size_t len, Link from);
// Implemented in main.cpp: sends a reply packet (PONG, OTA status) to one link.
// Serial replies must only be sent from the link task (it owns the USB port).
void send_reply(Link to, const uint8_t* p, size_t n);
