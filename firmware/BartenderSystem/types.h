#pragma once
#include <stdint.h>

enum class Direction {
  Left,   // toward home / endstop
  Right   // away from home
};

struct Rgb {
  uint8_t r;
  uint8_t g;
  uint8_t b;
};
