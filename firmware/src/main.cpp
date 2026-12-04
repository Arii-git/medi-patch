// Medi Patch firmware - wearable single-lead ECG + IMU patch (POC).
//
// Data path:
//   sample task (ADC tick / ADS1115 RDY) -> 10-sample ECG packet + IMU
//     -> packet queue (2 s, drop-oldest) -> link task -> BLE notify + USB serial frame
//     -> SD stream buffer -> SD writer task (optional)
// The wire format lives in lib/protocol and is described in docs/PACKET_FORMAT.md.
#include <Arduino.h>
#include <Wire.h>

#include "app_state.h"
#include "battery.h"
#include "ble_link.h"
#include "config.h"
#include "debug_log.h"
#include "device_info.h"
#include "ecg_adc.h"
#include "imu.h"
#include "packet.h"
#include "pins.h"
#include "sd_logger.h"
#include "serial_link.h"

AppState g_state;

namespace {

struct PacketSlot {
  uint8_t len;
  uint8_t data[mp::ECG_HDR_LEN + 2 * mp::ECG_MAX_N];
};

QueueHandle_t s_packets = nullptr;
// Serialises the producer's send/drop-oldest/retry with the consumer's receive.
// Held only around non-blocking queue calls.
SemaphoreHandle_t s_queue_lock = nullptr;
TaskHandle_t s_sample_task = nullptr;
std::atomic<uint16_t> s_pending_fs{0};
std::atomic<bool> s_send_info{true};
std::atomic<uint32_t> s_identify_until{0};
uint32_t s_last_seq_sent = 0;  // link task only, for the Wokwi text line

// Latest values for the Wokwi text line: written by the sample task, read by the
// link task. Guarded by s_last_mux.
portMUX_TYPE s_last_mux = portMUX_INITIALIZER_UNLOCKED;
uint16_t s_seq = 0;
int16_t s_last_ecg = 0;
imu::Sample s_last_imu{};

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
  xSemaphoreTake(s_queue_lock, portMAX_DELAY);
  if (xQueueSend(s_packets, &slot, 0) != pdTRUE) {
    // Queue full: drop the oldest packet, never block sampling.
    PacketSlot old;
    if (xQueueReceive(s_packets, &old, 0) == pdTRUE) {
      g_state.dropped_samples += old.data[8];
      g_state.overflow = true;
    }
    xQueueSend(s_packets, &slot, 0);
  }
  xSemaphoreGive(s_queue_lock);
}

// Waits up to timeout for a packet without holding the lock, then takes it under the lock.
bool dequeue(PacketSlot& slot, TickType_t timeout) {
  if (xQueuePeek(s_packets, &slot, timeout) != pdTRUE) return false;
  xSemaphoreTake(s_queue_lock, portMAX_DELAY);
  const bool got = xQueueReceive(s_packets, &slot, 0) == pdTRUE;
  xSemaphoreGive(s_queue_lock);
  return got;
}

