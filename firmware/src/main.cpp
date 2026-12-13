// Medi Patch firmware - wearable single-lead ECG + IMU patch (POC).
//
// Data path:
//   sample task (ADC tick / ADS1115 RDY) -> 10-sample ECG packet + IMU
//     -> packet queue (2 s, drop-oldest) -> link task -> BLE notify + USB serial frame
//     -> SD stream buffer -> SD writer task (optional)
// The sample task also runs the on-patch detectors (lib/detectors): tilt and
// fall detection on every IMU reading, and the heart-rate detector on every
// ECG sample when enabled (0x0A).
// The link task owns the USB port and also runs OTA commands (ota.h), the
// once-a-second status and the auto power-off check.
// Both tasks are watched by the task watchdog (WDT_TIMEOUT_S).
// The wire format lives in lib/protocol and is described in docs/PACKET_FORMAT.md.
#include <Arduino.h>
#include <Wire.h>
#include <esp_sleep.h>
#include <esp_task_wdt.h>

#include "app_state.h"
#include "battery.h"
#include "beat_detector.h"
#include "ble_link.h"
#include "config.h"
#include "debug_log.h"
#include "device_info.h"
#include "ecg_adc.h"
#include "fall_detector.h"
#include "imu.h"
#include "ota.h"
#include "packet.h"
#include "pins.h"
#include "sd_logger.h"
#include "serial_link.h"
#include "settings.h"
#include "tilt.h"

AppState g_state;

namespace {

struct PacketSlot {
  uint8_t len;
  uint8_t data[mp::ECG_HDR_LEN + 2 * mp::ECG_MAX_N];
};

QueueHandle_t s_packets = nullptr;
TaskHandle_t s_sample_task = nullptr;
std::atomic<uint16_t> s_pending_fs{0};
std::atomic<bool> s_send_info{true};
std::atomic<uint32_t> s_identify_until{0};
uint16_t s_seq = 0;            // sample task only
uint32_t s_last_seq_sent = 0;  // link task only, for the Wokwi text line
int16_t s_last_ecg = 0;
imu::Sample s_last_imu{};
uint8_t s_power_flags = 0;  // USB / no battery / charging, from battery::update()

// On-patch detectors: used by the sample task only. Results cross to the link
// task (status) and the control path (fall acknowledge) through atomics.
mp::TiltFilter s_tilt;
mp::FallDetector s_fall;
mp::BeatDetector s_beat;
std::atomic<bool> s_fall_latched{false};
std::atomic<bool> s_fall_ack{false};
std::atomic<uint8_t> s_hr_bpm{0};
int8_t s_last_tilt = mp::TILT_UNKNOWN;  // for the Wokwi text line
#if !defined(WOKWI_SIM)
uint32_t s_last_host_ms = 0;            // link task: last time a host was attached
#endif

void i2c_scan() {
#if defined(DEBUG_TEXT) || defined(WOKWI_TEXT)
  Serial.print("I2C scan:");
  for (uint8_t a = 1; a < 127; ++a) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) Serial.printf(" 0x%02X", a);
  }
  Serial.println();
#endif
}

void enqueue(const PacketSlot& slot) {
  if (xQueueSend(s_packets, &slot, 0) == pdTRUE) return;
  // Queue full: drop the oldest packet, never block sampling.
  PacketSlot old;
  if (xQueueReceive(s_packets, &old, 0) == pdTRUE) {
    g_state.dropped_samples += old.data[8];
    g_state.overflow = true;
  }
  xQueueSend(s_packets, &slot, 0);
}

// Tilt and fall detection on one IMU reading (one per packet: 25 Hz at 250 Hz).
// imu::read() has already applied IMU_MOUNT_ROT180, so the axes here are the
// body frame both detectors expect (+Y head, +Z out of the chest, +X left).
void run_imu_detectors(const imu::Sample& s, uint32_t now_ms) {
  static uint32_t last_ms = 0;
  const float dt = last_ms ? (now_ms - last_ms) * 0.001f : 0.0f;
  last_ms = now_ms;
  const float ax = s.accel_mg[0], ay = s.accel_mg[1], az = s.accel_mg[2];
  const float gx = s.gyro_dps10[0] * 0.1f, gy = s.gyro_dps10[1] * 0.1f, gz = s.gyro_dps10[2] * 0.1f;
  s_tilt.update(ax, ay, az, gx, gy, gz, dt);
  if (s_fall.update(now_ms, ax, ay, az, gx, gy, gz)) DLOG("Fall detected");
}

