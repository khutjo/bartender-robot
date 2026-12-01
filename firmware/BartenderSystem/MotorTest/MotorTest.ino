/*
 * Bartender system – single motor test
 * Board: ESP32C3 Dev Module
 * Serial Monitor: 115200, "Newline"
 *
 * Standalone, no libraries. Pins are copied from ../config.h – keep in sync.
 * Moves one motor at a time at constant speed so wiring, direction,
 * microstep jumpers and endstops can be checked one by one.
 *
 * Commands:
 *   M n        select motor: 1 = X, 2 = Y, 3 = dispenser
 *   F n        n full steps forward  (away from the endstop)
 *   B n        n full steps backward (toward the endstop, stops on the switch)
 *   V n        speed in full steps/s
 *   SEEK       move backward slowly until the switch is pressed
 *   ON / OFF   drivers on / off (shared EN pin)
 *   E          read all endstops once
 *   W          watch endstops for 15 s (press them by hand)
 *   ?          help
 * Any key stops a move.
 */

// ---------- Pins (same as ../config.h) ----------
#define MOTORS_EN_PIN   20      // all three drivers, active LOW

struct Motor {
  const char* name;
  uint8_t stepPin;
  uint8_t dirPin;
  uint8_t endstopPin;
  bool    dirInvert;    // same as X/Y/D_DIR_INVERT
  int     microsteps;   // same as XY_MICROSTEPS / D_MICROSTEPS
};

static Motor motors[] = {
  { "M1 (X)",         5, 6,  4, false, 8 },
  { "M2 (Y)",         7, 21, 1, false, 8 },
  { "M3 (dispenser)", 8, 10, 0, false, 1 },
};
constexpr int MOTOR_COUNT = sizeof(motors) / sizeof(motors[0]);

#define ENDSTOP_PRESSED_LEVEL  LOW
#define DEFAULT_SPEED          150.0f  // full steps/s – slow, safe first test
#define SEEK_SPEED             100.0f
#define SEEK_MAX_STEPS         20000

static int   current = 0;
static float speed   = DEFAULT_SPEED;
static bool  enabled = false;

static bool endstopPressed(const Motor& m) {
  return digitalRead(m.endstopPin) == ENDSTOP_PRESSED_LEVEL;
}

static const char* switchText(const Motor& m) {
  return endstopPressed(m) ? "PRESSED" : "open";
}

static void driversEnable(bool on) {
  digitalWrite(MOTORS_EN_PIN, on ? LOW : HIGH);
  enabled = on;
}

static void flushSerial() {
  while (Serial.available()) {
    Serial.read();
  }
}

// Move n full steps at constant speed. forward = away from the endstop.
// Backward moves stop when the switch is pressed. Returns microsteps taken.
static long moveSteps(Motor& m, long steps, bool forward, float fullSpeed) {
  if (!enabled) {
    driversEnable(true);
    Serial.println("Drivers on");
    delay(10);
  }
  // DIR LOW = toward the endstop (negative), like AccelStepper in the main sketch
  bool level = forward ? HIGH : LOW;
  digitalWrite(m.dirPin, m.dirInvert ? !level : level);
  delayMicroseconds(5);

  const long micro = steps * m.microsteps;
  const unsigned long interval = (unsigned long)(1000000.0f / (fullSpeed * m.microsteps));
  unsigned long next = micros();
  unsigned long lastYield = millis();

  flushSerial();
  long done = 0;
  for (; done < micro; done++) {
    if (!forward && endstopPressed(m)) {
      Serial.printf("  switch pressed after %ld steps\n", done / m.microsteps);
      break;
    }
    if (Serial.available()) {
      flushSerial();
      Serial.println("  stopped by user");
      break;
    }
    while ((long)(next - micros()) > 0) {
    }
    digitalWrite(m.stepPin, HIGH);
    delayMicroseconds(5);
    digitalWrite(m.stepPin, LOW);
    next += interval;

    // Single core: give the idle task a moment so the watchdog doesn't fire
    if (millis() - lastYield >= 500) {
      delay(1);
      lastYield = millis();
      next = micros();
    }
  }
  return done;
}

void printHelp() {
  Serial.println();
  Serial.println("=== Motor test ===");
  Serial.println("M n      select motor 1 = X, 2 = Y, 3 = dispenser");
  Serial.println("F n      n full steps forward (away from the endstop)");
  Serial.println("B n      n full steps backward (stops on the switch)");
  Serial.println("V n      speed, full steps/s");
  Serial.println("SEEK     move backward slowly until the switch is pressed");
  Serial.println("ON/OFF   drivers on / off");
  Serial.println("E        read endstops");
  Serial.println("W        watch endstops 15 s (press them by hand)");
  Serial.println("?        help");
  Serial.println("Any key stops a move.");
}

