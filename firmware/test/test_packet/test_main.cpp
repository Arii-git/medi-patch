// Host-side tests for the v1.1 wire format (and v1 compatibility).
// Run with: pio test -e native
#include <string.h>
#include <unity.h>

#include "packet.h"
#include "synth_ecg.h"

using namespace mp;

void setUp() {}
void tearDown() {}

static EcgPacket sample_ecg() {
  EcgPacket p{};
  p.flags = ECG_F_LO_PLUS | ECG_F_IMU_VALID;
  p.seq = 0xBEEF;
  p.t_ms = 0x01020304;
  p.n = 10;
  p.accel_mg[0] = 18; p.accel_mg[1] = -985; p.accel_mg[2] = 150;
  p.gyro_dps10[0] = -1; p.gyro_dps10[1] = 2; p.gyro_dps10[2] = -300;
  for (int i = 0; i < 10; ++i) p.ecg[i] = static_cast<int16_t>(13200 + i);
  return p;
}

void test_ecg_length_and_offsets() {
  uint8_t b[128];
  EcgPacket p = sample_ecg();
  TEST_ASSERT_EQUAL(42, encode_ecg(p, b, sizeof b));
  TEST_ASSERT_EQUAL_HEX8(0x01, b[0]);
  TEST_ASSERT_EQUAL_HEX8(0x11, b[1]);
  TEST_ASSERT_EQUAL_HEX8(0xEF, b[2]);  // seq little-endian
  TEST_ASSERT_EQUAL_HEX8(0xBE, b[3]);
  TEST_ASSERT_EQUAL_HEX8(0x04, b[4]);  // t_ms little-endian
  TEST_ASSERT_EQUAL_HEX8(0x01, b[7]);
  TEST_ASSERT_EQUAL(10, b[8]);
  TEST_ASSERT_EQUAL(0, b[9]);
  // ay = -985 = 0xFC27 at offset 12
  TEST_ASSERT_EQUAL_HEX8(0x27, b[12]);
  TEST_ASSERT_EQUAL_HEX8(0xFC, b[13]);
  // gz = -300 = 0xFED4 at offset 20
  TEST_ASSERT_EQUAL_HEX8(0xD4, b[20]);
  TEST_ASSERT_EQUAL_HEX8(0xFE, b[21]);
  // ecg[0] = 13200 = 0x3390 at offset 22, ecg[9] at offset 40
  TEST_ASSERT_EQUAL_HEX8(0x90, b[22]);
  TEST_ASSERT_EQUAL_HEX8(0x33, b[23]);
  TEST_ASSERT_EQUAL_HEX8(0x99, b[40]);
}

void test_ecg_roundtrip() {
  uint8_t b[128];
  EcgPacket p = sample_ecg(), q{};
  size_t n = encode_ecg(p, b, sizeof b);
  TEST_ASSERT_TRUE(decode_ecg(b, n, q));
  TEST_ASSERT_EQUAL(p.seq, q.seq);
  TEST_ASSERT_EQUAL(p.t_ms, q.t_ms);
  TEST_ASSERT_EQUAL_INT16_ARRAY(p.accel_mg, q.accel_mg, 3);
  TEST_ASSERT_EQUAL_INT16_ARRAY(p.gyro_dps10, q.gyro_dps10, 3);
  TEST_ASSERT_EQUAL_INT16_ARRAY(p.ecg, q.ecg, 10);
}

void test_ecg_rejects_small_buffer() {
  uint8_t b[41];
  EcgPacket p = sample_ecg();
  TEST_ASSERT_EQUAL(0, encode_ecg(p, b, sizeof b));
}

void test_status_offsets() {
  StatusPacket s{};
  s.battery_pct = 87; s.battery_mv = 4012; s.rssi_dbm = -58;
  s.flags = ST_F_IMU_OK | ST_F_ADS1115 | ST_F_STREAMING;
  s.fs_hz = 250; s.uptime_s = 3600; s.dropped = 7; s.fw_major = 0; s.fw_minor = 1;
  uint8_t b[24];
  TEST_ASSERT_EQUAL(24, encode_status(s, b, sizeof b));
  TEST_ASSERT_EQUAL(0, encode_status(s, b, 16));  // v1.1 never truncates silently
  TEST_ASSERT_EQUAL_HEX8(0x02, b[0]);
  TEST_ASSERT_EQUAL(87, b[1]);
  TEST_ASSERT_EQUAL(4012, b[2] | (b[3] << 8));
  TEST_ASSERT_EQUAL(-58, static_cast<int8_t>(b[4]));
  TEST_ASSERT_EQUAL_HEX8(0x2C, b[5]);
  TEST_ASSERT_EQUAL(250, b[6] | (b[7] << 8));
  TEST_ASSERT_EQUAL(3600, b[8] | (b[9] << 8));
  TEST_ASSERT_EQUAL(7, b[12]);
  TEST_ASSERT_EQUAL(1, b[15]);
}