void sample_task(void*) {
  if (!ecg_adc::begin(g_state.fs_hz, xTaskGetCurrentTaskHandle())) {
    DLOG("ECG ADC init failed");
  } else {
    DLOG("ECG ADC running: %s", ecg_adc::name());
    ble_link::refresh_info();  // device info now names the detected chip
  }
  esp_task_wdt_add(nullptr);
  mp::EcgPacket pkt{};
  uint8_t idx = 0;
  uint8_t lo_any = 0;
  bool hr_on = false;
  s_beat.reset(g_state.fs_hz);
  for (;;) {
    // Woken every sample, or every 100 ms if the ADC stalls: either way the
    // watchdog is fed well inside its 5 s.
    esp_task_wdt_reset();
    const uint32_t ticks = ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(100));
    if (ticks == 0) continue;
    if (ticks > 1) g_state.dropped_samples += ticks - 1;  // fell behind

    if (idx == 0) {
      // Apply a pending sample-rate change on a packet boundary.
      const uint16_t fs = s_pending_fs.exchange(0);
      if (fs && ecg_adc::set_rate(fs)) {
        g_state.fs_hz = fs;
        s_beat.reset(fs);
        s_send_info = true;
      }
      const bool want_hr = settings::hr_onboard();
      if (want_hr && !hr_on) s_beat.reset(g_state.fs_hz);  // fresh learning phase
      hr_on = want_hr;

      pkt = mp::EcgPacket{};
      pkt.t_ms = millis();
      pkt.n = ECG_SAMPLES_PER_PKT;
      imu::Sample s{};
      if (g_state.imu_ok && imu::read(s)) {
        memcpy(pkt.accel_mg, s.accel_mg, sizeof s.accel_mg);
        memcpy(pkt.gyro_dps10, s.gyro_dps10, sizeof s.gyro_dps10);
        pkt.flags |= mp::ECG_F_IMU_VALID;
        s_last_imu = s;
        run_imu_detectors(s, pkt.t_ms);
      }
      // Keeps the last estimate across a single failed read.
      pkt.tilt_deg = g_state.imu_ok ? s_tilt.tilt_byte() : mp::TILT_UNKNOWN;
      lo_any = 0;
    }

    lo_any |= ecg_adc::lead_off_bits();
    const int16_t x = ecg_adc::read_counts();
    pkt.ecg[idx++] = x;
    if (hr_on) s_beat.push(x);

    if (idx >= ECG_SAMPLES_PER_PKT) {
      idx = 0;
      pkt.seq = s_seq++;  // keeps counting while disconnected so hosts see gaps
      pkt.flags |= lo_any;
      if (g_state.sd_logging) pkt.flags |= mp::ECG_F_SD_LOG;
      if (g_state.overflow.exchange(false)) pkt.flags |= mp::ECG_F_OVERFLOW;
      if (s_fall_ack.exchange(false)) s_fall.ack();
      const bool fall = s_fall.latched(pkt.t_ms);
      s_fall_latched = fall;
      if (fall) pkt.flags |= mp::ECG_F_FALL;
      if (hr_on) pkt.flags |= mp::ECG_F_HR_ON;
      s_hr_bpm = hr_on ? s_beat.hr_bpm() : 0;
      s_last_ecg = pkt.ecg[ECG_SAMPLES_PER_PKT - 1];
      s_last_tilt = pkt.tilt_deg;

      PacketSlot slot;
      slot.len = static_cast<uint8_t>(mp::encode_ecg(pkt, slot.data, sizeof slot.data));
      sd_logger::push(slot.data, slot.len);
      enqueue(slot);
    }
  }
}

size_t build_status(uint8_t* out, size_t cap) {
  mp::StatusPacket s{};
  s.battery_pct = g_state.battery_pct;
  s.battery_mv = g_state.battery_mv;
  s.rssi_dbm = g_state.rssi_dbm;
  s.flags = (g_state.sd_present ? mp::ST_F_SD_PRESENT : 0) |
            (g_state.sd_logging ? mp::ST_F_SD_LOG : 0) |
            (g_state.imu_ok ? mp::ST_F_IMU_OK : 0) |
            (g_state.ads_ok ? mp::ST_F_ADS1115 : 0) |
            (g_state.streaming ? mp::ST_F_STREAMING : 0) | s_power_flags;
  s.fs_hz = g_state.fs_hz;
  s.uptime_s = millis() / 1000;
  const uint32_t d = g_state.dropped_samples;
  s.dropped = d > 0xFFFF ? 0xFFFF : static_cast<uint16_t>(d);
  s.fw_major = FW_VERSION_MAJOR;
  s.fw_minor = FW_VERSION_MINOR;
  s.hr_bpm = s_hr_bpm;
  s.reset_reason = device_info::reset_reason();
  s.cfg_flags = (settings::hr_onboard() ? mp::ST_CFG_HR_ONBOARD : 0) | mp::ST_CFG_FALL_DET;
  s.autooff_min = settings::auto_off_min();
  s.events = s_fall_latched ? mp::ST_EV_FALL : 0;
  s.fw_patch = FW_VERSION_PATCH;
  return mp::encode_status(s, out, cap);
}

