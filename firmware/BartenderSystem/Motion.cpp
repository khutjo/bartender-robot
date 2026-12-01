// Stepper motion for the Mega + RAMPS 1.4, no library.
// Stepping, ramp and homing are the same as bartender_stepper.ino, which
// was confirmed working on the real machine. The only addition is that
// moveAll() runs the gantry (X+Y in a straight line) and the dispenser at
// the same time, each axis keeping its own tested step timing and ramp.
// Any number of dispensers (DISPENSER_UNITS in config.h), each its own axis.
#include "config.h"
#include "Motion.h"
#include "log.h"

struct Axis {
    const char* name;
    uint8_t stepPin, dirPin, enPin, endstopPin;
    uint8_t homeDir;    // DIR level that moves TOWARD the endstop
    int cruiseUs;       // delay between microsteps when cruising
    long maxSteps;      // full steps
    long pos;           // microsteps from home
    bool homed;
};

static Axis axisX = {"X", X_STEP_PIN, X_DIR_PIN, X_EN_PIN, X_ENDSTOP_PIN, X_HOME_DIR, X_CRUISE_US, X_MAX_STEPS, 0, false};
static Axis axisY = {"Y", Y_STEP_PIN, Y_DIR_PIN, Y_EN_PIN, Y_ENDSTOP_PIN, Y_HOME_DIR, Y_CRUISE_US, Y_MAX_STEPS, 0, false};

// Dispensers: one axis each, filled from the D_ arrays in config.h
static const char* const D_NAMES[] = {"D1", "D2", "D3", "D4"};
static_assert(DISPENSER_UNITS >= 1 && DISPENSER_UNITS <= 4, "DISPENSER_UNITS must be 1..4");
static Axis axisD[DISPENSER_UNITS];

// X, Y, then the dispensers
constexpr int AXIS_COUNT = 2 + DISPENSER_UNITS;
static Axis* axes[AXIS_COUNT];

static void setupAxes() {
    axes[0] = &axisX;
    axes[1] = &axisY;
    for (int u = 0; u < DISPENSER_UNITS; u++) {
        axisD[u] = {D_NAMES[u], D_STEP_PIN[u], D_DIR_PIN[u], D_EN_PIN[u], D_ENDSTOP_PIN[u],
                    D_HOME_DIR[u], D_CRUISE_US[u], D_MAX_STEPS[u], 0, false};
        axes[2 + u] = &axisD[u];
    }
}

static bool stopped = false;

// ---------- helpers ----------

static bool pressed(const Axis& a) {
    return digitalRead(a.endstopPin) == ENDSTOP_PRESSED_LEVEL;
}

static const char* switchText(const Axis& a) {
    return pressed(a) ? "PRESSED" : "open";
}

static long position(const Axis& a) {
    return a.pos / MICROSTEPS;
}

static void allHomedFalse() {
    for (Axis* a : axes) {
        a->homed = false;
    }
}

// STOP_CHAR sent over serial = stop now, motors off. Other input is left
// alone so a chain can still be stopped by "any key" after the move.
static bool checkStop() {
    while (Serial.available()) {
        int c = Serial.peek();
        if (toupper(c) != STOP_CHAR) {
            break;
        }
        Serial.read();
        motorsEnable(false);
        stopped = true;
        Serial.println(F("\n*** STOP: motors off. Send H to home again. ***"));
    }
    return stopped;
}

// ---------------------------------------------------------------------
//  Stepping + homing: copied step for step from bartender_stepper.ino
//  (the tested sketch). One axis at a time, nothing else runs between
//  pulses: no LEDs, no serial parsing except the STOP check every 64
//  microsteps, exactly like the sketch.
// ---------------------------------------------------------------------

static void setDir(const Axis& a, bool towardHome) {
    digitalWrite(a.dirPin, towardHome ? a.homeDir : !a.homeDir);
}

