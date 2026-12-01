/*
 * Bartender setup test 2: STEPPERS (small, slow moves)
 * Board: Arduino Mega 2560 + RAMPS 1.4
 * Serial Monitor: 115200, "Newline"
 *
 * For each RAMPS stepper socket (X, Y, Z, E0, E1), one at a time:
 *  - you send Enter (or K to skip)
 *  - that driver turns on, the motor moves TEST_STEPS full steps slowly
 *    with DIR HIGH, waits 1 s, moves back with DIR LOW, driver off
 *  - you tell it which part moved and which way the first move went
 * Then it prints a block to paste into the chat.
 *
 * Safety:
 *  - only one driver is on at a time, the rest stay off (EN HIGH)
 *  - every move stops at once if any endstop switch gets pressed
 *    (X D2, Y D15, dispenser 1 D3, dispenser 2 D14 from test 1)
 *  - send X during a move to stop it (driver off)
 *  - start with everything away from the ends of travel (mid-way)
 *  - taps and servos held off, LED pins D18/D19 not touched, D33 never used
 */

#include <Arduino.h>

#if !defined(__AVR_ATmega2560__)
#error "Select Tools > Board > Arduino Mega or Mega 2560"
#endif

// ---- settings ----
#define MICROSTEPS     16     // all 3 jumpers under each driver = 1/16
#define TEST_STEPS     100    // full steps each way (gantry: about 1/16 of travel)
#define STEP_DELAY_US  1000   // slow: about 1.6 s each way at 1/16

struct Socket {
  const char* name;
  uint8_t step, dir, en;
};
const Socket SOCKETS[] = {
  {"X",  54, 55, 38},
  {"Y",  60, 61, 56},
  {"Z",  46, 48, 62},
  {"E0", 26, 28, 24},
  {"E1", 36, 34, 30},
};
const int NSOCK = sizeof(SOCKETS) / sizeof(SOCKETS[0]);

// Switches found in test 1
struct Sw { uint8_t pin; const char* name; };
const Sw SWITCHES[] = { {2, "X"}, {15, "Y"}, {3, "Dispenser 1"}, {14, "Dispenser 2"} };
const int NSW = sizeof(SWITCHES) / sizeof(SWITCHES[0]);

const uint8_t HOLD_LOW[] = {16, 17, 23, 25, 27, 29, 31, 35, 37, 39, 41, 43, 45, 47,  // AUX-4 taps (never 33)
                            11, 6, 5, 4};                                            // servos

char moved[NSOCK][12];      // what kk said moved
char firstDir[NSOCK][24];   // which way DIR HIGH went
char result[NSOCK][40];     // move outcome

bool swPressed(int i) { return digitalRead(SWITCHES[i].pin) == LOW; }

void allOff() {
  for (const Socket& s : SOCKETS) digitalWrite(s.en, HIGH);
}

void flushInput() {
  delay(20);
  while (Serial.available()) Serial.read();
}

// Read one line (upper case, trimmed)
String readLine() {
  while (!Serial.available()) {}
  String l = Serial.readStringUntil('\n');
  l.trim();
  l.toUpperCase();
  flushInput();
  return l;
}

// Move n full steps with dir level. Returns "" if OK, else why it stopped.
const char* move(const Socket& s, bool dirLevel, long n) {
  bool before[NSW];
  for (int i = 0; i < NSW; i++) before[i] = swPressed(i);
  digitalWrite(s.dir, dirLevel);
  delayMicroseconds(10);
  const long micro = n * MICROSTEPS;
  for (long i = 0; i < micro; i++) {
    digitalWrite(s.step, HIGH);
    delayMicroseconds(5);
    digitalWrite(s.step, LOW);
    delayMicroseconds(STEP_DELAY_US);
    if ((i & 15) == 0) {
      for (int k = 0; k < NSW; k++) {
        if (!before[k] && swPressed(k)) {
          static char why[32];
          snprintf(why, sizeof(why), "hit %s switch", SWITCHES[k].name);
          return why;
        }
      }
      if (Serial.available() && toupper(Serial.peek()) == 'X') {
        flushInput();
        return "stopped with X";
      }
    }
  }
  return "";
}

