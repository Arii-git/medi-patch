#include "settings.h"

#include <Preferences.h>

#include <atomic>

#include "config.h"

namespace settings {
namespace {

constexpr const char* kNamespace = "mp";
constexpr const char* kKeyAutoOff = "autooff";
constexpr const char* kKeyHr = "hr";

// Read from several tasks, written from the control path: atomics, and each
// NVS access opens its own Preferences handle.
std::atomic<uint8_t> s_auto_off{AUTO_OFF_DEFAULT_MIN};
std::atomic<bool> s_hr{false};

bool allowed(uint8_t m) { return m == 0 || m == 5 || m == 10 || m == 30; }

}  // namespace

void begin() {
  Preferences p;
  // Read-only open fails on a fresh chip (namespace not created yet): defaults.
  if (!p.begin(kNamespace, true)) return;
  const uint8_t m = p.getUChar(kKeyAutoOff, AUTO_OFF_DEFAULT_MIN);
  s_auto_off = allowed(m) ? m : AUTO_OFF_DEFAULT_MIN;
  s_hr = p.getBool(kKeyHr, false);
  p.end();
}

uint8_t auto_off_min() { return s_auto_off; }
bool hr_onboard() { return s_hr; }

bool set_auto_off_min(uint8_t minutes) {
  if (!allowed(minutes)) return false;
  if (s_auto_off.exchange(minutes) == minutes) return true;  // no flash write
  Preferences p;
  if (p.begin(kNamespace, false)) {
    p.putUChar(kKeyAutoOff, minutes);
    p.end();
  }
  return true;
}

void set_hr_onboard(bool on) {
  if (s_hr.exchange(on) == on) return;
  Preferences p;
  if (p.begin(kNamespace, false)) {
    p.putBool(kKeyHr, on);
    p.end();
  }
}

}  // namespace settings