// Sketch: pulse(a, us) = STEP high 5 us, low, then wait us
static void pulse(const Axis& a, int us) {
    digitalWrite(a.stepPin, HIGH);
    delayMicroseconds(STEP_PULSE_US);
    digitalWrite(a.stepPin, LOW);
    delayMicroseconds(us);
}

// STEP high 5 us, low, no wait (moveAll schedules the wait itself)
static void pulseOnly(const Axis& a) {
    digitalWrite(a.stepPin, HIGH);
    delayMicroseconds(STEP_PULSE_US);
    digitalWrite(a.stepPin, LOW);
}

// Delay for step i of n: ramps from START_US to cruiseUs over RAMP_STEPS
// at both ends of the move (sketch formula).
static int rampUs(long i, long n, int cruiseUs) {
    long edge = min(i, n - 1 - i);   // distance from nearest end
    int us = cruiseUs;
    if (edge < RAMP_STEPS) {
        us = START_US - (long)(START_US - cruiseUs) * edge / RAMP_STEPS;
    }
    if (us < cruiseUs) {
        us = cruiseUs;
    }
    return us;
}

// Sketch stepN: move n microsteps toward or away from home, with the ramp.
// DIR is set once, then 10 us, then the steps.
static bool stepN(Axis& a, long n, bool towardHome, int cruiseUs) {
    setDir(a, towardHome);
    delayMicroseconds(DIR_SETUP_US);
    for (long i = 0; i < n; i++) {
        int us = rampUs(i, n, cruiseUs);
        pulse(a, us);
        a.pos += towardHome ? -1 : 1;
        if ((i & 63) == 0 && checkStop()) {
            return false;
        }
    }
    return true;
}

// Sketch seek: step toward the switch until it reads pressed
// ENDSTOP_HITS (3) times in a row. Returns full steps, -1 if not found.
static long seek(Axis& a, int us, long maxFull) {
    setDir(a, true);
    delayMicroseconds(DIR_SETUP_US);
    int hits = 0;
    for (long i = 0; i < maxFull * MICROSTEPS; i++) {
        if (pressed(a)) {
            if (++hits >= ENDSTOP_HITS) {
                return i / MICROSTEPS;
            }
        } else {
            hits = 0;
        }
        pulse(a, us);
        if ((i & 63) == 0 && checkStop()) {
            return -1;
        }
    }
    return -1;
}

static void report(const char* a, const __FlashStringHelper* b, long n) {
    Serial.print(F("  ["));
    Serial.print(a);
    Serial.print(F("] "));
    Serial.print(b);
    if (n >= 0) {
        Serial.print(n);
        Serial.print(F(" steps"));
    }
    Serial.println();
}

// Sketch home()
static bool homeAxis(Axis& a) {
    a.homed = false;
    Serial.print(F("Homing "));
    Serial.print(a.name);
    Serial.println(pressed(a) ? F(" (switch PRESSED)") : F(" (switch open)"));
    if (pressed(a)) {
        report(a.name, F("on the switch, backing off"), -1);
        if (!stepN(a, HOME_BACKOFF * 2L * MICROSTEPS, false, HOME_FAST_US)) return false;
        if (pressed(a)) {
            report(a.name, F("ERROR: switch still pressed after moving off. Check wiring (S and -) or HOME_DIR"), -1);
            return false;
        }
    }
    long fast = seek(a, HOME_FAST_US, HOME_MAX_STEPS);
    if (fast < 0) {
        if (!stopped) report(a.name, F("ERROR: switch not found. Wrong header, or flip HOME_DIR"), -1);
        return false;
    }
    report(a.name, F("fast hit after "), fast);
    delay(100);
    if (!stepN(a, (long)HOME_BACKOFF * MICROSTEPS, false, HOME_FAST_US)) return false;
    delay(100);
    long slow = seek(a, HOME_SLOW_US, HOME_BACKOFF * 3L);
    if (slow < 0) {
        if (!stopped) report(a.name, F("ERROR: switch lost on slow approach"), -1);
        return false;
    }
    delay(100);
    if (!stepN(a, (long)HOME_OFFSET * MICROSTEPS, false, HOME_SLOW_US)) return false;
    a.pos = 0;
    a.homed = true;
    report(a.name, F("homed, slow hit after "), slow);
    return true;
}

