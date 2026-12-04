#include "serial_link.h"

#include "app_state.h"
#include "config.h"
#include "device_info.h"
#include "packet.h"

namespace serial_link {
namespace {
mp::FrameParser s_parser;
}

void begin() {
  Serial.begin(SERIAL_BAUD);
#if ARDUINO_USB_CDC_ON_BOOT
  // Never block the link task when no host is attached to the USB port.
  Serial.setTxTimeoutMs(0);
#endif
}

bool binary_enabled() {
#if defined(WOKWI_TEXT) || defined(DEBUG_TEXT)
  return false;
#else
  return true;
#endif
}

void poll() {
  while (Serial.available() > 0) {
    const int b = Serial.read();
    if (b < 0) break;
    if (s_parser.push(static_cast<uint8_t>(b))) {
      g_state.serial_host = true;
      handle_control(s_parser.payload(), s_parser.length());
    }
  }
}

void send_payload(const uint8_t* p, size_t n) {
  if (!binary_enabled()) return;
  uint8_t frame[mp::ECG_HDR_LEN + 2 * mp::ECG_MAX_N + mp::FRAME_OVERHEAD + 256];
  const size_t len = mp::encode_frame(p, n, frame, sizeof frame);
  if (len && Serial.availableForWrite() >= static_cast<int>(len)) Serial.write(frame, len);
}

void send_info() {
  uint8_t buf[1 + 250];
  buf[0] = mp::PKT_INFO;
  const size_t n = device_info::json(reinterpret_cast<char*>(buf + 1), sizeof buf - 1);
  if (n) send_payload(buf, n + 1);
}

}  // namespace serial_link