void send_pong(Link to, uint32_t token) {
  uint8_t b[mp::PONG_LEN];
  const size_t n = mp::encode_pong(token, millis(), b, sizeof b);
  if (n) send_reply(to, b, n);
}

#if !defined(WOKWI_SIM)
// Power off: deep sleep with no wake source. The slide switch (power cycle) or
// the reset button starts the patch again.
[[noreturn]] void power_off() {
  DLOG("Auto power-off");
  sd_logger::stop();  // close the file cleanly if logging
  esp_deep_sleep_start();
}
#endif

// Called once a second from the link task. Not in Wokwi builds: the simulator
// never has a host attached and would just go to sleep.
void check_auto_off(uint32_t now) {
#if !defined(WOKWI_SIM)
  const uint8_t minutes = settings::auto_off_min();
  const bool host = g_state.ble_connected || serial_link::host_active(SERIAL_HOST_WINDOW_MS) ||
                    ota::active();
  if (minutes == 0 || host || s_last_host_ms == 0) {
    s_last_host_ms = now ? now : 1;  // the countdown starts when the host leaves
    return;
  }
  if (now - s_last_host_ms >= minutes * 60000u) power_off();
#else
  (void)now;
#endif
}

void wokwi_text_line() {
#if defined(WOKWI_TEXT)
  const bool gen = digitalRead(PIN_ADS_RDY) == HIGH;
  Serial.printf("t=%lus seq=%u fs=%u lo=%u%u ecg=%d (%.1f mV) acc=%d,%d,%d mg tilt=%d hr=%u fall=%d "
                "bat=%umV %u%% drop=%lu src=%s\r\n",
                static_cast<unsigned long>(millis() / 1000), static_cast<unsigned>(s_seq),
                static_cast<unsigned>(g_state.fs_hz.load()),
                digitalRead(PIN_LO_PLUS) == HIGH, digitalRead(PIN_LO_MINUS) == HIGH,
                s_last_ecg, s_last_ecg * 0.125f, s_last_imu.accel_mg[0], s_last_imu.accel_mg[1],
                s_last_imu.accel_mg[2], s_last_tilt, static_cast<unsigned>(s_hr_bpm.load()),
                s_fall_latched.load(), static_cast<unsigned>(g_state.battery_mv.load()),
                static_cast<unsigned>(g_state.battery_pct.load()),
                static_cast<unsigned long>(g_state.dropped_samples.load()), gen ? "generated" : "pot");
#endif
}

void link_task(void*) {
  esp_task_wdt_add(nullptr);
  uint32_t next_status = millis();
  bool warned_low = false;
  PacketSlot slot;
  for (;;) {
    // Loops at least every 10 ms (queue timeout). The longest step is an OTA
    // flash erase or the final image check, well under the 5 s watchdog.
    esp_task_wdt_reset();
    serial_link::poll();
    ota::service();

    if (xQueueReceive(s_packets, &slot, pdMS_TO_TICKS(10)) == pdTRUE) {
      ble_link::send_ecg(slot.data, slot.len);
      if (g_state.streaming) serial_link::send_payload(slot.data, slot.len);
      ++s_last_seq_sent;
    }

    if (s_send_info.exchange(false)) {
      ble_link::refresh_info();
      serial_link::send_info();
    }

    const uint32_t now = millis();
    if (static_cast<int32_t>(now - next_status) >= 0) {
      next_status += STATUS_PERIOD_MS;
      const battery::State b = battery::update(battery::read_mv());
      const uint16_t mv = b.mv;
      g_state.battery_mv = mv;
      g_state.battery_pct = b.pct;
      s_power_flags = (b.usb ? mp::ST_F_USB_POWER : 0) | (b.no_battery ? mp::ST_F_NO_BATTERY : 0) |
                      (b.charging ? mp::ST_F_CHARGING : 0);
      if (!b.usb && !b.no_battery && g_state.battery_pct <= BATTERY_LOW_PCT && !warned_low) {
        warned_low = true;
        DLOG("Battery low: %u mV", mv);
      }
      ble_link::poll_rssi();
      uint8_t st[mp::STATUS_LEN];
      const size_t n = build_status(st, sizeof st);
      ble_link::send_status(st, n);
      if (g_state.streaming || g_state.serial_host) serial_link::send_payload(st, n);
      wokwi_text_line();
      check_auto_off(now);
    }

#if PIN_IDENT_LED >= 0
    const uint32_t until = s_identify_until;
    digitalWrite(PIN_IDENT_LED, (until && now < until) ? ((now / 150) & 1) : LOW);
#endif
  }
}

}  // namespace

