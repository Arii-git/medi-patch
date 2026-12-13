// Medi Patch - breadboard bench test.
//
// Checks each module on its own and prints one readable report per second:
//   I2C scan, ADS1115 (A0 voltage, ALERT/RDY rate), MPU-6050 (WHO_AM_I, accel),
//   AD8232 (LO+/LO-, OUTPUT on D1), battery divider on A0, microSD write/read.
// A module that is not wired yet just shows "not found"; nothing else stops.
// No external libraries: everything is plain Wire / SPI / SD from the ESP32 core.
#include <Arduino.h>
#include <SD.h>
#include <SPI.h>
#include <Wire.h>
#include <esp_timer.h>

#include "../../../firmware/include/pins.h"

namespace {

// ---- ADS1115 registers ----
constexpr uint8_t ADS_CONV = 0x00;
constexpr uint8_t ADS_CONFIG = 0x01;
constexpr uint8_t ADS_LO_THRESH = 0x02;
constexpr uint8_t ADS_HI_THRESH = 0x03;
// Continuous, AIN0 vs GND, +/-4.096 V (125 uV/LSB), 250 SPS, ALERT/RDY as conversion-ready.
constexpr uint16_t ADS_CFG_CONT_A0 = 0x42A0;
// Same settings for an ADS1015 (12-bit sibling, same pins and address): its
// data-rate code 101 means 2400 SPS, so 250 SPS is code 001.
constexpr uint16_t ADS1015_CFG_CONT_A0 = 0x4220;

// ---- MPU-6050 registers ----
constexpr uint8_t MPU_PWR_MGMT_1 = 0x6B;
constexpr uint8_t MPU_WHO_AM_I = 0x75;
constexpr uint8_t MPU_ACCEL_XOUT_H = 0x3B;

volatile uint32_t g_rdy_edges = 0;      // accepted conversion-ready pulses
volatile uint32_t g_rdy_raw = 0;        // every falling edge, including glitches
volatile int64_t g_rdy_last_us = 0;
volatile bool g_rdy_flag = false;

bool g_ads_ok = false;
const char* g_ads_chip = "ADS1115";
bool g_mpu_ok = false;
uint8_t g_mpu_who = 0;
String g_sd_result = "not tested";

// Per-second ECG stats from the ADS1115
int32_t g_min = INT32_MAX, g_max = INT32_MIN, g_last = 0;
uint32_t g_reads = 0;

void IRAM_ATTR on_rdy() {
  g_rdy_raw = g_rdy_raw + 1;
  // 250 SPS = one pulse every 4 ms. A slow or noisy edge can trigger several
  // interrupts per pulse, so ignore edges closer than 2 ms to the last one.
  const int64_t now = esp_timer_get_time();
  if (now - g_rdy_last_us < 2000) return;
  g_rdy_last_us = now;
  g_rdy_edges = g_rdy_edges + 1;
  g_rdy_flag = true;
}

bool i2c_present(uint8_t addr) {
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}

bool ads_write16(uint8_t reg, uint16_t v) {
  Wire.beginTransmission(I2C_ADDR_ADS1115);
  Wire.write(reg);
  Wire.write(static_cast<uint8_t>(v >> 8));
  Wire.write(static_cast<uint8_t>(v & 0xFF));
  return Wire.endTransmission() == 0;
}

bool ads_read16(uint8_t reg, int16_t& out) {
  Wire.beginTransmission(I2C_ADDR_ADS1115);
  Wire.write(reg);
  if (Wire.endTransmission() != 0) return false;
  if (Wire.requestFrom(static_cast<uint8_t>(I2C_ADDR_ADS1115), static_cast<uint8_t>(2)) != 2) return false;
  const uint8_t hi = Wire.read();
  const uint8_t lo = Wire.read();
  out = static_cast<int16_t>((hi << 8) | lo);
  return true;
}

bool mpu_write(uint8_t reg, uint8_t v) {
  Wire.beginTransmission(I2C_ADDR_MPU6050);
  Wire.write(reg);
  Wire.write(v);
  return Wire.endTransmission() == 0;
}

bool mpu_read(uint8_t reg, uint8_t* buf, uint8_t n) {
  Wire.beginTransmission(I2C_ADDR_MPU6050);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(static_cast<uint8_t>(I2C_ADDR_MPU6050), n) != n) return false;
  for (uint8_t i = 0; i < n; ++i) buf[i] = Wire.read();
  return true;
}

void ads_begin() {
  if (!i2c_present(I2C_ADDR_ADS1115)) return;
  // Hi_thresh MSB = 1 and Lo_thresh MSB = 0 turns ALERT/RDY into a conversion-ready pulse.
  g_ads_ok = ads_write16(ADS_LO_THRESH, 0x0000) && ads_write16(ADS_HI_THRESH, 0x8000) &&
             ads_write16(ADS_CONFIG, ADS_CFG_CONT_A0);
  pinMode(PIN_ADS_RDY, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(PIN_ADS_RDY), on_rdy, FALLING);
  if (!g_ads_ok) return;
  // Chip check: an ADS1115 gives ~250 pulses/s with this setting, an ADS1015
  // gives ~2400/s. Count raw edges for 200 ms.
  const uint32_t r0 = g_rdy_raw;
  delay(200);
  const uint32_t n = g_rdy_raw - r0;
  if (n > 200) {
    g_ads_chip = "ADS1015";
    ads_write16(ADS_CONFIG, ADS1015_CFG_CONT_A0);
  }
  Serial.printf("ADC chip: %s (%lu pulses in 200 ms at the ADS1115 250 SPS setting)\r\n", g_ads_chip,
                static_cast<unsigned long>(n));
}

