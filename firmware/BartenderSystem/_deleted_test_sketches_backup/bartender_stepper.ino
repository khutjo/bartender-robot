// =====================================================================
//  Bartender – RAMPS 1.4 + Mega motion test, NO LIBRARY
//  Same stepping as the spin test that works, plus homing and moves.
//
//  On boot (after 3 s): home Z, X, Y -> Z to positions 1,2,3 -> XY square.
//  Serial 115200 commands:
//    A = run all   H = home all   Z = dispenser   Q = square
//    E = show endstops   O = motors off   X = stop (during a move)
//  Endstops on the MIN headers: switch between S and - (GND).
// =====================================================================
const int MICROSTEPS = 16;   // all 3 jumpers fitted

struct Axis {
  const char* name;
  int stepPin, dirPin, enPin, endstopPin;
  bool homeDir;        // DIR level that moves TOWARD the endstop (flip if it runs away)
  int cruiseUs;        // delay between microsteps when cruising (smaller = faster)
  long maxFull;        // travel in full steps
  long pos;            // current position in microsteps
  bool homed;
};

Axis X = {"X", 54, 55, 38, 3,  LOW, 300, 1600, 0, false};
Axis Y = {"Y", 60, 61, 56, 14, LOW, 300, 1650, 0, false};
Axis Z = {"Z", 46, 48, 62, 18, LOW, 400, 4000, 0, false};

const long Z_POSITIONS[] = {50, 570, 1110};                 // full steps from home
const long SQUARE[][2] = {{200, 225}, {1400, 225}, {1400, 1425}, {200, 1425}, {200, 225}};

const int  HOME_FAST_US  = 600;    // homing speeds (delay per microstep)
const int  HOME_SLOW_US  = 1500;
const int  BACKOFF_FULL  = 40;
const int  OFFSET_FULL   = 5;
const long HOME_MAX_FULL = 5000;
const int  RAMP_STEPS    = 400;    // microsteps to speed up / slow down
const int  START_US      = 1500;   // delay at the start of a ramp

bool stopped = false;

// ---------------------------------------------------------------------
bool pressed(Axis& a) { return digitalRead(a.endstopPin) == LOW; }

void allMotors(bool on) {
  digitalWrite(X.enPin, on ? LOW : HIGH);
  digitalWrite(Y.enPin, on ? LOW : HIGH);
  digitalWrite(Z.enPin, on ? LOW : HIGH);
  if (!on) X.homed = Y.homed = Z.homed = false;
}

bool checkStop() {
  while (Serial.available()) {
    if (toupper(Serial.read()) == 'X') {
      allMotors(false); stopped = true;
      Serial.println(F("\n*** STOP: motors off. Send H to home again. ***"));
    }
  }
  return stopped;
}

void pulse(Axis& a, int us) {
  digitalWrite(a.stepPin, HIGH);
  delayMicroseconds(5);
  digitalWrite(a.stepPin, LOW);
  delayMicroseconds(us);
}

// Move n microsteps toward (dirTowardHome) or away from home, with a simple ramp.
bool stepN(Axis& a, long n, bool towardHome, int cruiseUs) {
  digitalWrite(a.dirPin, towardHome ? a.homeDir : !a.homeDir);
  delayMicroseconds(10);
  for (long i = 0; i < n; i++) {
    long edge = min(i, n - 1 - i);                 // distance from nearest end
    int us = cruiseUs;
    if (edge < RAMP_STEPS) us = START_US - (long)(START_US - cruiseUs) * edge / RAMP_STEPS;
    if (us < cruiseUs) us = cruiseUs;
    pulse(a, us);
    a.pos += towardHome ? -1 : 1;
    if ((i & 63) == 0 && checkStop()) return false;
  }
  return true;
}

bool moveTo(Axis& a, long full) {
  long target = full * MICROSTEPS, d = target - a.pos;
  if (d == 0) return true;
  return stepN(a, labs(d), d < 0, a.cruiseUs);
}

// Step toward the switch until it reads pressed 3 times in a row. Returns full steps, -1 if not found.
long seek(Axis& a, int us, long maxFull) {
  digitalWrite(a.dirPin, a.homeDir);
  delayMicroseconds(10);
  int hits = 0;
  for (long i = 0; i < maxFull * MICROSTEPS; i++) {
    if (pressed(a)) { if (++hits >= 3) return i / MICROSTEPS; } else hits = 0;
    pulse(a, us);
    if ((i & 63) == 0 && checkStop()) return -1;
  }
  return -1;
}

