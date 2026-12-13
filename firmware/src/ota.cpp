#include "ota.h"

#include <Update.h>

#include <atomic>

#include "config.h"
#include "debug_log.h"
#include "packet.h"

namespace ota {
namespace {

struct Cmd {
  Link from;
  uint8_t len;
  uint8_t data[mp::MAX_PAYLOAD];
};

// The host waits for a reply per command, so two slots are plenty.
constexpr UBaseType_t kQueueDepth = 2;

QueueHandle_t s_cmds = nullptr;
std::atomic<bool> s_active{false};
std::atomic<uint32_t> s_written{0};
uint32_t s_size = 0;          // link task only from here down
uint32_t s_last_chunk_ms = 0;
uint32_t s_last_offset = 0;
uint32_t s_restart_at = 0;
Link s_from = Link::Serial;

void reply(Link to, uint8_t state, uint8_t err) {
  mp::OtaStatus o{state, s_written.load(), err};
  uint8_t b[mp::OTA_STATUS_LEN];
  const size_t n = mp::encode_ota_status(o, b, sizeof b);
  if (n) send_reply(to, b, n);
}

void fail(Link to, uint8_t err) {
  if (s_active) Update.abort();
  s_active = false;
  DLOG("OTA error %u (%s) at %lu bytes", err, Update.errorString(),
       static_cast<unsigned long>(s_written.load()));
  reply(to, mp::OTA_ERROR, err);
}

void on_begin(const Cmd& c) {
  if (s_active) Update.abort();  // a new begin restarts the transfer
  s_active = false;
  s_written = 0;
  s_last_offset = 0;
  const uint32_t size = c.len >= 5 ? mp::read_u32le(c.data + 1) : 0;
  if (size == 0 || !Update.begin(size, U_FLASH)) {
    DLOG("OTA begin failed for %lu bytes: %s", static_cast<unsigned long>(size),
         Update.errorString());
    reply(c.from, mp::OTA_ERROR, mp::OTA_ERR_BEGIN);
    return;
  }
  s_size = size;
  s_from = c.from;
  s_last_chunk_ms = millis();
  s_active = true;
  DLOG("OTA begin, %lu bytes", static_cast<unsigned long>(size));
  reply(c.from, mp::OTA_RECEIVING, mp::OTA_ERR_NONE);
}

void on_chunk(Cmd& c) {
  if (!s_active) {
    reply(c.from, mp::OTA_ERROR, mp::OTA_ERR_NOT_ACTIVE);
    return;
  }
  if (c.len < 5) {
    fail(c.from, mp::OTA_ERR_ORDER);
    return;
  }
  const uint32_t offset = mp::read_u32le(c.data + 1);
  const uint32_t n = c.len - 5u;
  const uint32_t written = s_written;
  s_from = c.from;
  s_last_chunk_ms = millis();
  // The host resends a chunk when our reply was lost: acknowledge it again
  // instead of failing the whole update.
  if (n > 0 && offset == s_last_offset && offset + n == written) {
    reply(c.from, mp::OTA_RECEIVING, mp::OTA_ERR_NONE);
    return;
  }
  if (offset != written || written + n > s_size) {
    fail(c.from, mp::OTA_ERR_ORDER);
    return;
  }
  if (n > 0 && Update.write(c.data + 5, n) != n) {
    fail(c.from, mp::OTA_ERR_WRITE);
    return;
  }
  s_last_offset = offset;
  s_written = written + n;
  reply(c.from, mp::OTA_RECEIVING, mp::OTA_ERR_NONE);
}

void on_end(const Cmd& c) {
  if (!s_active) {
    reply(c.from, mp::OTA_ERROR, mp::OTA_ERR_NOT_ACTIVE);
    return;
  }
  if (s_written != s_size) {
    fail(c.from, mp::OTA_ERR_ORDER);
    return;
  }
  // end(true) checks the image and marks the new partition bootable.
  const bool ok = Update.end(true);
  s_active = false;
  if (!ok) {
    DLOG("OTA end failed: %s", Update.errorString());
    reply(c.from, mp::OTA_ERROR, mp::OTA_ERR_END);
    return;
  }
  DLOG("OTA done, restarting");
  reply(c.from, mp::OTA_DONE, mp::OTA_ERR_NONE);
  s_restart_at = millis() + OTA_RESTART_DELAY_MS;
  if (s_restart_at == 0) s_restart_at = 1;
}

void on_abort(const Cmd& c) {
  if (s_active) Update.abort();
  s_active = false;
  s_written = 0;
  reply(c.from, mp::OTA_IDLE, mp::OTA_ERR_NONE);
}

}  // namespace

void begin() { s_cmds = xQueueCreate(kQueueDepth, sizeof(Cmd)); }

void submit(const uint8_t* d, size_t len, Link from) {
  if (!d || len == 0 || len > mp::MAX_PAYLOAD) return;
  Cmd c;
  c.from = from;
  c.len = static_cast<uint8_t>(len);
  memcpy(c.data, d, len);
  if (!s_cmds || xQueueSend(s_cmds, &c, 0) != pdTRUE) {
    // Only if the host ignored flow control. Report it on the same link.
    reply(from, mp::OTA_ERROR, mp::OTA_ERR_WRITE);
  }
}

void service() {
  Cmd c;
  while (s_cmds && xQueueReceive(s_cmds, &c, 0) == pdTRUE) {
    if (s_restart_at) continue;  // already done, ignore anything else
    switch (c.data[0]) {
      case mp::CTRL_OTA_BEGIN: on_begin(c); break;
      case mp::CTRL_OTA_CHUNK: on_chunk(c); break;
      case mp::CTRL_OTA_END: on_end(c); break;
      case mp::CTRL_OTA_ABORT: on_abort(c); break;
      default: break;
    }
  }
  const uint32_t now = millis();
  if (s_active && now - s_last_chunk_ms > OTA_TIMEOUT_MS) fail(s_from, mp::OTA_ERR_TIMEOUT);
  if (s_restart_at && static_cast<int32_t>(now - s_restart_at) >= 0) ESP.restart();
}

bool active() { return s_active || s_restart_at != 0; }

}  // namespace ota