static long clampToAxis(const Axis& a, long target) {
    if (target < 0) {
        return 0;
    }
    if (target > a.maxSteps) {
        return a.maxSteps;
    }
    return target;
}

// ---------- public ----------

void motionInit() {
    setupAxes();
    if (FAN_ENABLED) {
        pinMode(FAN_PIN, OUTPUT);
        digitalWrite(FAN_PIN, LOW);
    }
    for (Axis* a : axes) {
        pinMode(a->stepPin, OUTPUT);
        digitalWrite(a->stepPin, LOW);
        pinMode(a->dirPin, OUTPUT);
        pinMode(a->enPin, OUTPUT);
        digitalWrite(a->enPin, HIGH);   // HIGH = driver off
        pinMode(a->endstopPin, INPUT_PULLUP);
    }
}

static bool driversIdle = false;   // off by motorsIdle(), homed kept

// ---------- fan ----------
static bool fanOn = false;
static bool driversOn = false;
static unsigned long driversOffAt = 0;

static void fanSet(bool on) {
    if (!FAN_ENABLED || on == fanOn) {
        return;
    }
    fanOn = on;
    analogWrite(FAN_PIN, on ? FAN_SPEED : 0);
}

static void driversChanged(bool on) {
    if (on) {
        fanSet(true);
    } else if (driversOn) {
        driversOffAt = millis();   // fan off later, in fanUpdate()
    }
    driversOn = on;
}

void fanUpdate() {
    if (fanOn && !driversOn && millis() - driversOffAt >= (unsigned long)FAN_OFF_DELAY_MS) {
        fanSet(false);
    }
}

bool fanIsOn() {
    return fanOn;
}

void motorsEnable(bool on) {
    for (Axis* a : axes) {
        digitalWrite(a->enPin, on ? LOW : HIGH);
    }
    driversChanged(on);
    if (!on) {
        allHomedFalse();
        driversIdle = false;
    } else if (driversIdle) {
        driversIdle = false;
        delay(50);   // let the drivers wake up before stepping
        Serial.println(F("idle: motors on"));
    }
}

void motorsIdle() {
    for (Axis* a : axes) {
        digitalWrite(a->enPin, HIGH);
    }
    driversChanged(false);
    driversIdle = true;
}

bool motionStopped() {
    return stopped;
}

// Same order as the tested sketch: dispensers first (1, 2, ...), then X, then Y
bool homeAll() {
    stopped = false;
    motorsEnable(true);
    delay(50);
    Axis* order[AXIS_COUNT];
    for (int u = 0; u < DISPENSER_UNITS; u++) {
        order[u] = &axisD[u];
    }
    order[DISPENSER_UNITS] = &axisX;
    order[DISPENSER_UNITS + 1] = &axisY;
    for (Axis* a : order) {
        if (!homeAxis(*a)) {
            LOGF("Homing stopped: %s failed\n", a->name);
            return false;
        }
    }
    return true;
}

// One axis to target (microsteps) with the sketch's stepN timing and ramp.
// Stops if its switch is hit while moving toward it, or on STOP_CHAR.
// LEDs/STOP are only checked every 64 microsteps.
__attribute__((unused)) static bool stepLeg(Axis& a, long target, MoveCallback onMove, bool gantryMoving, bool dispenserMoving) {
    const long n = labs(target - a.pos);
    if (n == 0) {
        return true;
    }
    const bool towardHome = target < a.pos;
    setDir(a, towardHome);
    delayMicroseconds(DIR_SETUP_US);
    int hits = 0;
    for (long i = 0; i < n; i++) {
        hits = (towardHome && pressed(a)) ? hits + 1 : 0;
        if (hits >= ENDSTOP_HITS) {
            allHomedFalse();
            LOGF("ERROR: %s endstop hit during move - re-home\n", a.name);
            return false;
        }
        pulse(a, rampUs(i, n, a.cruiseUs));
        a.pos += towardHome ? -1 : 1;
        if ((i & 63) == 0) {
            if (checkStop()) {
                return false;
            }
            if (onMove) {
                onMove(gantryMoving, dispenserMoving);
            }
        }
    }
    return true;
}