void setup() {
  for (const Socket& s : SOCKETS) {
    pinMode(s.en, OUTPUT);   digitalWrite(s.en, HIGH);
    pinMode(s.step, OUTPUT); digitalWrite(s.step, LOW);
    pinMode(s.dir, OUTPUT);  digitalWrite(s.dir, LOW);
  }
  for (uint8_t p : HOLD_LOW) { pinMode(p, OUTPUT); digitalWrite(p, LOW); }
  for (const Sw& w : SWITCHES) pinMode(w.pin, INPUT_PULLUP);

  Serial.begin(115200);
  delay(300);
  Serial.println();
  Serial.println(F("=== Bartender setup test 2: STEPPERS ==="));
  Serial.print(F("Each socket moves "));
  Serial.print(TEST_STEPS);
  Serial.println(F(" full steps out and back, slowly. Any switch pressed = stop. Send X to stop."));
  Serial.println(F("Move the gantry and dispensers away from their switches / ends first."));
  Serial.print(F("Switches now:"));
  for (int i = 0; i < NSW; i++) {
    Serial.print(' ');
    Serial.print(SWITCHES[i].name);
    Serial.print('=');
    Serial.print(swPressed(i) ? F("PRESSED") : F("open"));
  }
  Serial.println();

  for (int k = 0; k < NSOCK; k++) {
    const Socket& s = SOCKETS[k];
    strcpy(moved[k], "-");
    strcpy(firstDir[k], "-");
    strcpy(result[k], "skipped");
    Serial.println();
    Serial.print(F("Socket "));
    Serial.print(s.name);
    Serial.println(F(": send Enter to move it (K = skip). Watch what moves."));
    String l = readLine();
    if (l == "K") {
      Serial.println(F("  skipped"));
      continue;
    }
    digitalWrite(s.en, LOW);   // this driver on
    delay(50);
    Serial.println(F("  move 1 (DIR HIGH)..."));
    const char* why = move(s, HIGH, TEST_STEPS);
    if (why[0] == 0) {
      delay(1000);
      Serial.println(F("  move 2 (DIR LOW, back)..."));
      why = move(s, LOW, TEST_STEPS);
    }
    allOff();
    if (why[0]) {
      snprintf(result[k], sizeof(result[k]), "STOPPED: %s", why);
      Serial.print(F("  "));
      Serial.println(result[k]);
    } else {
      strcpy(result[k], "ok, out and back");
      Serial.println(F("  done, driver off"));
    }

    Serial.println(F("  What moved?  X / Y / D1 / D2 / N (nothing) / B (buzzed but didn't turn)"));
    l = readLine();
    snprintf(moved[k], sizeof(moved[k]), "%s", l.c_str());
    Serial.print(F("  -> "));
    Serial.println(moved[k]);
    if (l != "N" && l != "B") {
      Serial.println(F("  Move 1 went: T = toward its switch, A = away from it, ? = can't tell"));
      l = readLine();
      strcpy(firstDir[k], l == "T" ? "toward switch" : l == "A" ? "away from switch" : "can't tell");
      Serial.print(F("  -> "));
      Serial.println(firstDir[k]);
    }
  }

  Serial.println();
  Serial.println(F("=== PASTE FROM HERE ==="));
  Serial.print(F("STEPPER TEST, microsteps "));
  Serial.print(MICROSTEPS);
  Serial.print(F(", "));
  Serial.print(TEST_STEPS);
  Serial.println(F(" full steps"));
  for (int k = 0; k < NSOCK; k++) {
    Serial.print(SOCKETS[k].name);
    Serial.print(F(": moved="));
    Serial.print(moved[k]);
    Serial.print(F(", DIR HIGH went "));
    Serial.print(firstDir[k]);
    Serial.print(F(", "));
    Serial.println(result[k]);
  }
  Serial.println(F("=== END ==="));
  Serial.println(F("All drivers off. Press reset to run again."));
}

void loop() {}
