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

// Implemented in main.cpp, called by BLE and serial when a control write arrives.
void handle_control(const uint8_t* data, size_t len);
