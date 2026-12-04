// Medi Patch - optional human-readable debug text.
// The USB serial port carries binary frames, so text is off unless -DDEBUG_TEXT.
#pragma once
#include <Arduino.h>

#if defined(DEBUG_TEXT)
#define DLOG(fmt, ...) Serial.printf("[mp] " fmt "\r\n", ##__VA_ARGS__)
#else
#define DLOG(fmt, ...) do {} while (0)
#endif
