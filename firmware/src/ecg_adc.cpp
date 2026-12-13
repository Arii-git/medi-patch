#include "ecg_adc.h"

#include <Wire.h>
#include <esp_timer.h>

#include "app_state.h"
#include "config.h"
#include "pins.h"

#if defined(ECG_ADC_ADS1115)
#include <Adafruit_ADS1X15.h>
#endif
#if defined(WOKWI_SIM)
#include "synth_ecg.h"
#endif

namespace ecg_adc {
namespace {

TaskHandle_t s_notify = nullptr;

#if defined(ECG_ADC_ADS1115)
Adafruit_ADS1115 s_ads;

volatile uint32_t s_raw_count = 0;  // every falling edge on ALERT/RDY
bool s_is_ads1015 = false;          // set by the chip check in begin()

void IRAM_ATTR on_ready() {
  s_raw_count = s_raw_count + 1;
  // 250 SPS = one pulse every 4 ms. A slow or noisy edge can trigger several
  // interrupts per pulse; ignore edges closer than 1 ms to the last accepted one.
  static int64_t last_us = 0;
  const int64_t now = esp_timer_get_time();
  if (now - last_us < 1000) return;
  last_us = now;
  BaseType_t woken = pdFALSE;
  if (s_notify) vTaskNotifyGiveFromISR(s_notify, &woken);
  if (woken) portYIELD_FROM_ISR();
}

uint16_t ads_rate(uint16_t fs) {
  switch (fs) {
    case 128: case 125: return RATE_ADS1115_128SPS;
    case 250: return RATE_ADS1115_250SPS;
    case 475: case 500: return RATE_ADS1115_475SPS;
    default: return 0;
  }
}

// Same rates for an ADS1015 (12-bit sibling sold on many "ADS1115" boards).
// Its conversion register is left-justified, so the 125 uV/LSB scale still holds.
uint16_t ads1015_rate(uint16_t fs) {
  switch (fs) {
    case 128: case 125: return RATE_ADS1015_128SPS;
    case 250: return RATE_ADS1015_250SPS;
    case 475: case 500: return RATE_ADS1015_490SPS;
    default: return 0;
  }
}
#else
esp_timer_handle_t s_timer = nullptr;
#if defined(WOKWI_SIM)
mp::SynthEcg s_synth(ECG_FS_DEFAULT, 72.0f, 1234);
#endif

void on_tick(void*) {
  if (s_notify) xTaskNotifyGive(s_notify);
}
#endif

}  // namespace

const char* name() {
#if defined(ECG_ADC_ADS1115)
  if (s_is_ads1015) return "ADS1015";  // detected at begin(); same 125 uV scale
#endif
  return ECG_ADC_NAME;
}

bool begin(uint16_t fs_hz, TaskHandle_t notify) {
  s_notify = nullptr;  // set after the ADC chip check below
  pinMode(PIN_LO_PLUS, INPUT);
  pinMode(PIN_LO_MINUS, INPUT);

#if defined(ECG_ADC_ADS1115)
  if (!s_ads.begin(I2C_ADDR_ADS1115, &Wire)) return false;
  s_ads.setGain(GAIN_ONE);  // +/-4.096 V, 125 uV/LSB
  const uint16_t rate = ads_rate(fs_hz);
  if (!rate) return false;
  s_ads.setDataRate(rate);
  pinMode(PIN_ADS_RDY, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(PIN_ADS_RDY), on_ready, FALLING);
  // Continuous mode; the library programs the threshold registers so that
  // ALERT/RDY pulses at the end of every conversion.
  s_ads.startADCReading(ADS1X15_REG_CONFIG_MUX_SINGLE_0, /*continuous=*/true);
  // Chip check: count ready pulses for 200 ms. An ADS1015 runs ~10x faster at
  // the same rate code; if so, switch to its own code for the wanted rate.
  const uint32_t c0 = s_raw_count;
  delay(200);
  const uint32_t pulses = s_raw_count - c0;  // ADS1115: ~fs/5, ADS1015: ~7-10x that
  if (pulses > fs_hz * 3 / 5) {
    const uint16_t r1015 = ads1015_rate(fs_hz);
    if (!r1015) return false;
    s_ads.setDataRate(r1015);
    s_ads.startADCReading(ADS1X15_REG_CONFIG_MUX_SINGLE_0, /*continuous=*/true);
    s_is_ads1015 = true;
  }
  s_notify = notify;
  g_state.ads_ok = true;
  return true;
#else
  s_notify = notify;
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_ECG_INTERNAL, ADC_11db);
#if defined(WOKWI_SIM)
  pinMode(PIN_ADS_RDY, INPUT_PULLUP);  // switch: LOW = potentiometer, HIGH = generated
  s_synth.set_fs(fs_hz);
#endif
  const esp_timer_create_args_t args = {
      .callback = &on_tick,
      .arg = nullptr,
      .dispatch_method = ESP_TIMER_TASK,
      .name = "ecg_tick",
      .skip_unhandled_events = false,
  };
  if (esp_timer_create(&args, &s_timer) != ESP_OK) return false;
  return esp_timer_start_periodic(s_timer, 1000000ULL / fs_hz) == ESP_OK;
#endif
}

bool set_rate(uint16_t fs_hz) {
  if (fs_hz != 125 && fs_hz != 250 && fs_hz != 500) return false;
#if defined(ECG_ADC_ADS1115)
  const uint16_t rate = s_is_ads1015 ? ads1015_rate(fs_hz) : ads_rate(fs_hz);
  if (!rate) return false;
  // Note: the ADS1115 has no exact 125/500 SPS setting (128/475 SPS).
  // The dashboard trusts fs from the status packet; see docs/PACKET_FORMAT.md.
  s_ads.setDataRate(rate);
  s_ads.startADCReading(ADS1X15_REG_CONFIG_MUX_SINGLE_0, true);
  return true;
#else
#if defined(WOKWI_SIM)
  s_synth.set_fs(fs_hz);
#endif
  esp_timer_stop(s_timer);
  return esp_timer_start_periodic(s_timer, 1000000ULL / fs_hz) == ESP_OK;
#endif
}

int16_t read_counts() {
#if defined(ECG_ADC_ADS1115)
  return s_ads.getLastConversionResults();
#else
#if defined(WOKWI_SIM)
  if (digitalRead(PIN_ADS_RDY) == HIGH) return s_synth.next_counts();
#endif
  const uint32_t mv = analogReadMilliVolts(PIN_ECG_INTERNAL);
  return static_cast<int16_t>(mv * 8);  // mV / 0.125 mV per count
#endif
}

uint8_t lead_off_bits() {
  return (digitalRead(PIN_LO_PLUS) == HIGH ? 1 : 0) |
         (digitalRead(PIN_LO_MINUS) == HIGH ? 2 : 0);
}

}  // namespace ecg_adc
