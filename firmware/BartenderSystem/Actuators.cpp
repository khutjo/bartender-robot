#include "config.h"   // first: stops with a clear message on the wrong board
#include <Servo.h>
#include "Actuators.h"
#include "log.h"
#include "Button.h"

static Servo servos[SERVO_COUNT];

// ---------- taps ----------

static void motorOff(int m) { digitalWrite(TAP_IN1[m], LOW);  digitalWrite(TAP_IN2[m], LOW); }
static void motorCW(int m)  { digitalWrite(TAP_IN2[m], LOW);  digitalWrite(TAP_IN1[m], HIGH); }
static void motorCCW(int m) { digitalWrite(TAP_IN1[m], LOW);  digitalWrite(TAP_IN2[m], HIGH); }

static bool validTap(int tap) {
    return tap >= 1 && tap <= TAP_COUNT;
}

void tapClose(int tap) {
    if (!validTap(tap)) {
        return;
    }
    int m = tap - 1;
    motorCCW(m);
    buttonDelay(TAP_CLOSE_MS);
    motorOff(m);
}

void tapsCloseAll() {
    Serial.println(F("Closing all taps"));
    for (int t = 1; t <= TAP_COUNT; t++) {
        LOGF("  tap %d closing\n", t);
        Serial.flush();   // fully sent before the motor starts
        tapClose(t);
        delay(TAP_STOP_MS);
    }
}

unsigned long tapPour(int tap, unsigned long holdMs, bool stopOnButton) {
    if (!validTap(tap)) {
        return 0;
    }
    int m = tap - 1;
    LOGF("Tap %d: open\n", tap);
    motorCW(m);
    buttonDelay(TAP_OPEN_MS);
    motorOff(m);
    const unsigned long t0 = millis();
    const unsigned long hold = max((unsigned long)TAP_STOP_MS, holdMs);
    if (stopOnButton) {
        buttonHold(hold);   // a press ends it now
    } else {
        buttonDelay(hold);
    }
    const unsigned long held = millis() - t0;
    LOGF("Tap %d: close\n", tap);
    tapClose(tap);
    buttonDelay(TAP_STOP_MS);
    return held;
}

void tapsOff() {
    for (int m = 0; m < TAP_COUNT; m++) {
        motorOff(m);
    }
}

// ---------- servos ----------

static bool validServo(int servo) {
    return servo >= 1 && servo <= SERVO_COUNT;
}

void servoDisable(int servo) {
    if (!validServo(servo)) {
        return;
    }
    int i = servo - 1;
    servos[i].detach();
    pinMode(SERVO_PINS[i], OUTPUT);
    digitalWrite(SERVO_PINS[i], LOW);   // no pulses = servo idle
}

void servosDisableAll() {
    for (int s = 1; s <= SERVO_COUNT; s++) {
        servoDisable(s);
    }
}

// Wait up to ms; any key ends it early (true)
static bool waitOrKey(unsigned long ms) {
    unsigned long t = millis();
    while (millis() - t < ms) {
        if (Serial.available()) {
            return true;
        }
    }
    return false;
}

void servoTest(int servo) {
    if (!validServo(servo)) {
        return;
    }
    int i = servo - 1;
    LOGF("Servo %d: forward\n", servo);
    servos[i].attach(SERVO_PINS[i]);
    servos[i].writeMicroseconds(SERVO_STOP_US[i] + SERVO_SPEED_US);
    if (waitOrKey(SERVO_RUN_MS)) { servoDisable(servo); return; }

    servos[i].writeMicroseconds(SERVO_STOP_US[i]);
    if (waitOrKey(SERVO_PAUSE_MS)) { servoDisable(servo); return; }

    LOGF("Servo %d: reverse\n", servo);
    servos[i].writeMicroseconds(SERVO_STOP_US[i] - SERVO_SPEED_US);
    if (waitOrKey(SERVO_RUN_MS)) { servoDisable(servo); return; }

    servoDisable(servo);
    LOGF("Servo %d: disabled\n", servo);
}

void servoRun(int servo, long ms, bool stopOnKey) {
    if (!validServo(servo) || ms == 0) {
        return;
    }
    int i = servo - 1;
    LOGF("Servo %d: %s %ld ms\n", servo, ms > 0 ? "forward" : "reverse", labs(ms));
    servos[i].attach(SERVO_PINS[i]);
    servos[i].writeMicroseconds(SERVO_STOP_US[i] + (ms > 0 ? SERVO_SPEED_US : -SERVO_SPEED_US));
    if (stopOnKey) {
        waitOrKey(labs(ms));
    } else {
        buttonDelay(labs(ms));
    }
    servoDisable(servo);
    LOGF("Servo %d: disabled\n", servo);
}

bool servoBurp(int servo, int count, unsigned long ms) {
    if (!validServo(servo) || count <= 0) {
        return true;
    }
    const int i = servo - 1;
    servos[i].attach(SERVO_PINS[i]);
    for (int k = 1; k <= count; k++) {
        LOGF("servo %d: burp %d/%d\n", servo, k, count);
        servos[i].writeMicroseconds(SERVO_STOP_US[i] + SERVO_SPEED_US);   // up
        delay(ms);
        servos[i].writeMicroseconds(SERVO_STOP_US[i]);
        delay(SERVO_BURP_PAUSE_MS);
        servos[i].writeMicroseconds(SERVO_STOP_US[i] - SERVO_SPEED_US);   // back down
        delay(ms + SERVO_BURP_BACK_EXTRA_MS);
        servos[i].writeMicroseconds(SERVO_STOP_US[i]);
        delay(SERVO_BURP_PAUSE_MS);
        if (Serial.available() && k < count) {
            servoDisable(servo);
            LOGF("servo %d: burp stopped by key after %d/%d\n", servo, k, count);
            return false;
        }
    }
    servoDisable(servo);
    return true;
}

// ---------- init ----------

void actuatorsInit() {
    for (int m = 0; m < TAP_COUNT; m++) {
        pinMode(TAP_IN1[m], OUTPUT);
        pinMode(TAP_IN2[m], OUTPUT);
        motorOff(m);
    }
    servosDisableAll();
}