void printStatus() {
  const Motor& m = motors[current];
  Serial.printf("Motor %s  step=%d dir=%d endstop=%d  1/%d  speed=%.0f  drivers=%s  switch=%s\n",
                m.name, m.stepPin, m.dirPin, m.endstopPin, m.microsteps, speed,
                enabled ? "on" : "off", switchText(m));
}

static void readEndstops() {
  for (int i = 0; i < MOTOR_COUNT; i++) {
    Serial.printf("  %s: %s\n", motors[i].name, switchText(motors[i]));
  }
}

static void watchEndstops(unsigned long ms) {
  Serial.printf("Watching switches for %lu s - press them by hand. Any key stops.\n", ms / 1000);
  readEndstops();
  bool last[MOTOR_COUNT];
  for (int i = 0; i < MOTOR_COUNT; i++) {
    last[i] = endstopPressed(motors[i]);
  }
  flushSerial();
  unsigned long start = millis();
  while (millis() - start < ms && !Serial.available()) {
    for (int i = 0; i < MOTOR_COUNT; i++) {
      bool p = endstopPressed(motors[i]);
      if (p != last[i]) {
        Serial.printf("  %6lu ms  %s: %s\n", millis() - start, motors[i].name, p ? "PRESSED" : "open");
        last[i] = p;
      }
    }
    delay(1);
  }
  flushSerial();
  Serial.println("Done");
}

void handleCommand(String cmd) {
  cmd.trim();
  cmd.toUpperCase();
  Motor& m = motors[current];
  long n = 0;

  if (cmd.startsWith("M ")) {
    n = cmd.substring(2).toInt();
    if (n < 1 || n > MOTOR_COUNT) {
      Serial.printf("Motor must be 1..%d\n", MOTOR_COUNT);
      return;
    }
    current = n - 1;
  } else if (cmd.startsWith("F ") || cmd.startsWith("B ")) {
    n = cmd.substring(2).toInt();
    if (n <= 0) {
      Serial.println("Usage: F n / B n  (n > 0)");
      return;
    }
    const bool forward = cmd[0] == 'F';
    Serial.printf("%s %s %ld steps at %.0f steps/s\n", m.name,
                  forward ? "forward" : "backward", n, speed);
    unsigned long t = millis();
    long done = moveSteps(m, n, forward, speed);
    Serial.printf("  moved %ld of %ld steps in %lu ms\n", done / m.microsteps, n, millis() - t);
  } else if (cmd.startsWith("V ")) {
    float v = cmd.substring(2).toFloat();
    if (v < 1 || v > 2000) {
      Serial.println("Speed must be 1..2000 full steps/s");
      return;
    }
    speed = v;
  } else if (cmd == "SEEK") {
    Serial.printf("%s seeking the switch at %.0f steps/s...\n", m.name, SEEK_SPEED);
    long done = moveSteps(m, SEEK_MAX_STEPS, false, SEEK_SPEED);
    if (!endstopPressed(m)) {
      Serial.printf("  no switch after %ld steps. Wrong direction (dirInvert) or wiring?\n",
                    done / m.microsteps);
    }
  } else if (cmd == "ON") {
    driversEnable(true);
  } else if (cmd == "OFF") {
    driversEnable(false);
  } else if (cmd == "E") {
    readEndstops();
  } else if (cmd == "W") {
    watchEndstops(15000);
  } else {
    printHelp();
    return;
  }
  printStatus();
}

void setup() {
  pinMode(MOTORS_EN_PIN, OUTPUT);
  digitalWrite(MOTORS_EN_PIN, HIGH);  // drivers off first
  for (int i = 0; i < MOTOR_COUNT; i++) {
    pinMode(motors[i].stepPin, OUTPUT);
    digitalWrite(motors[i].stepPin, LOW);
    pinMode(motors[i].dirPin, OUTPUT);
    pinMode(motors[i].endstopPin, INPUT_PULLUP);
  }

  Serial.begin(115200);
  // Wait up to 5 s for the Serial Monitor to connect so the help isn't missed
  unsigned long start = millis();
  while (!Serial && millis() - start < 5000) {
    delay(10);
  }

  printHelp();
  printStatus();
}

void loop() {
  if (Serial.available()) {
    String line = Serial.readStringUntil('\n');
    if (line.length() > 0) {
      Serial.print("> ");
      Serial.println(line);
      handleCommand(line);
    }
  }
}
