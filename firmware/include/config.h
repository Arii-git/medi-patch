// Medi Patch - build-wide configuration.
#pragma once

#define FW_VERSION_MAJOR   0
#define FW_VERSION_MINOR   1
#define FW_VERSION_STR     "0.1.0"
#define HW_REVISION_STR    "POC-A breadboard"

#define ECG_FS_DEFAULT     250     // Hz
#define ECG_SAMPLES_PER_PKT 10     // 25 packets/s at 250 Hz
#define ECG_FRONTEND_GAIN  1100    // AD8232 total gain
#define ECG_LSB_UV         125     // ADS1115 GAIN_ONE: 125 uV per count

#define PKT_QUEUE_DEPTH    50      // 2 s of packets at 25 packets/s
#define STATUS_PERIOD_MS   1000
#define BATTERY_LOW_PCT    15

#define SERIAL_BAUD        921600

#if defined(ECG_ADC_ADS1115)
#define ECG_ADC_NAME "ADS1115"
#elif defined(ECG_ADC_INTERNAL) || defined(WOKWI_SIM)
#define ECG_ADC_NAME "internal"
#else
#error "Select an ECG ADC: -DECG_ADC_ADS1115, -DECG_ADC_INTERNAL or -DWOKWI_SIM"
#endif
