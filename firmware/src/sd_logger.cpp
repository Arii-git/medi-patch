#include "sd_logger.h"

#if !defined(WITH_SD)
namespace sd_logger {
bool begin() { return false; }
bool start() { return false; }
void stop() {}
void push(const uint8_t*, size_t) {}
}  // namespace sd_logger
#else

#include <Preferences.h>
#include <SD.h>
#include <SPI.h>
#include <freertos/stream_buffer.h>

#include "app_state.h"
#include "debug_log.h"
#include "pins.h"

namespace sd_logger {
namespace {

constexpr size_t kBlock = 4096;
constexpr uint32_t kFlushMs = 2000;
StreamBufferHandle_t s_stream = nullptr;
File s_file;
uint32_t s_boot = 0;
uint32_t s_index = 0;
SemaphoreHandle_t s_lock = nullptr;

void writer_task(void*) {
  static uint8_t block[kBlock];
  size_t fill = 0;
  uint32_t last_flush = millis();
  for (;;) {
    const size_t got = xStreamBufferReceive(s_stream, block + fill, kBlock - fill, pdMS_TO_TICKS(250));
    fill += got;
    const bool due = millis() - last_flush >= kFlushMs;
    if (fill == kBlock || (due && fill)) {
      xSemaphoreTake(s_lock, portMAX_DELAY);
      if (s_file) s_file.write(block, fill);
      if (due && s_file) s_file.flush();
      xSemaphoreGive(s_lock);
      fill = 0;
      if (due) last_flush = millis();
    }
  }
}

}  // namespace

bool begin() {
  SPI.begin(PIN_SD_SCK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS);
  if (!SD.begin(PIN_SD_CS, SPI, 20000000)) {
    DLOG("SD not found");
    return false;
  }
  Preferences prefs;
  prefs.begin("mp", false);
  s_boot = prefs.getUInt("boot", 0) + 1;
  prefs.putUInt("boot", s_boot);
  prefs.end();
  s_lock = xSemaphoreCreateMutex();
  s_stream = xStreamBufferCreate(16 * 1024, 1);
  xTaskCreate(writer_task, "sd_writer", 4096, nullptr, 1, nullptr);
  g_state.sd_present = true;
  return true;
}

bool start() {
  if (!g_state.sd_present) return false;
  stop();
  char path[32];
  snprintf(path, sizeof path, "/MP_%lu_%lu.bin", static_cast<unsigned long>(s_boot),
           static_cast<unsigned long>(++s_index));
  xSemaphoreTake(s_lock, portMAX_DELAY);
  s_file = SD.open(path, FILE_WRITE);
  xSemaphoreGive(s_lock);
  g_state.sd_logging = static_cast<bool>(s_file);
  DLOG("SD logging to %s: %s", path, g_state.sd_logging ? "ok" : "failed");
  return g_state.sd_logging;
}

void stop() {
  if (!s_lock) return;
  g_state.sd_logging = false;
  vTaskDelay(pdMS_TO_TICKS(300));  // let the writer drain
  xSemaphoreTake(s_lock, portMAX_DELAY);
  if (s_file) {
    s_file.flush();
    s_file.close();
  }
  xSemaphoreGive(s_lock);
}

void push(const uint8_t* pkt, size_t n) {
  if (!g_state.sd_logging || !s_stream) return;
  if (xStreamBufferSpacesAvailable(s_stream) < n) return;  // never block sampling
  xStreamBufferSend(s_stream, pkt, n, 0);
}

}  // namespace sd_logger
#endif
