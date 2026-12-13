// Medi Patch - wire format v1.1 (BLE notifications, USB serial frames, SD logs).
// v1.1 is backward compatible with v1: ECG byte 9 (reserved 0 in v1) carries the
// tilt, the status packet grows from 16 to 24 bytes, and two reply packets
// (PONG, OTA status) are new. Receivers must accept both status lengths.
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
constexpr uint8_t PKT_PONG   = 0x05;   // reply to ping / identify: u32 token, u32 millis
constexpr uint8_t PKT_OTA    = 0x06;   // OTA status: u8 state, u32 bytes written, u8 err

constexpr size_t ECG_HDR_LEN    = 22;
constexpr size_t ECG_MAX_N      = 40;
constexpr size_t STATUS_LEN     = 24;   // v1.1
constexpr size_t STATUS_LEN_V1  = 16;   // what v1 firmware sends; still accepted
constexpr size_t PONG_LEN       = 9;
constexpr size_t OTA_STATUS_LEN = 7;
constexpr size_t MAX_PAYLOAD    = 255;  // frame length is a u8
constexpr int8_t TILT_UNKNOWN   = 127;  // ECG byte 9 when no tilt is available
constexpr size_t FRAME_OVERHEAD = 4;    // A5 5A len ... xor
constexpr uint8_t FRAME_SYNC0   = 0xA5;
constexpr uint8_t FRAME_SYNC1   = 0x5A;

// ECG packet flags (byte 1)
constexpr uint8_t ECG_F_LO_PLUS   = 1 << 0;
constexpr uint8_t ECG_F_LO_MINUS  = 1 << 1;
constexpr uint8_t ECG_F_SD_LOG    = 1 << 2;
constexpr uint8_t ECG_F_OVERFLOW  = 1 << 3;
constexpr uint8_t ECG_F_IMU_VALID = 1 << 4;
constexpr uint8_t ECG_F_FALL      = 1 << 5;  // fall latched until acknowledged (0x0B) or 60 s
constexpr uint8_t ECG_F_HR_ON     = 1 << 6;  // on-patch heart-rate detector enabled

// Status packet flags (byte 5)
constexpr uint8_t ST_F_SD_PRESENT = 1 << 0;
constexpr uint8_t ST_F_SD_LOG     = 1 << 1;
constexpr uint8_t ST_F_IMU_OK     = 1 << 2;
constexpr uint8_t ST_F_ADS1115    = 1 << 3;
constexpr uint8_t ST_F_CHARGING   = 1 << 4;
constexpr uint8_t ST_F_STREAMING  = 1 << 5;
constexpr uint8_t ST_F_USB_POWER  = 1 << 6;  // a USB host is attached (powered from USB)
constexpr uint8_t ST_F_NO_BATTERY = 1 << 7;  // BAT+ reading jumps around: no cell (switch off) on USB

// Status v1.1 extension: cfg flags (byte 18) and events (byte 20)
constexpr uint8_t ST_CFG_HR_ONBOARD = 1 << 0;
constexpr uint8_t ST_CFG_FALL_DET   = 1 << 1;
constexpr uint8_t ST_EV_FALL        = 1 << 0;

// OTA status (packet 0x06)
enum OtaState : uint8_t { OTA_IDLE = 0, OTA_RECEIVING = 1, OTA_DONE = 2, OTA_ERROR = 3 };
enum OtaErr : uint8_t {
  OTA_ERR_NONE = 0,
  OTA_ERR_BEGIN = 1,      // no OTA partition or image too large
  OTA_ERR_WRITE = 2,
  OTA_ERR_END = 3,        // end / verify failed
  OTA_ERR_ORDER = 4,      // out-of-order chunk or size mismatch
  OTA_ERR_TIMEOUT = 5,    // no chunk for 10 s
  OTA_ERR_NOT_ACTIVE = 6,
};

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
  CTRL_AUTO_OFF   = 0x09,   // + u8 minutes (0 never, 5, 10, 30)
  CTRL_HR_ONBOARD = 0x0A,   // + u8 0/1
  CTRL_FALL_ACK   = 0x0B,
  CTRL_PING       = 0x0C,   // + u32 token, answered with PONG
  CTRL_OTA_BEGIN  = 0x10,   // + u32 image size
  CTRL_OTA_CHUNK  = 0x11,   // + u32 offset + bytes
  CTRL_OTA_END    = 0x12,
  CTRL_OTA_ABORT  = 0x13,
};

struct EcgPacket {
  uint8_t  flags;
  uint16_t seq;
  uint32_t t_ms;
  uint8_t  n;
  int8_t   tilt_deg;      // byte 9: 0..126 degrees, TILT_UNKNOWN = 127 (v1: always 0)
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
  // v1.1 extension (bytes 16..23). decode_status() zeroes these for a v1 packet.
  uint8_t  hr_bpm;        // on-patch detector, 0 = off or no beat in 5 s
  uint8_t  reset_reason;  // esp_reset_reason_t
  uint8_t  cfg_flags;     // ST_CFG_*
  uint8_t  autooff_min;   // 0 = never
  uint8_t  events;        // ST_EV_*
  uint8_t  fw_patch;
};

struct OtaStatus {
  uint8_t  state;
  uint32_t bytes_written;
  uint8_t  err;
};

inline size_t ecg_packet_len(uint8_t n) { return ECG_HDR_LEN + 2u * n; }

// Encoders return bytes written, or 0 if `cap` is too small.
size_t encode_ecg(const EcgPacket& p, uint8_t* out, size_t cap);
size_t encode_status(const StatusPacket& s, uint8_t* out, size_t cap);
size_t encode_pong(uint32_t token, uint32_t device_ms, uint8_t* out, size_t cap);
size_t encode_ota_status(const OtaStatus& o, uint8_t* out, size_t cap);
size_t encode_frame(const uint8_t* payload, size_t len, uint8_t* out, size_t cap);

// Decoders, used by the tests and the host tools' C twin.
bool decode_ecg(const uint8_t* in, size_t len, EcgPacket& p);
// Accepts the 16-byte v1 and the 24-byte v1.1 status.
bool decode_status(const uint8_t* in, size_t len, StatusPacket& s);
bool decode_pong(const uint8_t* in, size_t len, uint32_t& token, uint32_t& device_ms);
bool decode_ota_status(const uint8_t* in, size_t len, OtaStatus& o);

uint32_t read_u32le(const uint8_t* p);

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
  uint8_t buf_[MAX_PAYLOAD] = {};  // room for a 240-byte OTA chunk + header
  uint8_t len_ = 0;
  uint8_t idx_ = 0;
  uint32_t errors_ = 0;
};

}  // namespace mp
