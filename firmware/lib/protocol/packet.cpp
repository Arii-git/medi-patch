#include "packet.h"

namespace mp {
namespace {

inline void put_u16(uint8_t* p, uint16_t v) {
  p[0] = static_cast<uint8_t>(v);
  p[1] = static_cast<uint8_t>(v >> 8);
}
inline void put_u32(uint8_t* p, uint32_t v) {
  p[0] = static_cast<uint8_t>(v);
  p[1] = static_cast<uint8_t>(v >> 8);
  p[2] = static_cast<uint8_t>(v >> 16);
  p[3] = static_cast<uint8_t>(v >> 24);
}
inline uint16_t get_u16(const uint8_t* p) {
  return static_cast<uint16_t>(p[0] | (p[1] << 8));
}
inline uint32_t get_u32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
         (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

}  // namespace

size_t encode_ecg(const EcgPacket& p, uint8_t* out, size_t cap) {
  if (p.n > ECG_MAX_N) return 0;
  const size_t len = ecg_packet_len(p.n);
  if (cap < len) return 0;
  out[0] = PKT_ECG;
  out[1] = p.flags;
  put_u16(out + 2, p.seq);
  put_u32(out + 4, p.t_ms);
  out[8] = p.n;
  out[9] = static_cast<uint8_t>(p.tilt_deg);
  for (int k = 0; k < 3; ++k) {
    put_u16(out + 10 + 2 * k, static_cast<uint16_t>(p.accel_mg[k]));
    put_u16(out + 16 + 2 * k, static_cast<uint16_t>(p.gyro_dps10[k]));
  }
  for (uint8_t i = 0; i < p.n; ++i) {
    put_u16(out + ECG_HDR_LEN + 2 * i, static_cast<uint16_t>(p.ecg[i]));
  }
  return len;
}

size_t encode_status(const StatusPacket& s, uint8_t* out, size_t cap) {
  if (cap < STATUS_LEN) return 0;
  out[0] = PKT_STATUS;
  out[1] = s.battery_pct;
  put_u16(out + 2, s.battery_mv);
  out[4] = static_cast<uint8_t>(s.rssi_dbm);
  out[5] = s.flags;
  put_u16(out + 6, s.fs_hz);
  put_u32(out + 8, s.uptime_s);
  put_u16(out + 12, s.dropped);
  out[14] = s.fw_major;
  out[15] = s.fw_minor;
  out[16] = s.hr_bpm;
  out[17] = s.reset_reason;
  out[18] = s.cfg_flags;
  out[19] = s.autooff_min;
  out[20] = s.events;
  out[21] = s.fw_patch;
  put_u16(out + 22, 0);  // reserved
  return STATUS_LEN;
}

size_t encode_pong(uint32_t token, uint32_t device_ms, uint8_t* out, size_t cap) {
  if (cap < PONG_LEN) return 0;
  out[0] = PKT_PONG;
  put_u32(out + 1, token);
  put_u32(out + 5, device_ms);
  return PONG_LEN;
}

size_t encode_ota_status(const OtaStatus& o, uint8_t* out, size_t cap) {
  if (cap < OTA_STATUS_LEN) return 0;
  out[0] = PKT_OTA;
  out[1] = o.state;
  put_u32(out + 2, o.bytes_written);
  out[6] = o.err;
  return OTA_STATUS_LEN;
}

uint32_t read_u32le(const uint8_t* p) { return get_u32(p); }

uint8_t xor_checksum(const uint8_t* data, size_t len) {
  uint8_t x = 0;
  for (size_t i = 0; i < len; ++i) x ^= data[i];
  return x;
}

size_t encode_frame(const uint8_t* payload, size_t len, uint8_t* out, size_t cap) {
  if (len > MAX_PAYLOAD || cap < len + FRAME_OVERHEAD) return 0;
  out[0] = FRAME_SYNC0;
  out[1] = FRAME_SYNC1;
  out[2] = static_cast<uint8_t>(len);
  for (size_t i = 0; i < len; ++i) out[3 + i] = payload[i];
  out[3 + len] = xor_checksum(payload, len);
  return len + FRAME_OVERHEAD;
}

bool decode_ecg(const uint8_t* in, size_t len, EcgPacket& p) {
  if (len < ECG_HDR_LEN || in[0] != PKT_ECG) return false;
  p.flags = in[1];
  p.seq = get_u16(in + 2);
  p.t_ms = get_u32(in + 4);
  p.n = in[8];
  p.tilt_deg = static_cast<int8_t>(in[9]);
  if (p.n > ECG_MAX_N || len < ecg_packet_len(p.n)) return false;
  for (int k = 0; k < 3; ++k) {
    p.accel_mg[k] = static_cast<int16_t>(get_u16(in + 10 + 2 * k));
    p.gyro_dps10[k] = static_cast<int16_t>(get_u16(in + 16 + 2 * k));
  }
  for (uint8_t i = 0; i < p.n; ++i) {
    p.ecg[i] = static_cast<int16_t>(get_u16(in + ECG_HDR_LEN + 2 * i));
  }
  return true;
}

bool decode_status(const uint8_t* in, size_t len, StatusPacket& s) {
  if (len < STATUS_LEN_V1 || in[0] != PKT_STATUS) return false;
  s.battery_pct = in[1];
  s.battery_mv = get_u16(in + 2);
  s.rssi_dbm = static_cast<int8_t>(in[4]);
  s.flags = in[5];
  s.fs_hz = get_u16(in + 6);
  s.uptime_s = get_u32(in + 8);
  s.dropped = get_u16(in + 12);
  s.fw_major = in[14];
  s.fw_minor = in[15];
  const bool ext = len >= STATUS_LEN;
  s.hr_bpm = ext ? in[16] : 0;
  s.reset_reason = ext ? in[17] : 0;
  s.cfg_flags = ext ? in[18] : 0;
  s.autooff_min = ext ? in[19] : 0;
  s.events = ext ? in[20] : 0;
  s.fw_patch = ext ? in[21] : 0;
  return true;
}

bool decode_pong(const uint8_t* in, size_t len, uint32_t& token, uint32_t& device_ms) {
  if (len < PONG_LEN || in[0] != PKT_PONG) return false;
  token = get_u32(in + 1);
  device_ms = get_u32(in + 5);
  return true;
}

bool decode_ota_status(const uint8_t* in, size_t len, OtaStatus& o) {
  if (len < OTA_STATUS_LEN || in[0] != PKT_OTA) return false;
  o.state = in[1];
  o.bytes_written = get_u32(in + 2);
  o.err = in[6];
  return true;
}

bool FrameParser::push(uint8_t b) {
  switch (st_) {
    case SYNC0:
      if (b == FRAME_SYNC0) st_ = SYNC1;
      return false;
    case SYNC1:
      st_ = (b == FRAME_SYNC1) ? LEN : (b == FRAME_SYNC0 ? SYNC1 : SYNC0);
      return false;
    case LEN:
      len_ = b;
      idx_ = 0;
      st_ = (len_ == 0) ? CHECK : DATA;
      return false;
    case DATA:
      buf_[idx_++] = b;
      if (idx_ >= len_) st_ = CHECK;
      return false;
    case CHECK:
      st_ = SYNC0;
      if (b == xor_checksum(buf_, len_) && len_ > 0) return true;
      ++errors_;
      return false;
  }
  st_ = SYNC0;
  return false;
}

}  // namespace mp
