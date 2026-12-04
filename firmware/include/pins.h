// Medi Patch - pin map for the Seeed Studio XIAO ESP32C3 (POC-A breadboard).
// Keep in sync with docs/WIRING.md and hardware/pinmap.csv.
#pragma once

// I2C bus shared by the ADS1115 (0x48) and the MPU-6050 (0x68), 400 kHz.
#define PIN_I2C_SDA        6   // D4
#define PIN_I2C_SCL        7   // D5

// ADS1115 ALERT/RDY, conversion-ready, falling edge.
// In the Wokwi build this pin reads the "generated ECG / potentiometer" switch.
#define PIN_ADS_RDY        21  // D6

// AD8232 lead-off comparators: HIGH = electrode off.
#define PIN_LO_PLUS        4   // D2
#define PIN_LO_MINUS       5   // D3

// AD8232 OUTPUT also goes to D1 for the internal-ADC build (ADC1_CH3).
#define PIN_ECG_INTERNAL   3   // D1

// Battery sense: 2 x 220 kOhm divider from BAT+ to GND, midpoint here.
#define PIN_BATT_SENSE     2   // D0 / A0

// microSD on SPI. GPIO8 and GPIO9 are strapping pins: keep the module pull-ups
// and never pull them low at boot.
#define PIN_SD_CS          20  // D7
#define PIN_SD_SCK         8   // D8
#define PIN_SD_MISO        9   // D9
#define PIN_SD_MOSI        10  // D10

// Optional identify LED. The XIAO ESP32C3 has no user LED, so -1 = log only.
#ifndef PIN_IDENT_LED
#define PIN_IDENT_LED      -1
#endif

#define I2C_ADDR_ADS1115   0x48
#define I2C_ADDR_MPU6050   0x68