// X and Y together in a straight line (Bresenham). The axis with the longer
// move sets the pace with the tested ramp; the other steps in proportion.
// Blocking, same pulse/delay style as the sketch.
__attribute__((unused)) static bool stepXY(long tx, long ty, MoveCallback onMove) {
    const long nx = labs(tx - axisX.pos);
    const long ny = labs(ty - axisY.pos);
    if (nx == 0 && ny == 0) {
        return true;
    }
    const bool xHome = tx < axisX.pos;
    const bool yHome = ty < axisY.pos;
    setDir(axisX, xHome);
    setDir(axisY, yHome);
    delayMicroseconds(DIR_SETUP_US);

    const bool xLeads = nx >= ny;
    Axis& lead   = xLeads ? axisX : axisY;
    Axis& follow = xLeads ? axisY : axisX;
    const long nLead   = xLeads ? nx : ny;
    const long nFollow = xLeads ? ny : nx;
    const bool leadHome   = xLeads ? xHome : yHome;
    const bool followHome = xLeads ? yHome : xHome;
    const int cruise = max(axisX.cruiseUs, axisY.cruiseUs);

    long err = nLead / 2;
    int hitsLead = 0, hitsFollow = 0;
    for (long i = 0; i < nLead; i++) {
        hitsLead   = (leadHome && pressed(lead)) ? hitsLead + 1 : 0;
        hitsFollow = (followHome && nFollow > 0 && pressed(follow)) ? hitsFollow + 1 : 0;
        if (hitsLead >= ENDSTOP_HITS || hitsFollow >= ENDSTOP_HITS) {
            allHomedFalse();
            LOGF("ERROR: %s endstop hit during move - re-home\n",
                 hitsLead >= ENDSTOP_HITS ? lead.name : follow.name);
            return false;
        }
        pulseOnly(lead);
        lead.pos += leadHome ? -1 : 1;
        err -= nFollow;
        if (err < 0) {
            err += nLead;
            pulseOnly(follow);
            follow.pos += followHome ? -1 : 1;
        }
        delayMicroseconds(rampUs(i, nLead, cruise));
        if ((i & 63) == 0) {
            if (checkStop()) {
                return false;
            }
            if (onMove) {
                onMove(true, false);
            }
        }
    }
    return true;
}