static StatusPacket sample_status_v11() {
  StatusPacket s{};
  s.battery_pct = 64; s.battery_mv = 3871; s.rssi_dbm = -70;
  s.flags = ST_F_IMU_OK | ST_F_STREAMING;
  s.fs_hz = 500; s.uptime_s = 123456; s.dropped = 3; s.fw_major = 1; s.fw_minor = 1;
  s.hr_bpm = 72; s.reset_reason = 6; s.cfg_flags = ST_CFG_HR_ONBOARD | ST_CFG_FALL_DET;
  s.autooff_min = 10; s.events = ST_EV_FALL; s.fw_patch = 0;
  return s;
}

void test_status_v11_extension() {
  uint8_t b[24];
  StatusPacket s = sample_status_v11(), q{};
  TEST_ASSERT_EQUAL(24, encode_status(s, b, sizeof b));
  TEST_ASSERT_EQUAL(72, b[16]);
  TEST_ASSERT_EQUAL(6, b[17]);
  TEST_ASSERT_EQUAL_HEX8(0x03, b[18]);
  TEST_ASSERT_EQUAL(10, b[19]);
  TEST_ASSERT_EQUAL_HEX8(0x01, b[20]);
  TEST_ASSERT_EQUAL(0, b[21]);
  TEST_ASSERT_EQUAL(0, b[22]);
  TEST_ASSERT_EQUAL(0, b[23]);
  TEST_ASSERT_TRUE(decode_status(b, 24, q));
  TEST_ASSERT_EQUAL(3871, q.battery_mv);
  TEST_ASSERT_EQUAL(-70, q.rssi_dbm);
  TEST_ASSERT_EQUAL(123456u, q.uptime_s);
  TEST_ASSERT_EQUAL(72, q.hr_bpm);
  TEST_ASSERT_EQUAL(6, q.reset_reason);
  TEST_ASSERT_EQUAL(ST_CFG_HR_ONBOARD | ST_CFG_FALL_DET, q.cfg_flags);
  TEST_ASSERT_EQUAL(10, q.autooff_min);
  TEST_ASSERT_EQUAL(ST_EV_FALL, q.events);
}

void test_status_decode_v1_16_bytes() {
  // A v1 firmware status: 16 bytes. Base fields decode, extension reads as 0.
  uint8_t b[24];
  StatusPacket s = sample_status_v11(), q{};
  encode_status(s, b, sizeof b);
  memset(&q, 0xAA, sizeof q);
  TEST_ASSERT_TRUE(decode_status(b, 16, q));
  TEST_ASSERT_EQUAL(64, q.battery_pct);
  TEST_ASSERT_EQUAL(500, q.fs_hz);
  TEST_ASSERT_EQUAL(1, q.fw_minor);
  TEST_ASSERT_EQUAL(0, q.hr_bpm);
  TEST_ASSERT_EQUAL(0, q.reset_reason);
  TEST_ASSERT_EQUAL(0, q.cfg_flags);
  TEST_ASSERT_EQUAL(0, q.autooff_min);
  TEST_ASSERT_EQUAL(0, q.events);
  // Lengths between 16 and 24 are treated as v1; shorter or wrong type fails.
  TEST_ASSERT_TRUE(decode_status(b, 20, q));
  TEST_ASSERT_EQUAL(0, q.hr_bpm);
  TEST_ASSERT_FALSE(decode_status(b, 15, q));
  b[0] = PKT_ECG;
  TEST_ASSERT_FALSE(decode_status(b, 24, q));
}

void test_ecg_tilt_and_new_flags() {
  uint8_t b[128];
  EcgPacket p = sample_ecg(), q{};
  p.tilt_deg = 47;
  p.flags |= ECG_F_FALL | ECG_F_HR_ON;
  size_t n = encode_ecg(p, b, sizeof b);
  TEST_ASSERT_EQUAL(47, b[9]);
  TEST_ASSERT_EQUAL_HEX8(0x71, b[1]);
  TEST_ASSERT_TRUE(decode_ecg(b, n, q));
  TEST_ASSERT_EQUAL(47, q.tilt_deg);
  p.tilt_deg = TILT_UNKNOWN;
  encode_ecg(p, b, sizeof b);
  TEST_ASSERT_EQUAL(127, b[9]);
}