void send_reply(Link to, const uint8_t* p, size_t n) {
  if (to == Link::Ble) {
    ble_link::send_aux(p, n);
  } else {
    serial_link::send_payload(p, n);
  }
}

void handle_control(const uint8_t* d, size_t len, Link from) {
  if (!d || len == 0) return;
  switch (d[0]) {
    case mp::CTRL_START: g_state.streaming = true; break;
    case mp::CTRL_STOP: g_state.streaming = false; break;
    case mp::CTRL_SD_ON: sd_logger::start(); break;
    case mp::CTRL_SD_OFF: sd_logger::stop(); break;
    case mp::CTRL_TIME_SYNC:
      if (len >= 5) {
        const uint32_t unix = d[1] | (d[2] << 8) | (d[3] << 16) | (static_cast<uint32_t>(d[4]) << 24);
        g_state.unix_offset = unix - millis() / 1000;
      }
      break;
    case mp::CTRL_IDENTIFY:
      // No user LED is fitted: answer with a PONG (token 0) so the host can
      // show that the patch responded.
      s_identify_until = millis() + 3000;
      DLOG("Identify");
      send_pong(from, 0);
      break;
    case mp::CTRL_SET_FS:
      if (len >= 3) {
        const uint16_t fs = d[1] | (d[2] << 8);
        if (fs == 125 || fs == 250 || fs == 500) s_pending_fs = fs;
      }
      break;
    case mp::CTRL_SEND_INFO: s_send_info = true; break;
    case mp::CTRL_AUTO_OFF:
      if (len >= 2 && settings::set_auto_off_min(d[1])) s_send_info = true;
      break;
    case mp::CTRL_HR_ONBOARD:
      if (len >= 2) {
        settings::set_hr_onboard(d[1] != 0);
        s_send_info = true;
      }
      break;
    case mp::CTRL_FALL_ACK:
      s_fall_ack = true;        // the sample task clears the detector latch
      s_fall_latched = false;   // and the next status already shows it cleared
      break;
    case mp::CTRL_PING:
      if (len >= 5) send_pong(from, mp::read_u32le(d + 1));
      break;
    case mp::CTRL_OTA_BEGIN:
    case mp::CTRL_OTA_CHUNK:
    case mp::CTRL_OTA_END:
    case mp::CTRL_OTA_ABORT:
      ota::submit(d, len, from);  // runs in the link task, see ota.h
      break;
    default: break;
  }
}

void setup() {
  serial_link::begin();
#if defined(DEBUG_TEXT)
  delay(2500);  // debug build: let the serial monitor reconnect before the banner
#endif
#if defined(WOKWI_SIM)
  delay(200);
  g_state.streaming = true;  // nobody sends 0x01 inside the simulator
#endif
  settings::begin();
  device_info::begin();
  Serial.printf("\r\nMedi Patch fw %s | ADC %s | %s | reset %s\r\n", FW_VERSION_STR, ECG_ADC_NAME,
                device_info::ble_name(), device_info::reset_name());

  // Task watchdog: a hung sample or link task restarts the patch, and the next
  // boot reports "watchdog" (status byte 17, device-info "reset").
  esp_task_wdt_init(WDT_TIMEOUT_S, true);

#if PIN_IDENT_LED >= 0
  pinMode(PIN_IDENT_LED, OUTPUT);
#endif
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, 400000);
  i2c_scan();
  g_state.imu_ok = imu::begin();
  battery::begin();
  sd_logger::begin();
  ota::begin();  // before BLE: a control write may arrive as soon as it advertises
  ble_link::begin();

  s_packets = xQueueCreate(PKT_QUEUE_DEPTH, sizeof(PacketSlot));
  xTaskCreate(link_task, "link", 6144, nullptr, 3, nullptr);
  xTaskCreate(sample_task, "sample", 4096, nullptr, configMAX_PRIORITIES - 2, &s_sample_task);
}

void loop() {
  vTaskDelay(pdMS_TO_TICKS(2000));
#if defined(DEBUG_TEXT)
  // Debug build only: a status line every 2 s while no host is streaming
  // (text would corrupt the binary frames once the dashboard starts a stream).
  if (!g_state.streaming) {
    DLOG("alive t=%lus ads=%d imu=%d sd=%d ble=%d bat=%umV lo=%d%d",
         static_cast<unsigned long>(millis() / 1000), g_state.ads_ok.load(), g_state.imu_ok.load(),
         g_state.sd_present.load(), g_state.ble_connected.load(),
         static_cast<unsigned>(g_state.battery_mv.load()), digitalRead(PIN_LO_PLUS) == HIGH,
         digitalRead(PIN_LO_MINUS) == HIGH);
  }
#endif
}
