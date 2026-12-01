#pragma once
// printf-style Serial output for AVR (the Mega's Serial has no printf).
// The format string stays in flash: LOGF("x=%ld\n", x);
// No %f on AVR.
#include <Arduino.h>
#include <stdarg.h>

inline void logfP(const char* fmtP, ...) {
  char buf[160];
  va_list args;
  va_start(args, fmtP);
  vsnprintf_P(buf, sizeof(buf), fmtP, args);
  va_end(args);
  Serial.print(buf);
}

#define LOGF(fmt, ...) logfP(PSTR(fmt), ##__VA_ARGS__)