// Gantry (X+Y in a straight line) and every dispenser at the same time.
// Each has its own clock from micros(): the gantry keeps its tested ramp
// and speed, each dispenser its own (D_CRUISE_US). None slows the others
// down; the one with furthest to go finishes alone. Endstop checks on all
// axes, STOP_CHAR and LED updates every 64 steps.
// td = microstep targets, one per dispenser.
static bool stepXYD(long tx, long ty, const long* td, MoveCallback onMove) {
    const long nx = labs(tx - axisX.pos);
    const long ny = labs(ty - axisY.pos);
    const bool xHome = tx < axisX.pos;
    const bool yHome = ty < axisY.pos;
    long nd[DISPENSER_UNITS];
    bool dHome[DISPENSER_UNITS];
    for (int u = 0; u < DISPENSER_UNITS; u++) {
        nd[u] = labs(td[u] - axisD[u].pos);
        dHome[u] = td[u] < axisD[u].pos;
        if (nd[u] > 0) setDir(axisD[u], dHome[u]);
    }
    if (nx > 0) setDir(axisX, xHome);
    if (ny > 0) setDir(axisY, yHome);
    delayMicroseconds(DIR_SETUP_US);

    const bool xLeads = nx >= ny;
    Axis& lead   = xLeads ? axisX : axisY;
    Axis& follow = xLeads ? axisY : axisX;
    const long nLead   = xLeads ? nx : ny;
    const long nFollow = xLeads ? ny : nx;
    const bool leadHome   = xLeads ? xHome : yHome;
    const bool followHome = xLeads ? yHome : xHome;
    const int cruiseXY = max(axisX.cruiseUs, axisY.cruiseUs);

    long gi = 0;
    long di[DISPENSER_UNITS];
    int hitsD[DISPENSER_UNITS];
    unsigned long nextD[DISPENSER_UNITS];
    long err = nLead / 2;
    int hitsLead = 0, hitsFollow = 0;
    unsigned long nextG = micros();
    for (int u = 0; u < DISPENSER_UNITS; u++) {
        di[u] = 0;
        hitsD[u] = 0;
        nextD[u] = nextG;
    }
    long steps = 0;

    while (true) {
        bool dToGo = false;
        for (int u = 0; u < DISPENSER_UNITS; u++) {
            if (di[u] < nd[u]) dToGo = true;
        }
        if (gi >= nLead && !dToGo) {
            break;
        }
        const unsigned long now = micros();
        bool stepped = false;

        if (gi < nLead && (long)(now - nextG) >= 0) {
            hitsLead   = (leadHome && pressed(lead)) ? hitsLead + 1 : 0;
            hitsFollow = (followHome && nFollow > 0 && pressed(follow)) ? hitsFollow + 1 : 0;
            if (hitsLead >= ENDSTOP_HITS || hitsFollow >= ENDSTOP_HITS) {
                allHomedFalse();
                LOGF("ERROR: %s endstop hit during move - re-home\n",
                     hitsLead >= ENDSTOP_HITS ? lead.name : follow.name);
                return false;
            }
            pulseOnly(lead);
            lead.pos += leadHome ? -1 : 1;
            err -= nFollow;
            if (err < 0) {
                err += nLead;
                pulseOnly(follow);
                follow.pos += followHome ? -1 : 1;
            }
            nextG = now + rampUs(gi, nLead, cruiseXY);
            gi++;
            stepped = true;
        }

        for (int u = 0; u < DISPENSER_UNITS; u++) {
            Axis& d = axisD[u];
            if (di[u] < nd[u] && (long)(now - nextD[u]) >= 0) {
                hitsD[u] = (dHome[u] && pressed(d)) ? hitsD[u] + 1 : 0;
                if (hitsD[u] >= ENDSTOP_HITS) {
                    allHomedFalse();
                    LOGF("ERROR: %s endstop hit during move - re-home\n", d.name);
                    return false;
                }
                pulseOnly(d);
                d.pos += dHome[u] ? -1 : 1;
                nextD[u] = now + rampUs(di[u], nd[u], d.cruiseUs);
                di[u]++;
                stepped = true;
            }
        }

        if (stepped && (++steps & 63) == 0) {
            if (checkStop()) {
                return false;
            }
            if (onMove) {
                bool dMoving = false;
                for (int u = 0; u < DISPENSER_UNITS; u++) {
                    if (di[u] < nd[u]) dMoving = true;
                }
                onMove(gi < nLead, dMoving);
            }
        }
    }
    return true;
}

