/*
 * Bartender setup test 3: TAPS (which pin pair drives which tap, and which way)
 * Board: Arduino Mega 2560 + RAMPS 1.4
 * Serial Monitor: 115200, "Newline"
 *
 * Each tap motor sits on an H-bridge with two inputs (A and B).
 * For each pin pair below: A HIGH for RUN1_MS, pause, B HIGH for RUN2_MS.
 * One of those opens the tap and the other closes it. You then say which
 * tap moved and whether it went OPEN then CLOSE, or CLOSE then OPEN.
 * The final report prints the TAP_IN1 / TAP_IN2 lines for config.h.
 *
 * Run it dry. B runs a bit longer than A so a tap that opened first
 * always ends fully closed. If it closed first, it is left open: the
 * test then runs A again to close it.
 *
 * Safety: stepper drivers off, servos held off, only one tap pin HIGH at
 * a time. D33 is never used.
 */

#include <Arduino.h>

#if !defined(__AVR_ATmega2560__)
#error "Select Tools > Board > Arduino Mega or Mega 2560"
#endif

#define RUN1_MS   300    // A: full open time (TAP_OPEN_MS)
#define RUN2_MS   350    // B: full close time (TAP_CLOSE_MS)
#define PAUSE_MS  700    // between the two directions

// Already found: D1 T3 = 23/25, D2 T3 = 27/29, D2 T1 = 31/33.
// The H-bridges take consecutive pins (IN1-4 = 27, 29, 31, 33), so the
// remaining pairs are tried the same way. Edit if a pair is still mixed.
const uint8_t PAIRS[][2] = {
  {35, 37}, {39, 41}, {43, 45}, {47, 32},
};
const int NPAIR = sizeof(PAIRS) / sizeof(PAIRS[0]);

const uint8_t STEPPER_EN[] = {38, 56, 62, 24, 30};
const uint8_t SERVOS[]     = {11, 6, 5, 4};

char tapName[NPAIR][16];   // e.g. "D1 T2"
char order[NPAIR];         // 'O' = open first (A opens), 'C' = close first (B opens), '-' = none/unclear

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

void allLow() {
  for (int i = 0; i < NPAIR; i++) {
    digitalWrite(PAIRS[i][0], LOW);
    digitalWrite(PAIRS[i][1], LOW);
  }
}

void run(uint8_t pin, unsigned long ms) {
  allLow();
  digitalWrite(pin, HIGH);
  delay(ms);
  digitalWrite(pin, LOW);
}

void setup() {
  for (uint8_t p : STEPPER_EN) { pinMode(p, OUTPUT); digitalWrite(p, HIGH); }
  for (uint8_t p : SERVOS)     { pinMode(p, OUTPUT); digitalWrite(p, LOW); }
  for (int i = 0; i < NPAIR; i++) {
    pinMode(PAIRS[i][0], OUTPUT);
    pinMode(PAIRS[i][1], OUTPUT);
  }
  allLow();

  Serial.begin(115200);
  delay(300);
  Serial.println();
  Serial.println(F("=== Bartender setup test 3: TAPS (run it dry) ==="));
  Serial.println(F("Each pin pair: one way, pause, the other way. Then tell me what you saw."));
  Serial.println(F("Number each dispenser's taps 1-3 in the order it turns to them"));
  Serial.println(F("(tap 1 = nearest its switch)."));

  for (int i = 0; i < NPAIR; i++) {
    const uint8_t a = PAIRS[i][0], b = PAIRS[i][1];
    strcpy(tapName[i], "skipped");
    order[i] = '-';
    Serial.println();
    Serial.print(F("Pair "));
    Serial.print(i + 1);
    Serial.print(F(": D"));
    Serial.print(a);
    Serial.print(F(" / D"));
    Serial.print(b);
    Serial.println(F(" - send Enter to run it (K = skip)"));
    if (readLine() == "K") {
      Serial.println(F("  skipped"));
      continue;
    }
    String l;
    while (true) {
      Serial.println(F("  running: first way..."));
      run(a, RUN1_MS);
      delay(PAUSE_MS);
      Serial.println(F("  running: second way..."));
      run(b, RUN2_MS);
      Serial.println(F("  Which tap moved?  e.g. D1 T2   (N = nothing, R = run again)"));
      l = readLine();
      if (l != "R") break;
    }
    snprintf(tapName[i], sizeof(tapName[i]), "%s", l.length() ? l.c_str() : "?");
    if (l == "N") {
      strcpy(tapName[i], "nothing moved");
      continue;
    }
    Serial.println(F("  Order?  O = OPEN then CLOSE,  C = CLOSE then OPEN,  ? = not sure"));
    l = readLine();
    order[i] = (l == "O") ? 'O' : (l == "C") ? 'C' : '-';
    if (order[i] == 'C') {
      Serial.println(F("  tap was left open: closing it with the first pin"));
      delay(PAUSE_MS);
      run(a, RUN2_MS);
    }
    Serial.print(F("  -> "));
    Serial.print(tapName[i]);
    Serial.println(order[i] == 'O' ? F(", open then close") : order[i] == 'C' ? F(", close then open") : F(", order unclear"));
  }
  allLow();

  // ---------- report ----------
  Serial.println();
  Serial.println(F("=== PASTE FROM HERE ==="));
  Serial.println(F("TAP TEST (pair: first pin / second pin -> tap, order, open pin, close pin)"));
  for (int i = 0; i < NPAIR; i++) {
    const uint8_t a = PAIRS[i][0], b = PAIRS[i][1];
    Serial.print(F("D"));
    Serial.print(a);
    Serial.print(F("/D"));
    Serial.print(b);
    Serial.print(F(" -> "));
    Serial.print(tapName[i]);
    if (order[i] == 'O' || order[i] == 'C') {
      Serial.print(order[i] == 'O' ? F(", open first") : F(", close first"));
      Serial.print(F(", OPEN=D"));
      Serial.print(order[i] == 'O' ? a : b);
      Serial.print(F(" CLOSE=D"));
      Serial.print(order[i] == 'O' ? b : a);
    }
    Serial.println();
  }
  Serial.println(F("=== END ==="));
  Serial.println(F("All tap pins LOW. Press reset to run again."));
}

void loop() {}
