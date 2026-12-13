#include "device_info.h"

#include <esp_mac.h>
#include <esp_system.h>

#include "app_state.h"
#include "config.h"
#include "ecg_adc.h"
#include "settings.h"

namespace device_info {
namespace {
char s_id[5] = "0000";
char s_name[20] = "MediPatch-0000";
uint8_t s_reset = 0;
}  // namespace

void begin() {
  uint8_t mac[6] = {0};
  esp_read_mac(mac, ESP_MAC_BT);
  snprintf(s_id, sizeof s_id, "%02X%02X", mac[4], mac[5]);
  snprintf(s_name, sizeof s_name, "MediPatch-%s", s_id);
  s_reset = static_cast<uint8_t>(esp_reset_reason());
}

uint8_t reset_reason() { return s_reset; }

const char* reset_name() {
  switch (static_cast<esp_reset_reason_t>(s_reset)) {
    case ESP_RST_POWERON: return "power-on";
    case ESP_RST_EXT: return "external";
    case ESP_RST_SW: return "software";      // includes the restart after an OTA update
    case ESP_RST_PANIC: return "panic";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT: return "watchdog";
    case ESP_RST_DEEPSLEEP: return "deep-sleep";
    case ESP_RST_BROWNOUT: return "brownout";
    case ESP_RST_SDIO: return "sdio";
    default: return "unknown";
  }
}

const char* short_id() { return s_id; }
const char* ble_name() { return s_name; }

size_t json(char* out, size_t cap) {
  const int n = snprintf(out, cap,
      "{\"id\":\"MP-%s\",\"name\":\"%s\",\"fw\":\"%s\",\"hw\":\"%s\",\"adc\":\"%s\","
      "\"fs\":%u,\"n\":%u,\"gain\":%u,\"imu\":\"MPU6050\","
      "\"reset\":\"%s\",\"ota\":true,\"hr_onboard\":%s,\"autooff\":%u}",
      s_id, s_name, FW_VERSION_STR, HW_REVISION_STR, ecg_adc::name(),
      static_cast<unsigned>(g_state.fs_hz.load()), static_cast<unsigned>(ECG_SAMPLES_PER_PKT),
      static_cast<unsigned>(ECG_FRONTEND_GAIN), reset_name(),
      settings::hr_onboard() ? "true" : "false", static_cast<unsigned>(settings::auto_off_min()));
  return (n > 0 && static_cast<size_t>(n) < cap) ? static_cast<size_t>(n) : 0;
}

}  // namespace device_info