void mpu_begin() {
  if (!i2c_present(I2C_ADDR_MPU6050)) return;
  mpu_read(MPU_WHO_AM_I, &g_mpu_who, 1);
  g_mpu_ok = mpu_write(MPU_PWR_MGMT_1, 0x00);  // wake up, +/-2 g default
}

void sd_test() {
  SPI.begin(PIN_SD_SCK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS);
  if (!SD.begin(PIN_SD_CS, SPI, 4000000)) {
    g_sd_result = "not found (check wiring, 3.3 V supply, FAT32 card)";
    return;
  }
  const uint64_t mb = SD.cardSize() / (1024ULL * 1024ULL);
  File f = SD.open("/bench.txt", FILE_WRITE);
  if (!f) {
    g_sd_result = "card found (" + String(static_cast<uint32_t>(mb)) + " MB) but write FAILED";
    return;
  }
  const String msg = "medi patch bench " + String(millis());
  f.println(msg);
  f.close();
  f = SD.open("/bench.txt", FILE_READ);
  String back = f ? f.readStringUntil('\n') : String();
  if (f) f.close();
  back.trim();
  g_sd_result = "OK, " + String(static_cast<uint32_t>(mb)) + " MB, write/read " +
                (back == msg ? "OK" : "MISMATCH");
}

uint32_t battery_mv() {
  uint32_t sum = 0;
  for (int i = 0; i < 16; ++i) sum += analogReadMilliVolts(PIN_BATT_SENSE);
  return (sum / 16) * 2;  // 2 x 220k divider
}

void report() {
  static uint32_t last_edges = 0, last_raw = 0;
  const uint32_t edges = g_rdy_edges;
  const uint32_t rate = edges - last_edges;
  last_edges = edges;
  const uint32_t raw = g_rdy_raw;
  const uint32_t raw_rate = raw - last_raw;
  last_raw = raw;

  Serial.printf("\r\n--- t=%lu s ---\r\n", static_cast<unsigned long>(millis() / 1000));

  Serial.print("I2C scan:");
  int found = 0;
  for (uint8_t a = 1; a < 127; ++a) {
    if (i2c_present(a)) {
      Serial.printf(" 0x%02X", a);
      ++found;
    }
  }
  Serial.println(found ? "" : " nothing (check SDA=D4, SCL=D5, 3V3, GND)");

  if (g_ads_ok) {
    if (g_reads) {
      Serial.printf("%s  OK   A0 last %.1f mV  min %.1f  max %.1f  p-p %.1f mV  RDY %lu/s (expect ~250)  raw edges %lu/s  reads %lu/s\r\n",
                    g_ads_chip, g_last * 0.125f, g_min * 0.125f, g_max * 0.125f, (g_max - g_min) * 0.125f,
                    static_cast<unsigned long>(rate), static_cast<unsigned long>(raw_rate),
                    static_cast<unsigned long>(g_reads));
    } else {
      Serial.printf("ADS1115  OK   but no conversions read  RDY %lu/s (check ALRT -> D6)\r\n",
                    static_cast<unsigned long>(rate));
    }
  } else {
    Serial.println("ADS1115  not found at 0x48 (ADDR must go to GND)");
  }

  if (g_mpu_ok) {
    uint8_t b[6];
    if (mpu_read(MPU_ACCEL_XOUT_H, b, 6)) {
      int16_t mg[3];
      for (int k = 0; k < 3; ++k) {
        const int16_t raw = static_cast<int16_t>((b[2 * k] << 8) | b[2 * k + 1]);
        mg[k] = static_cast<int16_t>((static_cast<int32_t>(raw) * 1000) / 16384);
      }
      Serial.printf("MPU-6050 OK   WHO_AM_I 0x%02X  accel x %d  y %d  z %d mg (flat: z ~ +1000)\r\n",
                    g_mpu_who, mg[0], mg[1], mg[2]);
    } else {
      Serial.println("MPU-6050 read FAILED");
    }
  } else {
    Serial.println("MPU-6050 not found at 0x68");
  }

  Serial.printf("AD8232   LO+ %d  LO- %d (1 = electrode off)  OUTPUT on D1 %lu mV\r\n",
                digitalRead(PIN_LO_PLUS), digitalRead(PIN_LO_MINUS),
                static_cast<unsigned long>(analogReadMilliVolts(PIN_ECG_INTERNAL)));

  Serial.printf("Battery  %lu mV at BAT+ (A0 x 2)\r\n", static_cast<unsigned long>(battery_mv()));
  Serial.printf("microSD  %s\r\n", g_sd_result.c_str());

  g_min = INT32_MAX;
  g_max = INT32_MIN;
  g_reads = 0;
}

}  // namespace

void setup() {
  Serial.begin(115200);
  const uint32_t t0 = millis();
  while (!Serial && millis() - t0 < 3000) delay(10);
  Serial.println("\r\nMedi Patch bench test. Press RESET on the XIAO to rerun the SD test.");

  pinMode(PIN_LO_PLUS, INPUT);
  pinMode(PIN_LO_MINUS, INPUT);
  analogSetPinAttenuation(PIN_BATT_SENSE, ADC_11db);
  analogSetPinAttenuation(PIN_ECG_INTERNAL, ADC_11db);

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, 400000);
  ads_begin();
  mpu_begin();
  sd_test();
}

void loop() {
  static uint32_t next = millis() + 1000;

  if (g_ads_ok && g_rdy_flag) {
    g_rdy_flag = false;
    int16_t v;
    if (ads_read16(ADS_CONV, v)) {
      g_last = v;
      if (v < g_min) g_min = v;
      if (v > g_max) g_max = v;
      ++g_reads;
    }
  }

  if (static_cast<int32_t>(millis() - next) >= 0) {
    next += 1000;
    report();
  }
}
