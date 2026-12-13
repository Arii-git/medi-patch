// Medi Patch - build-wide configuration.
#pragma once

#define FW_VERSION_MAJOR   1
#define FW_VERSION_MINOR   1
#define FW_VERSION_PATCH   0
#define FW_VERSION_STR     "1.1.0"
#define HW_REVISION_STR    "POC-A breadboard"

#define ECG_FS_DEFAULT     250     // Hz
#define ECG_SAMPLES_PER_PKT 10     // 25 packets/s at 250 Hz
#define ECG_FRONTEND_GAIN  1100    // AD8232 total gain
#define ECG_LSB_UV         125     // ADS1115 GAIN_ONE: 125 uV per count

#define PKT_QUEUE_DEPTH    50      // 2 s of packets at 25 packets/s
#define STATUS_PERIOD_MS   1000
#define BATTERY_LOW_PCT    15

#define SERIAL_BAUD        921600
#define SERIAL_RX_BUF      1024    // a whole 249-byte OTA frame plus control frames

// Task watchdog: the sample and link tasks must check in at least this often.
#define WDT_TIMEOUT_S      5

// Auto power-off (control 0x09). Minutes with no host connected; 0 = never.
// A host counts as connected while BLE is connected, a valid serial frame
// arrived in the last SERIAL_HOST_WINDOW_MS, or an OTA update is running.
#define AUTO_OFF_DEFAULT_MIN  10
#define SERIAL_HOST_WINDOW_MS 60000

// OTA (controls 0x10..0x13): abort if no chunk arrives for this long.
#define OTA_TIMEOUT_MS       10000
#define OTA_RESTART_DELAY_MS 800   // lets the "done" reply reach the host first

// IMU mounting. 1 = the MPU-6050 Y arrow points to the wearer's FEET (board
// turned 180 degrees in its own plane): X and Y are negated so the dashboard's
// posture and axes read as if the arrow pointed to the head. 0 = arrow to head.
#define IMU_MOUNT_ROT180   1

#if defined(ECG_ADC_ADS1115)
#define ECG_ADC_NAME "ADS1115"
#elif defined(ECG_ADC_INTERNAL) || defined(WOKWI_SIM)
#define ECG_ADC_NAME "internal"
#else
#error "Select an ECG ADC: -DECG_ADC_ADS1115, -DECG_ADC_INTERNAL or -DWOKWI_SIM"
#endif
