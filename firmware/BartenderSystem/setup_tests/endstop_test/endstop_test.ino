/*
 * Bartender setup test 1: ENDSTOPS (read-only, nothing moves)
 * Board: Arduino Mega 2560 + RAMPS 1.4
 * Serial Monitor: 115200, "Newline"
 *
 * Finds out which RAMPS endstop pin each switch is wired to.
 *  1. Noise check: 5 s with nobody touching anything.
 *  2. For each switch (X, Y, dispenser 1, dispenser 2) it asks you to
 *     press Enter, then press and release that switch a few times.
 *     It records which pin changed.
 *  3. Prints a block between "=== PASTE FROM HERE ===" and "=== END ==="
 *     to copy into the chat.
 *
 * Safety: every endstop pin is only READ (input with pull-up).
 * All 5 stepper drivers are switched off (EN HIGH) so no motor holds or
 * moves. Tap H-bridge inputs and servo pins are held LOW (= off), the same
 * as the main firmware does at boot. D33 is never touched (on this machine
 * it is connected to D18).
 * D18 / D19 may now carry LED data: reading them is harmless.
 */

#include <Arduino.h>

#if !defined(__AVR_ATmega2560__)
#error "Select Tools > Board > Arduino Mega or Mega 2560"
#endif

// ---- endstop header pins on the RAMPS (S pin of each header) ----
struct Pin {
  uint8_t pin;
  const char* name;
};
const Pin ENDSTOPS[] = {
  {3,  "X-MIN"}, {2,  "X-MAX"},
  {14, "Y-MIN"}, {15, "Y-MAX"},
  {18, "Z-MIN"}, {19, "Z-MAX"},
};
const int N = sizeof(ENDSTOPS) / sizeof(ENDSTOPS[0]);

// Switch to GND with pull-up: LOW = pressed
#define PRESSED_LEVEL LOW

// ---- things to keep OFF while testing ----
const uint8_t STEPPER_EN[] = {38, 56, 62, 24, 30};   // X, Y, Z, E0, E1 (HIGH = off)
const uint8_t HOLD_LOW[]   = {16, 17, 23, 25, 27, 29, 31, 35, 37, 39, 41, 43, 45, 47,  // AUX-4 (taps), never 33
                              11, 6, 5, 4};                                            // servos
// The switches to look for, in order
const char* const SWITCHES[] = {"X (gantry)", "Y (gantry)", "Dispenser 1", "Dispenser 2"};
const int NS = sizeof(SWITCHES) / sizeof(SWITCHES[0]);

const unsigned long NOISE_MS  = 5000;
const unsigned long WINDOW_MS = 10000;   // time to press a switch
const unsigned long DEBOUNCE_MS = 5;     // ignore changes faster than this

bool    startPressed[N];
uint16_t noise[N];
int     foundPin[NS];          // index into ENDSTOPS, -1 = none, -2 = skipped
uint16_t foundChanges[NS];
char    otherPins[NS][40];     // other pins that also changed

bool isPressed(int i) {
  return digitalRead(ENDSTOPS[i].pin) == PRESSED_LEVEL;
}

void flushInput() {
  delay(20);
  while (Serial.available()) Serial.read();
}

// Wait for a line. Returns the first character (upper case), or '\n' for Enter
char waitLine() {
  while (!Serial.available()) {}
  char c = Serial.read();
  flushInput();
  return (c == '\r') ? '\n' : toupper(c);
}

void printStates(const __FlashStringHelper* label) {
  Serial.print(label);
  for (int i = 0; i < N; i++) {
    Serial.print(F(" D"));
    Serial.print(ENDSTOPS[i].pin);
    Serial.print('(');
    Serial.print(ENDSTOPS[i].name);
    Serial.print(F(")="));
    Serial.print(isPressed(i) ? F("PRESSED") : F("open"));
  }
  Serial.println();
}

// Count changes per pin for ms (any key ends early). Prints each change live.
void watch(unsigned long ms, uint16_t* changes, bool live) {
  bool last[N];
  unsigned long lastChange[N];
  for (int i = 0; i < N; i++) {
    last[i] = isPressed(i);
    lastChange[i] = 0;
    changes[i] = 0;
  }
  const unsigned long t0 = millis();
  while (millis() - t0 < ms && !Serial.available()) {
    for (int i = 0; i < N; i++) {
      bool p = isPressed(i);
      if (p != last[i] && millis() - lastChange[i] >= DEBOUNCE_MS) {
        last[i] = p;
        lastChange[i] = millis();
        changes[i]++;
        if (live) {
          Serial.print(F("    "));
          Serial.print(millis() - t0);
          Serial.print(F(" ms  D"));
          Serial.print(ENDSTOPS[i].pin);
          Serial.print(F(" ("));
          Serial.print(ENDSTOPS[i].name);
          Serial.print(F(") "));
          Serial.println(p ? F("PRESSED") : F("released"));
        }
      }
    }
  }
  flushInput();
}