// Dispensers first on their own (one after the other), then the gantry:
// X and Y together in a straight line (MOVE_ONE_AXIS_AT_A_TIME false), or
// X then Y (true). With CONCURRENT_D_MOVE everything moves at once.
// Straight line only: routing around the keep-out zone is done by the caller.
bool moveAll(long x, long y, const DPos& d, MoveCallback onMove) {
    if (!isHomed()) {
        Serial.println(F("ERROR: home first (H)"));
        return false;
    }
    stopped = false;
    motorsEnable(true);

    const long tx = clampToAxis(axisX, x) * MICROSTEPS;
    const long ty = clampToAxis(axisY, y) * MICROSTEPS;
    long td[DISPENSER_UNITS];
    for (int u = 0; u < DISPENSER_UNITS; u++) {
        td[u] = clampToAxis(axisD[u], d.v[u]) * MICROSTEPS;
    }

#if !MOVE_ONE_AXIS_AT_A_TIME && CONCURRENT_D_MOVE
    return stepXYD(tx, ty, td, onMove);
#else
    const bool gantryToGo = tx != axisX.pos || ty != axisY.pos;
    for (int u = 0; u < DISPENSER_UNITS; u++) {
        if (!stepLeg(axisD[u], td[u], onMove, gantryToGo, true)) {
            return false;
        }
    }
#if MOVE_ONE_AXIS_AT_A_TIME
    // Like the tested sketch: one axis at a time (dispensers, then X, then Y)
    if (!stepLeg(axisX, tx, onMove, true, false)) {
        return false;
    }
    return stepLeg(axisY, ty, onMove, true, false);
#else
    return stepXY(tx, ty, onMove);   // X and Y together (diagonal)
#endif
#endif
}

void endstopMonitor(unsigned long ms) {
    LOGF("Watching switches for %lu s - press them by hand. Any key stops.\n", ms / 1000);
    bool last[AXIS_COUNT];
    uint32_t changes[AXIS_COUNT];
    Serial.print(F(" "));
    for (int i = 0; i < AXIS_COUNT; i++) {
        last[i] = pressed(*axes[i]);
        changes[i] = 0;
        LOGF(" %s=%s", axes[i]->name, switchText(*axes[i]));
    }
    Serial.println();
    unsigned long start = millis();
    while (millis() - start < ms && !Serial.available()) {
        bool changed = false;
        for (int i = 0; i < AXIS_COUNT; i++) {
            bool p = pressed(*axes[i]);
            if (p != last[i]) {
                changes[i]++;
                last[i] = p;
                changed = true;
            }
        }
        if (changed) {
            LOGF("  %6lu ms", millis() - start);
            for (int i = 0; i < AXIS_COUNT; i++) {
                LOGF("  %s=%s", axes[i]->name, switchText(*axes[i]));
            }
            Serial.println();
        }
    }
    while (Serial.available()) {
        Serial.read();
    }
    // One press + release = 2 changes. Many more means bouncing or noise.
    Serial.print(F("Done. Changes:"));
    for (int i = 0; i < AXIS_COUNT; i++) {
        LOGF("  %s=%lu", axes[i]->name, (unsigned long)changes[i]);
    }
    Serial.println();
}

long getX() {
    return position(axisX);
}

long getY() {
    return position(axisY);
}

long getD(int unit) {
    if (unit < 0 || unit >= DISPENSER_UNITS) {
        return 0;
    }
    return position(axisD[unit]);
}

DPos getDAll() {
    DPos p;
    for (int u = 0; u < DISPENSER_UNITS; u++) {
        p.v[u] = position(axisD[u]);
    }
    return p;
}

bool isHomed() {
    for (Axis* a : axes) {
        if (!a->homed) {
            return false;
        }
    }
    return true;
}
// Pin numbers come straight from the axis structs that homing uses
void printSwitches() {
    Serial.print(F("switches"));
    for (Axis* a : axes) {
        Serial.print(' ');
        Serial.print(a->name);
        Serial.print(F("(pin "));
        Serial.print(a->endstopPin);
        Serial.print(F(" raw "));
        Serial.print(digitalRead(a->endstopPin));
        Serial.print(F(")="));
        Serial.print(switchText(*a));
    }
    Serial.println();
}

void printStatus() {
    for (Axis* a : axes) {
        LOGF("%s: pos=%ld / %ld  homed=%s  switch=%s\n",
             a->name, position(*a), a->maxSteps, a->homed ? "yes" : "no", switchText(*a));
    }
}