void sample_task(void*) {
  if (!ecg_adc::begin(g_state.fs_hz, xTaskGetCurrentTaskHandle())) {
    DLOG("ECG ADC init failed");
  }
  mp::EcgPacket pkt{};
  uint8_t idx = 0;
  uint8_t lo_any = 0;
  for (;;) {
    const uint32_t ticks = ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(100));
    if (ticks == 0) continue;
    if (ticks > 1) g_state.dropped_samples += ticks - 1;  // fell behind

    if (idx == 0) {
      // Apply a pending sample-rate change on a packet boundary.
      const uint16_t fs = s_pending_fs.exchange(0);
      if (fs && ecg_adc::set_rate(fs)) {
        g_state.fs_hz = fs;
        s_send_info = true;
      }
      pkt = mp::EcgPacket{};
      pkt.t_ms = millis();
      pkt.n = ECG_SAMPLES_PER_PKT;
      imu::Sample s{};
      if (g_state.imu_ok && imu::read(s)) {
        memcpy(pkt.accel_mg, s.accel_mg, sizeof s.accel_mg);
        memcpy(pkt.gyro_dps10, s.gyro_dps10, sizeof s.gyro_dps10);
        pkt.flags |= mp::ECG_F_IMU_VALID;
        portENTER_CRITICAL(&s_last_mux);
        s_last_imu = s;
        portEXIT_CRITICAL(&s_last_mux);
      }
      lo_any = 0;
    }

    lo_any |= ecg_adc::lead_off_bits();
    pkt.ecg[idx++] = ecg_adc::read_counts();

    if (idx >= ECG_SAMPLES_PER_PKT) {
      idx = 0;
      pkt.flags |= lo_any;
      if (g_state.sd_logging) pkt.flags |= mp::ECG_F_SD_LOG;
      if (g_state.overflow.exchange(false)) pkt.flags |= mp::ECG_F_OVERFLOW;
      portENTER_CRITICAL(&s_last_mux);
      pkt.seq = s_seq++;  // keeps counting while disconnected so hosts see gaps
      s_last_ecg = pkt.ecg[ECG_SAMPLES_PER_PKT - 1];
      portEXIT_CRITICAL(&s_last_mux);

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
            (g_state.streaming ? mp::ST_F_STREAMING : 0);
  s.fs_hz = g_state.fs_hz;
  s.uptime_s = millis() / 1000;
  const uint32_t d = g_state.dropped_samples;
  s.dropped = d > 0xFFFF ? 0xFFFF : static_cast<uint16_t>(d);
  s.fw_major = FW_VERSION_MAJOR;
  s.fw_minor = FW_VERSION_MINOR;
  return mp::encode_status(s, out, cap);
}

void wokwi_text_line() {
#if defined(WOKWI_TEXT)
  portENTER_CRITICAL(&s_last_mux);
  const uint16_t seq = s_seq;
  const int16_t ecg = s_last_ecg;
  const imu::Sample imu_s = s_last_imu;
  portEXIT_CRITICAL(&s_last_mux);

  const bool gen = digitalRead(PIN_ADS_RDY) == HIGH;
  Serial.printf("t=%lus seq=%u fs=%u lo=%u%u ecg=%d (%.1f mV) acc=%d,%d,%d mg bat=%umV %u%% drop=%lu src=%s\r\n",
                static_cast<unsigned long>(millis() / 1000), static_cast<unsigned>(seq),
                static_cast<unsigned>(g_state.fs_hz.load()),
                digitalRead(PIN_LO_PLUS) == HIGH, digitalRead(PIN_LO_MINUS) == HIGH,
                ecg, ecg * 0.125f, imu_s.accel_mg[0], imu_s.accel_mg[1],
                imu_s.accel_mg[2], static_cast<unsigned>(g_state.battery_mv.load()),
                static_cast<unsigned>(g_state.battery_pct.load()),
                static_cast<unsigned long>(g_state.dropped_samples.load()), gen ? "generated" : "pot");
#endif
}

void link_task(void*) {
  uint32_t next_status = millis();
  bool warned_low = false;
  PacketSlot slot;
  for (;;) {
    serial_link::poll();

    if (dequeue(slot, pdMS_TO_TICKS(10))) {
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
      const uint16_t mv = battery::read_mv();
      g_state.battery_mv = mv;
      g_state.battery_pct = battery::percent(mv);
      if (g_state.battery_pct <= BATTERY_LOW_PCT && !warned_low) {
        warned_low = true;
        DLOG("Battery low: %u mV", mv);
      }
      ble_link::poll_rssi();
      uint8_t st[mp::STATUS_LEN];
      const size_t n = build_status(st, sizeof st);
      ble_link::send_status(st, n);
      if (g_state.streaming || g_state.serial_host) serial_link::send_payload(st, n);
      wokwi_text_line();
    }

#if PIN_IDENT_LED >= 0
    const uint32_t until = s_identify_until;
    digitalWrite(PIN_IDENT_LED, (until && now < until) ? ((now / 150) & 1) : LOW);
#endif
  }
}

}  // namespace

void handle_control(const uint8_t* d, size_t len) {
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
      s_identify_until = millis() + 3000;
      DLOG("Identify");
      break;
    case mp::CTRL_SET_FS:
      if (len >= 3) {
        const uint16_t fs = d[1] | (d[2] << 8);
        if (fs == 125 || fs == 250 || fs == 500) s_pending_fs = fs;
      }
      break;
    case mp::CTRL_SEND_INFO: s_send_info = true; break;
    default: break;
  }
}

void setup() {
  serial_link::begin();
#if defined(WOKWI_SIM)
  delay(200);
  g_state.streaming = true;  // nobody sends 0x01 inside the simulator
#endif
  device_info::begin();
  Serial.printf("\r\nMedi Patch fw %s | ADC %s | %s\r\n", FW_VERSION_STR, ECG_ADC_NAME,
                device_info::ble_name());

#if PIN_IDENT_LED >= 0
  pinMode(PIN_IDENT_LED, OUTPUT);
#endif
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, 400000);
  i2c_scan();
  g_state.imu_ok = imu::begin();
  battery::begin();
  sd_logger::begin();
  ble_link::begin();

  s_packets = xQueueCreate(PKT_QUEUE_DEPTH, sizeof(PacketSlot));
  s_queue_lock = xSemaphoreCreateMutex();
  xTaskCreate(link_task, "link", 6144, nullptr, 3, nullptr);
  xTaskCreate(sample_task, "sample", 4096, nullptr, configMAX_PRIORITIES - 2, &s_sample_task);
}

void loop() {
  vTaskDelay(pdMS_TO_TICKS(1000));
}
