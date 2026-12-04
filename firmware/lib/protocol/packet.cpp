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
  out[9] = 0;  // reserved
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
  return STATUS_LEN;
}

uint8_t xor_checksum(const uint8_t* data, size_t len) {
  uint8_t x = 0;
  for (size_t i = 0; i < len; ++i) x ^= data[i];
  return x;
}

size_t encode_frame(const uint8_t* payload, size_t len, uint8_t* out, size_t cap) {
  if (len > 255 || cap < len + FRAME_OVERHEAD) return 0;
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
  if (len < STATUS_LEN || in[0] != PKT_STATUS) return false;
  s.battery_pct = in[1];
  s.battery_mv = get_u16(in + 2);
  s.rssi_dbm = static_cast<int8_t>(in[4]);
  s.flags = in[5];
  s.fs_hz = get_u16(in + 6);
  s.uptime_s = get_u32(in + 8);
  s.dropped = get_u16(in + 12);
  s.fw_major = in[14];
  s.fw_minor = in[15];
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
