/*
 * Bartender setup test 4: RUN THROUGH ALL 6 TAPS (final check of the tap map)
 * Board: Arduino Mega 2560 + RAMPS 1.4
 * Serial Monitor: 115200, "Newline"
 *
 * Uses the tap map that is now in config.h:
 *   D1 T1 = 39/41   D1 T2 = 35/37   D1 T3 = 23/25
 *   D2 T1 = 31/33   D2 T2 = 17/16   D2 T3 = 27/29      (open pin / close pin)
 * For each tap, in that order: open (OPEN_MS), stay open HOLD_MS, close
 * (CLOSE_MS) - the same cycle the main firmware uses. You answer:
 *   Enter or Y = right tap, opened then closed
 *   W = a different tap moved      B = it closed first, then opened (pins swapped)
 *   N = nothing moved              R = run it again
 * Then it prints a block to paste.
 *
 * Send A at the start to run all 6 in a row without questions (no report).
 * Run it dry first. Stepper drivers off, servos off, one tap pin at a time.
 */

#include <Arduino.h>

#if !defined(__AVR_ATmega2560__)
#error "Select Tools > Board > Arduino Mega or Mega 2560"
#endif

#define OPEN_MS    300   // TAP_OPEN_MS
#define CLOSE_MS   350   // TAP_CLOSE_MS
#define STOP_MS    500   // TAP_STOP_MS: rest before reversing
#define HOLD_MS    1000  // time the tap stays open

const char* const NAMES[] = {"D1 T1", "D1 T2", "D1 T3", "D2 T1", "D2 T2", "D2 T3"};
const uint8_t OPEN_PIN[]  = { 39,      35,      23,      31,      17,      27 };
const uint8_t CLOSE_PIN[] = { 41,      37,      25,      33,      16,      29 };
const int NT = sizeof(OPEN_PIN) / sizeof(OPEN_PIN[0]);

const uint8_t STEPPER_EN[] = {38, 56, 62, 24, 30};
const uint8_t SERVOS[]     = {11, 6, 5, 4};

char result[NT][28];

void flushInput() {
  delay(20);
  while (Serial.available()) Serial.read();
}

String readLine() {
  while (!Serial.available()) {}
  String l = Serial.readStringUntil('\n');
  l.trim();
  l.toUpperCase();
  flushInput();
  return l;
}

void allOff() {
  for (int i = 0; i < NT; i++) {
    digitalWrite(OPEN_PIN[i], LOW);
    digitalWrite(CLOSE_PIN[i], LOW);
  }
}

void runPin(uint8_t pin, unsigned long ms) {
  allOff();
  digitalWrite(pin, HIGH);
  delay(ms);
  digitalWrite(pin, LOW);
}

void cycle(int t) {
  Serial.print(F("  "));
  Serial.print(NAMES[t]);
  Serial.print(F(": open (D"));
  Serial.print(OPEN_PIN[t]);
  Serial.println(F(")"));
  runPin(OPEN_PIN[t], OPEN_MS);
  delay(max((unsigned long)STOP_MS, (unsigned long)HOLD_MS));
  Serial.print(F("  "));
  Serial.print(NAMES[t]);
  Serial.print(F(": close (D"));
  Serial.print(CLOSE_PIN[t]);
  Serial.println(F(")"));
  runPin(CLOSE_PIN[t], CLOSE_MS);
  delay(STOP_MS);
}

void setup() {
  for (uint8_t p : STEPPER_EN) { pinMode(p, OUTPUT); digitalWrite(p, HIGH); }
  for (uint8_t p : SERVOS)     { pinMode(p, OUTPUT); digitalWrite(p, LOW); }
  for (int i = 0; i < NT; i++) {
    pinMode(OPEN_PIN[i], OUTPUT);
    pinMode(CLOSE_PIN[i], OUTPUT);
  }
  allOff();

  Serial.begin(115200);
  delay(300);
  Serial.println();
  Serial.println(F("=== Bartender setup test 4: RUN THROUGH ALL 6 TAPS ==="));
  Serial.println(F("Each tap: open, hold 1 s, close. Order D1 T1, T2, T3, then D2 T1, T2, T3."));
  Serial.println(F("Send Enter to start with questions, or A to just run all 6."));
  if (readLine() == "A") {
    for (int t = 0; t < NT; t++) cycle(t);
    allOff();
    Serial.println(F("All 6 done. Press reset to run again."));
    return;
  }

  for (int t = 0; t < NT; t++) {
    strcpy(result[t], "skipped");
    Serial.println();
    Serial.print(F("Next: "));
    Serial.print(NAMES[t]);
    Serial.println(F(" - send Enter to run (K = skip)"));
    if (readLine() == "K") {
      Serial.println(F("  skipped"));
      continue;
    }
    String l;
    while (true) {
      cycle(t);
      Serial.println(F("  OK?  Enter/Y = right tap, open then close | W = wrong tap | B = closed first | N = nothing | R = again"));
      l = readLine();
      if (l != "R") break;
    }
    if (l == "" || l == "Y") {
      strcpy(result[t], "OK");
    } else if (l == "W") {
      Serial.println(F("  Which tap moved instead? e.g. D2 T2"));
      String w = readLine();
      snprintf(result[t], sizeof(result[t]), "WRONG TAP: %s moved", w.c_str());
    } else if (l == "B") {
      strcpy(result[t], "PINS SWAPPED (closed first)");
      Serial.println(F("  left open: closing it with the other pin"));
      delay(STOP_MS);
      runPin(OPEN_PIN[t], CLOSE_MS);
    } else if (l == "N") {
      strcpy(result[t], "NOTHING MOVED");
    } else {
      snprintf(result[t], sizeof(result[t]), "%s", l.c_str());
    }
    Serial.print(F("  -> "));
    Serial.println(result[t]);
  }
  allOff();

  Serial.println();
  Serial.println(F("=== PASTE FROM HERE ==="));
  Serial.println(F("TAP RUN TEST (open pin / close pin)"));
  for (int t = 0; t < NT; t++) {
    Serial.print(NAMES[t]);
    Serial.print(F(" D"));
    Serial.print(OPEN_PIN[t]);
    Serial.print(F("/D"));
    Serial.print(CLOSE_PIN[t]);
    Serial.print(F(": "));
    Serial.println(result[t]);
  }
  Serial.println(F("=== END ==="));
}

void loop() {}
