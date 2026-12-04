// Medi Patch - wire format v1 (BLE notifications, USB serial frames, SD logs).
// Portable C++ with no Arduino dependency so it can be unit tested on the host.
// The dashboard parser (dashboard/index.html: onEcg, onStatus, serialLoop) is the
// reference. Change both sides together. Full spec: docs/PACKET_FORMAT.md
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace mp {

constexpr uint8_t PKT_ECG    = 0x01;
constexpr uint8_t PKT_STATUS = 0x02;
constexpr uint8_t PKT_INFO   = 0x03;   // serial only: 0x03 + device-info JSON

constexpr size_t ECG_HDR_LEN    = 22;
constexpr size_t ECG_MAX_N      = 40;
constexpr size_t STATUS_LEN     = 16;
constexpr size_t FRAME_OVERHEAD = 4;    // A5 5A len ... xor
constexpr uint8_t FRAME_SYNC0   = 0xA5;
constexpr uint8_t FRAME_SYNC1   = 0x5A;

// ECG packet flags (byte 1)
constexpr uint8_t ECG_F_LO_PLUS   = 1 << 0;
constexpr uint8_t ECG_F_LO_MINUS  = 1 << 1;
constexpr uint8_t ECG_F_SD_LOG    = 1 << 2;
constexpr uint8_t ECG_F_OVERFLOW  = 1 << 3;
constexpr uint8_t ECG_F_IMU_VALID = 1 << 4;

// Status packet flags (byte 5)
constexpr uint8_t ST_F_SD_PRESENT = 1 << 0;
constexpr uint8_t ST_F_SD_LOG     = 1 << 1;
constexpr uint8_t ST_F_IMU_OK     = 1 << 2;
constexpr uint8_t ST_F_ADS1115    = 1 << 3;
constexpr uint8_t ST_F_CHARGING   = 1 << 4;
constexpr uint8_t ST_F_STREAMING  = 1 << 5;

// Control opcodes (BLE control characteristic and serial frames)
enum Ctrl : uint8_t {
  CTRL_START      = 0x01,
  CTRL_STOP       = 0x02,
  CTRL_SD_ON      = 0x03,
  CTRL_SD_OFF     = 0x04,
  CTRL_TIME_SYNC  = 0x05,   // + u32 unix time
  CTRL_IDENTIFY   = 0x06,
  CTRL_SET_FS     = 0x07,   // + u16 sample rate (125/250/500)
  CTRL_SEND_INFO  = 0x08,
};

struct EcgPacket {
  uint8_t  flags;
  uint16_t seq;
  uint32_t t_ms;
  uint8_t  n;
  int16_t  accel_mg[3];
  int16_t  gyro_dps10[3];
  int16_t  ecg[ECG_MAX_N];
};

struct StatusPacket {
  uint8_t  battery_pct;
  uint16_t battery_mv;
  int8_t   rssi_dbm;
  uint8_t  flags;
  uint16_t fs_hz;
  uint32_t uptime_s;
  uint16_t dropped;
  uint8_t  fw_major;
  uint8_t  fw_minor;
};

inline size_t ecg_packet_len(uint8_t n) { return ECG_HDR_LEN + 2u * n; }

// Encoders return bytes written, or 0 if `cap` is too small.
size_t encode_ecg(const EcgPacket& p, uint8_t* out, size_t cap);
size_t encode_status(const StatusPacket& s, uint8_t* out, size_t cap);
size_t encode_frame(const uint8_t* payload, size_t len, uint8_t* out, size_t cap);

// Decoders, used by the tests and the host tools' C twin.
bool decode_ecg(const uint8_t* in, size_t len, EcgPacket& p);
bool decode_status(const uint8_t* in, size_t len, StatusPacket& s);

uint8_t xor_checksum(const uint8_t* data, size_t len);

// Byte-at-a-time parser for incoming serial frames (A5 5A len payload xor).
class FrameParser {
 public:
  // Returns true when a complete, valid frame is available via payload()/length().
  bool push(uint8_t b);
  const uint8_t* payload() const { return buf_; }
  uint8_t length() const { return len_; }
  uint32_t errors() const { return errors_; }

 private:
  enum State : uint8_t { SYNC0, SYNC1, LEN, DATA, CHECK } st_ = SYNC0;
  uint8_t buf_[255] = {};
  uint8_t len_ = 0;
  uint8_t idx_ = 0;
  uint32_t errors_ = 0;
};

}  // namespace mp
