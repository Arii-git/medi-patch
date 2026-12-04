#include "device_info.h"

#include <esp_mac.h>

#include "app_state.h"
#include "config.h"

namespace device_info {
namespace {
char s_id[5] = "0000";
char s_name[20] = "MediPatch-0000";
}  // namespace

void begin() {
  uint8_t mac[6] = {0};
  esp_read_mac(mac, ESP_MAC_BT);
  snprintf(s_id, sizeof s_id, "%02X%02X", mac[4], mac[5]);
  snprintf(s_name, sizeof s_name, "MediPatch-%s", s_id);
}

const char* short_id() { return s_id; }
const char* ble_name() { return s_name; }

size_t json(char* out, size_t cap) {
  const int n = snprintf(out, cap,
      "{\"id\":\"MP-%s\",\"name\":\"%s\",\"fw\":\"%s\",\"hw\":\"%s\",\"adc\":\"%s\","
      "\"fs\":%u,\"n\":%u,\"gain\":%u,\"imu\":\"MPU6050\"}",
      s_id, s_name, FW_VERSION_STR, HW_REVISION_STR, ECG_ADC_NAME,
      static_cast<unsigned>(g_state.fs_hz.load()), static_cast<unsigned>(ECG_SAMPLES_PER_PKT),
      static_cast<unsigned>(ECG_FRONTEND_GAIN));
  return (n > 0 && static_cast<size_t>(n) < cap) ? static_cast<size_t>(n) : 0;
}

}  // namespace device_info
