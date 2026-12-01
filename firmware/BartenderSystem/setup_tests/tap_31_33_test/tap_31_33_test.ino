/*
 * Bartender setup test 3c: tap on D31 / D33 (H-bridge IN3 / IN4)
 * Board: Arduino Mega 2560 + RAMPS 1.4
 * Serial Monitor: 115200, "Newline"
 *
 * kk's wiring: H-bridge IN1 = D27, IN2 = D29, IN3 = D31, IN4 = D33.
 * D27/D29 = dispenser 2 tap 3 (works). D31/D33 should be the second motor.
 *
 * WARNING: on this machine D33 used to be connected to D18 (driving D33
 * LOW made D18 read LOW). D18 is now planned for an LED strip. If that link
 * is still there, D33 and D18 must never both be outputs. So this test:
 *  1. keeps D18 as an INPUT the whole time (never drives it)
 *  2. first checks if the D33-D18 link is still there and prints it
 *  3. then runs D31 for 350 ms, pause, D33 for 350 ms (Enter = run, R = again)
 *
 * Run it dry. Stepper drivers off, servos off, other tap pins LOW.
 */

#include <Arduino.h>

#if !defined(__AVR_ATmega2560__)
#error "Select Tools > Board > Arduino Mega or Mega 2560"
#endif

#define PIN_A     31
#define PIN_B     33
#define LINK_PIN  18
#define RUN_MS    350
#define PAUSE_MS  700

const uint8_t OTHER_TAPS[] = {23, 25, 27, 29, 35, 37, 39, 41, 43, 45, 47};
const uint8_t STEPPER_EN[] = {38, 56, 62, 24, 30};
const uint8_t SERVOS[]     = {11, 6, 5, 4};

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

void run(uint8_t pin) {
  digitalWrite(PIN_A, LOW);
  digitalWrite(PIN_B, LOW);
  digitalWrite(pin, HIGH);
  delay(RUN_MS);
  digitalWrite(pin, LOW);
}

void setup() {
  pinMode(LINK_PIN, INPUT_PULLUP);   // never an output in this test
  for (uint8_t p : STEPPER_EN) { pinMode(p, OUTPUT); digitalWrite(p, HIGH); }
  for (uint8_t p : SERVOS)     { pinMode(p, OUTPUT); digitalWrite(p, LOW); }
  for (uint8_t p : OTHER_TAPS) { pinMode(p, OUTPUT); digitalWrite(p, LOW); }
  pinMode(PIN_A, OUTPUT); digitalWrite(PIN_A, LOW);
  pinMode(PIN_B, OUTPUT); digitalWrite(PIN_B, LOW);

  Serial.begin(115200);
  delay(300);
  Serial.println();
  Serial.println(F("=== Bartender setup test 3c: tap on D31 / D33 (run it dry) ==="));

  // D33 is LOW now (motor off). With a pull-up on D18, D18 reads LOW only if linked.
  delay(10);
  const bool d18WhenLow = digitalRead(LINK_PIN);
  const bool linked = (d18WhenLow == LOW);
  Serial.print(F("D33-D18 link check: D33 LOW -> D18 reads "));
  Serial.print(d18WhenLow ? F("HIGH") : F("LOW"));
  Serial.println(linked ? F("  => LINK STILL THERE (D18 can't be the LED pin while D33 drives a tap)")
                        : F("  => no link, D18 is free"));

  String l;
  String result = "?";
  String order = "?";
  while (true) {
    Serial.println();
    Serial.println(F("Send Enter to run: D31 first, pause, then D33"));
    readLine();
    Serial.println(F("  D31..."));
    run(PIN_A);
    delay(PAUSE_MS);
    Serial.println(F("  D33..."));
    run(PIN_B);
    Serial.println(F("Which tap moved? e.g. D2 T1  (R = run again)"));
    l = readLine();
    if (l == "R") continue;
    result = l;
    Serial.println(F("Order?  O = open then close,  C = close then open,  1 = only D31 did something,"));
    Serial.println(F("        3 = only D33 did something,  N = it only moved one way, can't tell which pin"));
    order = readLine();
    break;
  }
  if (order == "C") {
    Serial.println(F("Tap left open: closing with D31"));
    delay(PAUSE_MS);
    run(PIN_A);
  }

  Serial.println();
  Serial.println(F("=== PASTE FROM HERE ==="));
  Serial.println(F("TAP TEST D31/D33"));
  Serial.print(F("D33-D18 link: "));
  Serial.println(linked ? F("STILL THERE") : F("none"));
  Serial.print(F("tap: "));
  Serial.println(result);
  Serial.print(F("order: "));
  if (order == "O")      Serial.println(F("open first -> OPEN=D31 CLOSE=D33"));
  else if (order == "C") Serial.println(F("close first -> OPEN=D33 CLOSE=D31"));
  else if (order == "1") Serial.println(F("only D31 moved it"));
  else if (order == "3") Serial.println(F("only D33 moved it"));
  else                   Serial.println(F("unclear / one way only"));
  Serial.println(F("=== END ==="));
}

void loop() {}
