// Medi Patch - ECG sampling front end.
//   ECG_ADC_ADS1115 : ADS1115 continuous conversion, ALERT/RDY interrupt
//   ECG_ADC_INTERNAL: ESP32-C3 ADC on GPIO3, esp_timer tick
//   WOKWI_SIM       : potentiometer on GPIO3 or a generated ECG (switch on D6)
// Every build reports samples in the same unit: 125 uV counts.
#pragma once
#include <Arduino.h>

namespace ecg_adc {

// Starts sampling at fs_hz. `notify` is the task woken once per sample.
bool begin(uint16_t fs_hz, TaskHandle_t notify);
// Changes the sample rate (125, 250 or 500 Hz). Returns false if unsupported.
bool set_rate(uint16_t fs_hz);
// Reads the latest sample. Call once after each notification.
int16_t read_counts();
// Lead-off state: bit0 LO+, bit1 LO-.
uint8_t lead_off_bits();
const char* name();

}  // namespace ecg_adc