void report(const char* a, const char* b, long n) {
  Serial.print(F("  [")); Serial.print(a); Serial.print(F("] ")); Serial.print(b);
  if (n >= 0) { Serial.print(n); Serial.print(F(" steps")); }
  Serial.println();
}

bool home(Axis& a) {
  a.homed = false;
  Serial.print(F("Homing ")); Serial.print(a.name);
  Serial.println(pressed(a) ? F(" (switch PRESSED)") : F(" (switch open)"));
  if (pressed(a)) {
    report(a.name, "on the switch, backing off", -1);
    if (!stepN(a, BACKOFF_FULL * 2L * MICROSTEPS, false, HOME_FAST_US)) return false;
    if (pressed(a)) { report(a.name, "ERROR: switch still pressed after moving off. Check wiring (S and -) or homeDir", -1); return false; }
  }
  long fast = seek(a, HOME_FAST_US, HOME_MAX_FULL);
  if (fast < 0) { if (!stopped) report(a.name, "ERROR: switch not found. Wrong header, or flip homeDir", -1); return false; }
  report(a.name, "fast hit after ", fast);
  delay(100);
  if (!stepN(a, (long)BACKOFF_FULL * MICROSTEPS, false, HOME_FAST_US)) return false;
  delay(100);
  long slow = seek(a, HOME_SLOW_US, BACKOFF_FULL * 3);
  if (slow < 0) { if (!stopped) report(a.name, "ERROR: switch lost on slow approach", -1); return false; }
  delay(100);
  if (!stepN(a, (long)OFFSET_FULL * MICROSTEPS, false, HOME_SLOW_US)) return false;
  a.pos = 0; a.homed = true;
  report(a.name, "homed, slow hit after ", slow);
  return true;
}

bool homeAll() {
  stopped = false;
  allMotors(true);
  delay(50);
  return home(Z) && home(X) && home(Y);
}

bool dispenserTest() {
  if (!Z.homed) { Serial.println(F("Z not homed. Send H.")); return false; }
  for (int i = 0; i < 3; i++) {
    Serial.print(F("Z -> position ")); Serial.println(i + 1);
    if (!moveTo(Z, Z_POSITIONS[i])) return false;
    delay(1500);
  }
  return true;
}

bool squareTest() {
  if (!X.homed || !Y.homed) { Serial.println(F("X/Y not homed. Send H.")); return false; }
  for (int i = 0; i < 5; i++) {
    Serial.print(F("XY -> ")); Serial.print(SQUARE[i][0]); Serial.print(','); Serial.println(SQUARE[i][1]);
    if (!moveTo(X, SQUARE[i][0])) return false;
    if (!moveTo(Y, SQUARE[i][1])) return false;
    delay(500);
  }
  return true;
}

void printEndstops() {
  Serial.print(F("Endstops: X=")); Serial.print(pressed(X) ? F("PRESSED") : F("open"));
  Serial.print(F("  Y="));         Serial.print(pressed(Y) ? F("PRESSED") : F("open"));
  Serial.print(F("  Z="));         Serial.println(pressed(Z) ? F("PRESSED") : F("open"));
}

void runAll() {
  if (homeAll() && dispenserTest() && squareTest()) Serial.println(F("\nALL TESTS PASSED. Send A to repeat."));
  else if (!stopped) Serial.println(F("\nTEST FAILED, see above."));
}

void setup() {
  Serial.begin(115200);
  Axis* axes[] = {&X, &Y, &Z};
  for (Axis* a : axes) {
    pinMode(a->stepPin, OUTPUT); digitalWrite(a->stepPin, LOW);
    pinMode(a->dirPin, OUTPUT);
    pinMode(a->enPin, OUTPUT);   digitalWrite(a->enPin, HIGH);
    pinMode(a->endstopPin, INPUT_PULLUP);
  }
  delay(500);
  Serial.println(F("\n=== Bartender RAMPS motion test (no library) ==="));
  printEndstops();
  Serial.println(F("Starting in 3 s..."));
  delay(3000);
  while (Serial.available()) Serial.read();
  runAll();
}

void loop() {
  if (!Serial.available()) return;
  char c = toupper(Serial.read());
  stopped = false;
  switch (c) {
    case 'A': runAll(); break;
    case 'H': Serial.println(homeAll() ? F("Homed all.") : F("Homing failed.")); break;
    case 'Z': allMotors(true); dispenserTest(); break;
    case 'Q': allMotors(true); squareTest(); break;
    case 'E': printEndstops(); break;
    case 'O': allMotors(false); Serial.println(F("Motors off.")); break;
    case '\n': case '\r': case ' ': break;
    default: Serial.println(F("A=all H=home Z=dispenser Q=square E=endstops O=off X=stop"));
  }
}