void setup() {
  for (uint8_t p : STEPPER_EN) { pinMode(p, OUTPUT); digitalWrite(p, HIGH); }
  for (uint8_t p : HOLD_LOW)   { pinMode(p, OUTPUT); digitalWrite(p, LOW); }
  for (int i = 0; i < N; i++)  { pinMode(ENDSTOPS[i].pin, INPUT_PULLUP); }

  Serial.begin(115200);
  delay(300);
  Serial.println();
  Serial.println(F("=== Bartender setup test 1: ENDSTOPS (nothing moves) ==="));
  Serial.println(F("Steppers off, taps and servos off. Only the switch pins are read."));
  delay(200);
  printStates(F("Now:"));
  for (int i = 0; i < N; i++) startPressed[i] = isPressed(i);

  Serial.println();
  Serial.println(F("Step 1: noise check. Don't touch anything for 5 s..."));
  watch(NOISE_MS, noise, true);
  Serial.println(F("  done"));

  for (int s = 0; s < NS; s++) {
    Serial.println();
    Serial.print(F("Step "));
    Serial.print(s + 2);
    Serial.print(F(": "));
    Serial.print(SWITCHES[s]);
    Serial.println(F(" switch."));
    Serial.println(F("  Send Enter, then press and release that switch 3 times within 10 s."));
    Serial.println(F("  (send K then Enter to skip it)"));
    char c = waitLine();
    if (c == 'K') {
      foundPin[s] = -2;
      Serial.println(F("  skipped"));
      continue;
    }
    Serial.println(F("  GO - press it now"));
    uint16_t ch[N];
    watch(WINDOW_MS, ch, true);
    int best = -1;
    for (int i = 0; i < N; i++) {
      if (ch[i] > 0 && (best < 0 || ch[i] > ch[best])) best = i;
    }
    foundPin[s] = best;
    foundChanges[s] = best >= 0 ? ch[best] : 0;
    otherPins[s][0] = 0;
    for (int i = 0; i < N; i++) {
      if (i != best && ch[i] > 0) {
        char buf[12];
        snprintf(buf, sizeof(buf), " D%d:%u", ENDSTOPS[i].pin, ch[i]);
        if (strlen(otherPins[s]) + strlen(buf) < sizeof(otherPins[s])) strcat(otherPins[s], buf);
      }
    }
    if (best >= 0) {
      Serial.print(F("  -> D"));
      Serial.print(ENDSTOPS[best].pin);
      Serial.print(F(" ("));
      Serial.print(ENDSTOPS[best].name);
      Serial.println(F(")"));
    } else {
      Serial.println(F("  -> no pin changed"));
    }
  }

  // ---------- report ----------
  Serial.println();
  Serial.println(F("=== PASTE FROM HERE ==="));
  Serial.println(F("ENDSTOP TEST"));
  Serial.print(F("at start:"));
  for (int i = 0; i < N; i++) {
    Serial.print(F(" D"));
    Serial.print(ENDSTOPS[i].pin);
    Serial.print('=');
    Serial.print(startPressed[i] ? F("PRESSED") : F("open"));
  }
  Serial.println();
  Serial.print(F("noise (5 s untouched):"));
  for (int i = 0; i < N; i++) {
    Serial.print(F(" D"));
    Serial.print(ENDSTOPS[i].pin);
    Serial.print('=');
    Serial.print(noise[i]);
  }
  Serial.println();
  for (int s = 0; s < NS; s++) {
    Serial.print(SWITCHES[s]);
    Serial.print(F(": "));
    if (foundPin[s] == -2) {
      Serial.println(F("skipped"));
      continue;
    }
    if (foundPin[s] < 0) {
      Serial.println(F("NOT FOUND (no endstop pin changed)"));
      continue;
    }
    Serial.print('D');
    Serial.print(ENDSTOPS[foundPin[s]].pin);
    Serial.print(F(" ("));
    Serial.print(ENDSTOPS[foundPin[s]].name);
    Serial.print(F("), "));
    Serial.print(foundChanges[s]);
    Serial.print(F(" changes"));
    if (otherPins[s][0]) {
      Serial.print(F(", also changed:"));
      Serial.print(otherPins[s]);
    }
    Serial.println();
  }
  printStates(F("at end:"));
  Serial.println(F("=== END ==="));
  Serial.println();
  Serial.println(F("Live mode: every switch change is printed. Press reset to run the test again."));
}

void loop() {
  static uint16_t dummy[N];
  watch(60000UL, dummy, true);
}
