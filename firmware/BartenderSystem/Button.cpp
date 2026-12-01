#include "config.h"
#include "Button.h"

static bool stable = false;          // debounced: true = down
static bool lastRead = false;
static unsigned long changedAt = 0;
static unsigned long downAt = 0;
static unsigned long lastReleaseAt = 0;
static bool pressLatched = false;
static bool longLatched = false;
static bool longThisPress = false;   // this press already became long
static int presses = 0;

void buttonInit() {
  if (BUTTON_ENABLED) {
    pinMode(BUTTON_PIN, INPUT_PULLUP);
  }
}

void buttonUpdate() {
  if (!BUTTON_ENABLED) {
    return;
  }
  const unsigned long now = millis();
  const bool down = digitalRead(BUTTON_PIN) == LOW;
  if (down != lastRead) {
    lastRead = down;
    changedAt = now;
  }
  if (down != stable && now - changedAt >= BUTTON_DEBOUNCE_MS) {
    stable = down;
    if (stable) {                    // new press
      downAt = now;
      longThisPress = false;
      pressLatched = true;
      if (presses < BUTTON_MAX_PRESSES) presses++;
    } else {                         // released
      lastReleaseAt = now;
      if (longThisPress) presses = 0;   // a long press is not a count
    }
  }
  if (stable && !longThisPress && now - downAt >= BUTTON_LONG_MS) {
    longThisPress = true;
    longLatched = true;
  }
}

bool buttonIsDown() {
  return stable;
}

bool buttonTakePress() {
  const bool p = pressLatched;
  pressLatched = false;
  return p;
}

bool buttonLongPress() {
  return longLatched;
}

int buttonTakeCount() {
  if (presses == 0 || stable || millis() - lastReleaseAt < BUTTON_GAP_MS) {
    return 0;
  }
  const int n = presses;
  presses = 0;
  pressLatched = false;
  return n;
}

void buttonClear() {
  pressLatched = false;
  longLatched = false;
  presses = 0;
}

void buttonDelay(unsigned long ms) {
  const unsigned long t0 = millis();
  while (millis() - t0 < ms) {
    buttonUpdate();
  }
}

bool buttonHold(unsigned long ms) {
  const unsigned long t0 = millis();
  while (millis() - t0 < ms) {
    buttonUpdate();
    if (pressLatched || longLatched) {
      return true;
    }
  }
  return false;
}

bool buttonWaitRelease() {
  while (stable && !longLatched) {
    buttonUpdate();
  }
  return longLatched;
}