void test_pong_and_ota_status() {
  uint8_t b[16];
  TEST_ASSERT_EQUAL(9, encode_pong(0xDEADBEEF, 0x00012345, b, sizeof b));
  TEST_ASSERT_EQUAL_HEX8(0x05, b[0]);
  TEST_ASSERT_EQUAL_HEX8(0xEF, b[1]);
  TEST_ASSERT_EQUAL_HEX8(0xDE, b[4]);
  TEST_ASSERT_EQUAL_HEX8(0x45, b[5]);
  uint32_t tok = 0, ms = 0;
  TEST_ASSERT_TRUE(decode_pong(b, 9, tok, ms));
  TEST_ASSERT_EQUAL_HEX32(0xDEADBEEF, tok);
  TEST_ASSERT_EQUAL_HEX32(0x00012345, ms);
  TEST_ASSERT_EQUAL(0, encode_pong(1, 2, b, 8));

  OtaStatus o{OTA_RECEIVING, 0x0001E000, OTA_ERR_NONE}, r{};
  TEST_ASSERT_EQUAL(7, encode_ota_status(o, b, sizeof b));
  TEST_ASSERT_EQUAL_HEX8(0x06, b[0]);
  TEST_ASSERT_EQUAL(1, b[1]);
  TEST_ASSERT_EQUAL_HEX8(0x00, b[2]);
  TEST_ASSERT_EQUAL_HEX8(0xE0, b[3]);
  TEST_ASSERT_EQUAL_HEX8(0x01, b[4]);
  TEST_ASSERT_EQUAL(0, b[6]);
  TEST_ASSERT_TRUE(decode_ota_status(b, 7, r));
  TEST_ASSERT_EQUAL(OTA_RECEIVING, r.state);
  TEST_ASSERT_EQUAL(0x0001E000u, r.bytes_written);
}

void test_frame_max_ota_chunk() {
  // 0x11 + u32 offset + 240 bytes = 245-byte payload, the largest serial OTA chunk.
  uint8_t payload[245];
  payload[0] = CTRL_OTA_CHUNK;
  for (size_t i = 1; i < sizeof payload; ++i) payload[i] = static_cast<uint8_t>(i * 7);
  uint8_t f[260];
  const size_t n = encode_frame(payload, sizeof payload, f, sizeof f);
  TEST_ASSERT_EQUAL(249, n);
  FrameParser fp;
  bool got = false;
  for (size_t i = 0; i < n; ++i) got = fp.push(f[i]);
  TEST_ASSERT_TRUE(got);
  TEST_ASSERT_EQUAL(245, fp.length());
  TEST_ASSERT_EQUAL_MEMORY(payload, fp.payload(), sizeof payload);
  // 255 is the most a u8 length can carry; 256 must be refused.
  uint8_t big[256] = {};
  uint8_t fb[300];
  TEST_ASSERT_EQUAL(259, encode_frame(big, 255, fb, sizeof fb));
  TEST_ASSERT_EQUAL(0, encode_frame(big, 256, fb, sizeof fb));
}

void test_frame_and_parser() {
  const uint8_t payload[] = {0x05, 0x10, 0x20, 0x30, 0x40};
  uint8_t f[16];
  size_t n = encode_frame(payload, sizeof payload, f, sizeof f);
  TEST_ASSERT_EQUAL(9, n);
  TEST_ASSERT_EQUAL_HEX8(0xA5, f[0]);
  TEST_ASSERT_EQUAL_HEX8(0x5A, f[1]);
  TEST_ASSERT_EQUAL(5, f[2]);
  TEST_ASSERT_EQUAL_HEX8(0x05 ^ 0x10 ^ 0x20 ^ 0x30 ^ 0x40, f[8]);

  FrameParser fp;
  // garbage, then a good frame, then a corrupted one
  const uint8_t junk[] = {0x00, 0xA5, 0x11, 0x5A};
  for (uint8_t b : junk) TEST_ASSERT_FALSE(fp.push(b));
  bool got = false;
  for (size_t i = 0; i < n; ++i) got = fp.push(f[i]);
  TEST_ASSERT_TRUE(got);
  TEST_ASSERT_EQUAL(5, fp.length());
  TEST_ASSERT_EQUAL_MEMORY(payload, fp.payload(), 5);
  f[8] ^= 0xFF;
  got = false;
  for (size_t i = 0; i < n; ++i) got = fp.push(f[i]);
  TEST_ASSERT_FALSE(got);
  TEST_ASSERT_EQUAL(1, fp.errors());
}

void test_synth_ecg_range_and_r_peaks() {
  SynthEcg s(250.0f, 72.0f, 42);
  int peaks = 0;
  bool above = false;
  for (int i = 0; i < 250 * 10; ++i) {
    int16_t c = s.next_counts();
    TEST_ASSERT_TRUE(c >= 0 && c <= 26400);
    float mv = c * 0.125f;
    if (!above && mv > 1650 + 800) { ++peaks; above = true; }
    if (above && mv < 1650 + 200) above = false;
  }
  // 72 bpm for 10 s is 12 beats, allow for variation
  TEST_ASSERT_INT_WITHIN(2, 12, peaks);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_ecg_length_and_offsets);
  RUN_TEST(test_ecg_roundtrip);
  RUN_TEST(test_ecg_rejects_small_buffer);
  RUN_TEST(test_status_offsets);
  RUN_TEST(test_status_v11_extension);
  RUN_TEST(test_status_decode_v1_16_bytes);
  RUN_TEST(test_ecg_tilt_and_new_flags);
  RUN_TEST(test_pong_and_ota_status);
  RUN_TEST(test_frame_max_ota_chunk);
  RUN_TEST(test_frame_and_parser);
  RUN_TEST(test_synth_ecg_range_and_r_peaks);
  return UNITY_END();
}
