/*
 * Bartender setup test 3b: TAP PINS one at a time (for cross-wired taps)
 * Board: Arduino Mega 2560 + RAMPS 1.4
 * Serial Monitor: 115200, "Newline"
 *
 * Already known (test 3): D23 = D1 T3 open, D25 = D1 T3 close,
 *                          D27 = D2 T3 open, D29 = D2 T3 close.
 * This runs each remaining AUX-4 pin ALONE for RUN_MS and asks:
 *   1. which tap moved (e.g. D1 T1), N = nothing, R = run again
 *   2. O = it opened, C = it closed
 * The report then pairs them up: open pin + close pin for every tap,
 * ready for TAP_IN1 / TAP_IN2 in config.h.
 * At the end it closes every tap with the pins you called C.
 *
 * Run it dry. Stepper drivers off, servos off, one pin HIGH at a time,
 * D33 never used. D16/D17 (ESP bridge serial): skip with K if in use.
 */

#include <Arduino.h>

#if !defined(__AVR_ATmega2560__)
#error "Select Tools > Board > Arduino Mega or Mega 2560"
#endif

#define RUN_MS    350    // one direction, long enough for a full open/close
#define CLOSE_MS  350

const uint8_t PINS[] = {31, 35, 37, 39, 41, 43, 45, 47, 32, 16, 17};
const int NP = sizeof(PINS) / sizeof(PINS[0]);
const uint8_t KNOWN[] = {23, 25, 27, 29};   // held LOW too

const uint8_t STEPPER_EN[] = {38, 56, 62, 24, 30};
const uint8_t SERVOS[]     = {11, 6, 5, 4};

char tapOf[NP][12];   // "D1 T1", "" = nothing / skipped
char dirOf[NP];       // 'O', 'C', '-'

void flushInput() {
  delay(20);
  while (Serial.available()) Serial.read();
}

String readLine() {
  while (!Serial.available()) {}
  String l = Serial.readStringUntil('\n');
  l.trim();
  l.toUpperCase();
  l.replace("  ", " ");
  flushInput();
  return l;
}

void allLow() {
  for (uint8_t p : PINS)  digitalWrite(p, LOW);
  for (uint8_t p : KNOWN) digitalWrite(p, LOW);
}

void run(uint8_t pin, unsigned long ms) {
  allLow();
  digitalWrite(pin, HIGH);
  delay(ms);
  digitalWrite(pin, LOW);
}

// "D1T2", "d1 t2", "D1 T2" -> "D1 T2"
void normTap(const String& in, char* out, size_t n) {
  String s = in;
  s.replace(" ", "");
  if (s.length() == 4 && s[0] == 'D' && s[2] == 'T') {
    snprintf(out, n, "D%c T%c", s[1], s[3]);
  } else {
    snprintf(out, n, "%s", in.c_str());
  }
}

void setup() {
  for (uint8_t p : STEPPER_EN) { pinMode(p, OUTPUT); digitalWrite(p, HIGH); }
  for (uint8_t p : SERVOS)     { pinMode(p, OUTPUT); digitalWrite(p, LOW); }
  for (uint8_t p : PINS)       { pinMode(p, OUTPUT); }
  for (uint8_t p : KNOWN)      { pinMode(p, OUTPUT); }
  allLow();

  Serial.begin(115200);
  delay(300);
  Serial.println();
  Serial.println(F("=== Bartender setup test 3b: TAP PINS one at a time (run it dry) ==="));
  Serial.println(F("Each pin runs ALONE. Answer which tap (D1 T1 .. D2 T3), then O (opened) or C (closed)."));
  Serial.println(F("Tap 1 = nearest that dispenser's switch. Already known: D1 T3 = 23/25, D2 T3 = 27/29."));

  for (int i = 0; i < NP; i++) {
    tapOf[i][0] = 0;
    dirOf[i] = '-';
    Serial.println();
    Serial.print(F("Pin D"));
    Serial.print(PINS[i]);
    Serial.println(F(": send Enter to run it (K = skip)"));
    if (readLine() == "K") {
      Serial.println(F("  skipped"));
      continue;
    }
    String l;
    while (true) {
      Serial.println(F("  running..."));
      run(PINS[i], RUN_MS);
      Serial.println(F("  Which tap moved?  e.g. D1 T1   (N = nothing, R = run again)"));
      l = readLine();
      if (l != "R") break;
    }
    if (l == "N" || l.length() == 0) {
      Serial.println(F("  -> nothing"));
      continue;
    }
    normTap(l, tapOf[i], sizeof(tapOf[i]));
    Serial.println(F("  Did it  O = open  or  C = close ?"));
    l = readLine();
    dirOf[i] = (l == "O") ? 'O' : (l == "C") ? 'C' : '-';
    Serial.print(F("  -> D"));
    Serial.print(PINS[i]);
    Serial.print(F(" = "));
    Serial.print(tapOf[i]);
    Serial.println(dirOf[i] == 'O' ? F(" open") : dirOf[i] == 'C' ? F(" close") : F(" (direction unclear)"));
  }

  Serial.println();
  Serial.println(F("Close all: send Enter to close every tap with its C pin (K = skip)"));
  if (readLine() != "K") {
    for (int i = 0; i < NP; i++) {
      if (dirOf[i] == 'C') {
        Serial.print(F("  closing "));
        Serial.print(tapOf[i]);
        Serial.print(F(" with D"));
        Serial.println(PINS[i]);
        run(PINS[i], CLOSE_MS);
        delay(500);
      }
    }
  }
  allLow();

  // ---------- report ----------
  Serial.println();
  Serial.println(F("=== PASTE FROM HERE ==="));
  Serial.println(F("TAP PIN TEST"));
  for (int i = 0; i < NP; i++) {
    Serial.print('D');
    Serial.print(PINS[i]);
    Serial.print(F(": "));
    if (tapOf[i][0] == 0) {
      Serial.println(F("nothing / skipped"));
    } else {
      Serial.print(tapOf[i]);
      Serial.println(dirOf[i] == 'O' ? F(" open") : dirOf[i] == 'C' ? F(" close") : F(" ?"));
    }
  }
  Serial.println(F("Per tap (OPEN pin / CLOSE pin):"));
  const char* const TAPS[] = {"D1 T1", "D1 T2", "D1 T3", "D2 T1", "D2 T2", "D2 T3"};
  for (const char* t : TAPS) {
    int o = -1, c = -1;
    for (int i = 0; i < NP; i++) {
      if (strcmp(tapOf[i], t) == 0) {
        if (dirOf[i] == 'O') o = PINS[i];
        if (dirOf[i] == 'C') c = PINS[i];
      }
    }
    if (strcmp(t, "D1 T3") == 0) { o = 23; c = 25; }
    if (strcmp(t, "D2 T3") == 0) { o = 27; c = 29; }
    Serial.print(F("  "));
    Serial.print(t);
    Serial.print(F(": OPEN="));
    if (o >= 0) { Serial.print('D'); Serial.print(o); } else Serial.print('?');
    Serial.print(F(" CLOSE="));
    if (c >= 0) { Serial.print('D'); Serial.print(c); } else Serial.print('?');
    Serial.println();
  }
  Serial.println(F("=== END ==="));
  Serial.println(F("All tap pins LOW. Press reset to run again."));
}

void loop() {}
