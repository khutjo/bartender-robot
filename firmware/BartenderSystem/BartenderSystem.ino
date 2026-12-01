/*
 * Bartender system – XY gantry (X, Y) + 2 dispensers (Z, E0) + 6 taps + 4 servos
 *                    with WS2811 status bar
 * Board: Arduino Mega 2560 + RAMPS 1.4   (pins and timings in config.h)
 * Serial Monitor: 115200, "Newline"
 *
 * Slots are numbered like the taps: slot n is the dispenser position over
 * tap n. Dispenser 1 = slots/taps 1..3, dispenser 2 = slots/taps 4..6.
 *
 * Commands (positions in full steps, dispensers by slot 1..6):
 *   G x y          move the gantry, e.g.  G 1200 800
 *   D n            turn the dispenser that owns slot n to it, e.g.  D 5
 *   A x y n        move gantry and that dispenser together, e.g.  A 1200 800 2
 *   CG x y, x y ...      chain of gantry moves
 *   CD n, n ...          chain of dispenser moves
 *   CA x y n, x y n ...  chain of combined moves
 *                  Each part may repeat its prefix (CG 1 2, CG 3 4) and
 *                  prefixes can be mixed (CG 1 2, CD 3, CA 5 6 1).
 *                  Any key stops a chain after the current move.
 *   T n [ms]       pour from tap n (1..6): open, hold ms (default TAP_HOLD_MS), close
 *   TG n g         pour g grams from tap n (flow from TAP_G_PER_S / TAP_G_OFFSET)
 *   TC             close all taps
 *   SV n [ms]      servo n (1..4): no ms = test cycle (fwd, stop, rev);
 *                  ms > 0 spins forward, ms < 0 reverse, then disables
 *   H              home all, then park every dispenser at START_SLOT
 *   P              print position + switch states
 *   S              watch switch changes for 15 s (test the buttons by hand)
 *   OFF            disable motors, tap motors off, servos disabled
 *   X              (during homing or a move) stop now, motors off
 *   ?              help
 *
 * LEDs: dispenser moving -> single-dot chase toward where it's going;
 *       only the gantry moving -> three-dot chase bouncing end to end.
 */

#include "config.h"
#include "Motion.h"
#include "led_bar.h"
#include "Actuators.h"
#include "log.h"
#include "Route.h"
#include "Button.h"
#include <avr/wdt.h>

// One move. kind: 'G' = gantry, 'D' = dispenser, 'A' = both
struct Step {
  char kind;
  long x;
  long y;
  int  slot;
};

static int readNumbers(const String& s, long* nums, int max);

// One station in a drink. kind 'S' = servo, 'T' = tap; ms = hold / pour time
struct DrinkStep {
  char kind;
  int  n;
  long ms;
  int  burps;   // servo only: burp strokes after the pour
};

// Tap / slot n (1-based, across all dispensers): which dispenser (0-based)
// and that dispenser's position for it.
static int tapUnit(int tap) {
  return (tap - 1) / DISPENSER_SLOTS;
}
static long tapPos(int tap) {
  return DISPENSER_POSITIONS[tapUnit(tap)][(tap - 1) % DISPENSER_SLOTS];
}
// Current dispenser positions with the dispenser that owns tap n turned to it
static DPos withTap(DPos d, int tap) {
  d.v[tapUnit(tap)] = tapPos(tap);
  return d;
}

// ---------- Tap flow (pours by weight) ----------
// grams = TAP_G_PER_S * hold seconds + TAP_G_OFFSET (config.h, from the tap
// flow log). Hold time in ms for g grams from tap n, or -1 if out of range.
static long gramsToMs(int tap, float g) {
  const float rate = TAP_G_PER_S[tap - 1];
  if (rate <= 0) {
    return -1;
  }
  float ms = (g - TAP_G_OFFSET[tap - 1]) / rate * 1000.0f;
  if (ms < 0) {
    ms = 0;
  }
  if (ms > TAP_HOLD_MAX_MS) {
    return -1;
  }
  return (long)(ms + 0.5f);
}

// "T1: 30.0 g = 1251 ms", with a note if the tap can't pour that little
static void printGrams(int tap, float g, long ms) {
  LOGF("  T%d: ", tap);
  Serial.print(g, 1);
  LOGF(" g = %ld ms\n", ms);
  if (ms < TAP_STOP_MS) {
    LOGF("  note: shortest hold is %d ms (about ", TAP_STOP_MS);
    Serial.print(TAP_G_PER_S[tap - 1] * TAP_STOP_MS / 1000.0f + TAP_G_OFFSET[tap - 1], 1);
    Serial.println(F(" g), so it pours more than asked"));
  }
}

// ---------- reset cause ----------
// MCUSR says why the Mega last started. Read and clear it as early as
// possible (before main/setup) and keep a copy for setup() to print.
uint8_t resetFlags __attribute__((section(".noinit")));
void saveResetFlags() __attribute__((naked, used, section(".init3")));
void saveResetFlags() {
  resetFlags = MCUSR;
  MCUSR = 0;
  wdt_disable();   // never runs a watchdog, but make sure one can't loop resets
}

static void printResetCause() {
  Serial.print(F("boot: reset cause ="));
  if (resetFlags & _BV(PORF))  Serial.print(F(" POWER-ON"));
  if (resetFlags & _BV(EXTRF)) Serial.print(F(" EXTERNAL (reset button / USB serial open / upload)"));
  if (resetFlags & _BV(BORF))  Serial.print(F(" BROWN-OUT (5V dipped: power problem)"));
  if (resetFlags & _BV(WDRF))  Serial.print(F(" WATCHDOG"));
  if (resetFlags & _BV(JTRF))  Serial.print(F(" JTAG"));
  if ((resetFlags & 0x1F) == 0) Serial.print(F(" none set (bootloader cleared it, or a software crash/jump to 0)"));
  Serial.println();
  Serial.flush();
}

static int freeRam() {
  extern int __heap_start, *__brkval;
  int v;
  return (int)&v - (__brkval == 0 ? (int)&__heap_start : (int)__brkval);
}

// Progress line that is fully sent before going on, so the last line seen
// before a restart shows where it died.
// Every pin in config.h once. Prints any pin number used twice.
static void checkDuplicatePins() {
  const uint8_t pins[] = {
    X_STEP_PIN, X_DIR_PIN, X_EN_PIN, X_ENDSTOP_PIN,
    Y_STEP_PIN, Y_DIR_PIN, Y_EN_PIN, Y_ENDSTOP_PIN,
    SERVO_PINS[0], SERVO_PINS[1], SERVO_PINS[2], SERVO_PINS[3],
    LED_PIN,
#if FAN_ENABLED
    FAN_PIN,
#endif
#if BUTTON_ENABLED
    BUTTON_PIN,
#endif
#if LED2_ENABLED
    LED2_PIN,
#endif
#if BRIDGE_ENABLED
    BRIDGE_SDA_PIN, BRIDGE_SCL_PIN,
#endif
  };
  // Fixed pins above, then every dispenser's 4 pins and every tap's 2
  uint8_t all[sizeof(pins) + DISPENSER_UNITS * 4 + TAP_COUNT * 2];
  int n = 0;
  for (uint8_t p : pins) all[n++] = p;
  for (int u = 0; u < DISPENSER_UNITS; u++) {
    all[n++] = D_STEP_PIN[u];
    all[n++] = D_DIR_PIN[u];
    all[n++] = D_EN_PIN[u];
    all[n++] = D_ENDSTOP_PIN[u];
  }
  for (int t = 0; t < TAP_COUNT; t++) {
    all[n++] = TAP_IN1[t];
    all[n++] = TAP_IN2[t];
  }
  for (int i = 0; i < n; i++) {
    if (all[i] == 33) {
      Serial.println(F("boot: WARNING D33 is used in config.h - it is wired to the dispenser endstop D18 on this machine"));
    }
  }
  bool any = false;
  for (int i = 0; i < n; i++) {
    for (int j = i + 1; j < n; j++) {
      if (all[i] == all[j]) {
        LOGF("boot: WARNING pin D%d is used twice in config.h\n", all[i]);
        any = true;
      }
    }
  }
  if (!any) {
    LOGF("boot: pin check OK, %d pins, no duplicates\n", n);
  }
  Serial.flush();
}

// Also shows the switches, so a step that changes a switch reading
// (e.g. a wire on the wrong pin) is easy to spot.
static void bootStep(const __FlashStringHelper* what) {
  Serial.print(F("boot: "));
  Serial.print(what);
  Serial.print(F("   | "));
  delay(5);
  printSwitches();
  Serial.flush();
}

LedBar leds;



void printHelp() {
  Serial.println();
  Serial.println(F("=== Bartender system ==="));
  Serial.println(F("G x y          move gantry (steps), straight line, may go under a dispenser"));
  LOGF("D n            turn the dispenser that owns slot n (1..%d) to it\n", TAP_COUNT);
  Serial.println(F("               (dispenser 1 = slots 1-3, dispenser 2 = slots 4-6)"));
  Serial.println(F("A x y n        move gantry and that dispenser together"));
  Serial.println(F("CG x y, x y ...      chain of gantry moves"));
  Serial.println(F("CD n, n ...          chain of dispenser moves"));
  Serial.println(F("CA x y n, x y n ...  chain of combined moves (prefixes can be mixed)"));
  Serial.println(F("H              home all, then go to the present position"));
  Serial.println(F("P              status"));
  Serial.println(F("LT             LED test: red, green, blue, white, idle"));
  LOGF("MK S1 T2:2500  make a drink: stations in order (S1..S%d servo, T1..T%d tap, :ms time, T1:30G grams)\n", SERVO_COUNT, TAP_COUNT);
  Serial.println(F("               servo step S1:3000:5 = hold 3 s, then 5 burps"));
  Serial.println(F("BURP n [c] [ms] pump servo n c times (default 3 x 250 ms), no gantry move"));
  Serial.println(F("MK             repeat the last drink"));
  Serial.println(F("Button         during MK: press = next ingredient, hold 1.5 s = abort; idle: 3 presses = DEMO"));
  Serial.println(F("PR             go to the present position (ready)"));
  Serial.println(F("DEMO           light show: dispensers + gantry move, no taps, back to idle"));
  Serial.println(F("PATH x y       show the route a move to x,y would take (no move)"));
  Serial.println(F("KZ             show the dispenser keep-out zone settings"));
  Serial.println(F("GT n           go to tap n station (gantry + dispenser), no pour"));
  Serial.println(F("GS n           go to servo n station (gantry), no servo"));
  Serial.println(F("SL [cycles] [ms] servo loop: servo 1..4 fwd, hold ms, back (0/none = forever)"));
  LOGF("DL [cycles] [ms] dispenser loop: every tap 1..%d at its station (0/none = forever)\n", TAP_COUNT);
  Serial.println(F("S              watch switches 15 s (press them by hand)"));
  Serial.println(F("ST             one status line for apps (STATUS state=... x= y= d= d2=)"));
  Serial.println(F("IDLE           idle: all motors off, LEDs glow purple (any move wakes it)"));
  Serial.println(F("OFF            motors off, taps off, servos off, LEDs off"));
  Serial.println(F("T n [ms]       pour from tap n (open, hold ms, close)"));
  Serial.println(F("TG n g         pour g grams from tap n (in a drink: MK T1:30G)"));
  Serial.println(F("TC             close all taps"));
  Serial.println(F("SV n [ms]      servo n: test cycle, or spin ms (<0 = reverse)"));
  Serial.println(F("X              stop a move/homing now, motors off"));
  Serial.println(F("?              help"));
}

// Each colour 1 s on the whole strip, then the idle colour.
// If nothing lights: check strip power, GND joined to RAMPS GND, and that the
// data wire goes to the strip's DIN end (arrows point away from it).
void ledTest() {
  if (!LED_ENABLED) {
    Serial.println(F("LEDs are off: set LED_ENABLED true in config.h"));
    return;
  }
  LOGF("LED test on pins %d and %d, %d LEDs each: red, green, blue, white, then idle\n", LED_PIN,
       LED2_ENABLED ? LED2_PIN : LED_PIN, LED_COUNT);
  Serial.flush();
  // White kept low: 10 LEDs at full white is the most current the strip draws
  const Rgb colors[] = { {255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {60, 60, 60} };
  for (const Rgb& c : colors) {
    leds.fill(c);
    delay(400);
  }
  leds.stop();      // idle colour, stays on
}

// Called by Motion while moving. Once the dispenser stops but the gantry
// is still going, switch to the gantry chase.
// Frames go out between motor steps; a frame (~300 us for 10 LEDs) just
// delays the next step slightly.
static bool demoMode = false;   // DEMO running: rainbow instead of the move chases

void onMove(bool gantryMoving, bool dispenserMoving) {
  if (!demoMode && gantryMoving && !dispenserMoving && !leds.isGantryChase()) {
    leds.startGantryChase();
  }
  leds.update();
  buttonUpdate();   // long press = abort after the move; a press stops DEMO
}

// Slot (1..TAP_COUNT) dispenser unit is parked at, or 0 if between slots
int currentSlot(int unit) {
  for (int i = 0; i < DISPENSER_SLOTS; i++) {
    if (DISPENSER_POSITIONS[unit][i] == getD(unit)) {
      return unit * DISPENSER_SLOTS + i + 1;
    }
  }
  return 0;
}

// Move to x, y (gantry) and d (dispenser steps) with the matching LED chase
bool moveWithLeds(long x, long y, const DPos& d, const Rgb& color) {
  const DPos now = getDAll();
  const bool gantry    = x != getX() || y != getY();
  const bool dispenser = d != now;

  if (!gantry && !dispenser) {
    Serial.println(F("Already there"));
    leds.startCenterChase(COLOR_SAME_SLOT, CENTER_CHASE_CYCLES);
    while (leds.isAnimating()) {
      leds.update();
    }
    return true;
  }

  if (demoMode) {
    if (!leds.isRainbow()) leds.startRainbow();
  } else if (dispenser) {
    // Chase direction follows the first dispenser that turns
    int u = 0;
    while (d.v[u] == now.v[u]) {
      u++;
    }
    leds.startChase(d.v[u] < now.v[u] ? Direction::Left : Direction::Right, color);
  } else {
    leds.startGantryChase();
  }

  const bool ok = moveAll(x, y, d, onMove);
  if (!ok) {
    leds.fill(COLOR_HOMING);  // stays red until the next move
    return false;
  }
  if (demoMode) {
    return true;        // no settle (nothing pours), rainbow keeps going
  }
  leds.stop();

  if (dispenser) {
    buttonDelay(SETTLE_MS);   // let the liquid settle
  }
  return true;
}

// Move around the dispenser keep-out zone (see Route.h). The dispenser
// itself only moves while the gantry is outside the zone.
static bool moveLeg(long x, long y, const DPos& d, const Rgb& color) {
  if (x == getX() && y == getY() && d == getDAll()) {
    return true;
  }
  return moveWithLeds(x, y, d, color);
}

bool routedMove(long x, long y, const DPos& d, const Rgb& color) {
  long wx[ROUTE_MAX_POINTS];
  long wy[ROUTE_MAX_POINTS];
  const int n = planRoute(getX(), getY(), x, y, wx, wy);
  if (n < 0) {
    LOGF("ERROR: no safe route to %ld,%ld around the dispenser - not moving\n", x, y);
    return false;
  }
  if (n > 1) {
    LOGF("route: around dispenser, %d waypoints\n", n - 1);
  }
  const unsigned long t0 = millis();
  bool dDone = d == getDAll();
#if !(CONCURRENT_D_MOVE && !MOVE_ONE_AXIS_AT_A_TIME)
  if (!dDone && !keepoutInside(getX(), getY())) {
    if (!moveLeg(getX(), getY(), d, color)) return false;
    dDone = true;
  }
#endif
  for (int i = 0; i < n; i++) {
    if (n > 1) {
      LOGF("  %s %d: %ld,%ld\n", i < n - 1 ? "waypoint" : "target", i + 1, wx[i], wy[i]);
    }
    DPos legD = getDAll();
#if CONCURRENT_D_MOVE && !MOVE_ONE_AXIS_AT_A_TIME
    // The dispenser turns during this leg if the gantry starts it outside the zone
    if (!dDone && !keepoutInside(getX(), getY())) {
      legD = d;
      dDone = true;
      LOGF("move: XY to %ld,%ld + dispensers (concurrent)\n", wx[i], wy[i]);
    }
#endif
    if (!moveLeg(wx[i], wy[i], legD, color)) return false;
    if (!dDone && !keepoutInside(getX(), getY())) {
      if (!moveLeg(getX(), getY(), d, color)) return false;
      dDone = true;
    }
  }
  if (!dDone) {
    Serial.println(F("WARNING: dispenser moving while the gantry is inside the keep-out zone"));
    if (!moveLeg(getX(), getY(), d, color)) return false;
  }
  LOGF("move done in %lu ms\n", millis() - t0);
  return true;
}

// One liqueur pour at a servo station: forward, hold, back, burp strokes,
// refill wait. LEDs blue meanwhile. Returns false if a key stopped the burps.
// stopOnButton: a button press ends the hold early and skips the burps;
// *skippedMs (if given) is then the hold time so far, else -1.
static bool servoPour(int sv, unsigned long holdMs, int burps,
                      bool stopOnButton = false, long* skippedMs = nullptr) {
  leds.fill(COLOR_SERVO);
  servoRun(sv, SERVO_RUN_MS, false);           // forward, then disabled
  const unsigned long t0 = millis();
  bool skipped = false;
  if (stopOnButton) {
    skipped = buttonHold(holdMs);   // a press ends the hold now
  } else {
    delay(holdMs);
  }
  const unsigned long held = millis() - t0;
  servoRun(sv, -(long)SERVO_RUN_MS, false);    // back, then disabled
  if (skippedMs) {
    *skippedMs = skipped ? (long)held : -1;
  }
  bool ok = true;
  if (burps > 0 && !skipped) {
    ok = servoBurp(sv, burps, SERVO_BURP_MS);
    if (ok) {
      delay(SERVO_REFILL_WAIT_MS);             // chamber refills, glass still there
    }
  }
  leds.stop();
  return ok;
}

// Make sure X, Y and the dispenser are homed (homes all if not).
static bool ensureHomed(const __FlashStringHelper* who) {
  if (isHomed()) {
    return true;
  }
  Serial.print(who);
  Serial.println(F(": not homed, homing all"));
  if (!homeAndPark()) {
    Serial.print(who);
    Serial.println(F(": homing FAILED - aborted"));
    return false;
  }
  return true;
}

// Gantry to tap n's station and its dispenser to tap n's position.
// ahead: where the other dispensers should turn on the way (look-ahead in
// a drink); nullptr = they stay put.
static bool goToTap(int tap, const DPos* ahead = nullptr) {
  const long x = TAP_GANTRY_X[tap - 1];
  const long y = TAP_GANTRY_Y[tap - 1];
  const DPos d = withTap(ahead ? *ahead : getDAll(), tap);
  LOGF("Tap %d station: gantry %ld,%ld  dispenser %d at %ld\n", tap, x, y, tapUnit(tap) + 1, tapPos(tap));
  Serial.flush();
  return routedMove(x, y, d, COLOR_DL_MOVE);   // settles SETTLE_MS if D moved
}

// Gantry to servo n's station. ahead: where the dispensers turn on the
// way (look-ahead in a drink); nullptr = they stay put.
static bool goToServo(int sv, const DPos* ahead = nullptr) {
  const long x = SERVO_GANTRY_X[sv - 1];
  const long y = SERVO_GANTRY_Y[sv - 1];
  const DPos d = ahead ? *ahead : getDAll();
  LOGF("Servo %d station: gantry %ld,%ld\n", sv, x, y);
  Serial.flush();
  return routedMove(x, y, d, COLOR_DL_MOVE);
}

// DL: dispenser loop test. For every tap 1..TAP_COUNT: gantry to its
// station, its dispenser to its slot, open the tap, pour pourMs, close,
// rest, next tap.
// cycles = 0 runs until a key is pressed. Any key stops after the current
// pour (the tap is always closed first); X stops a move at once.
void dispenserLoop(long cycles, unsigned long pourMs) {
  if (!ensureHomed(F("DL"))) {
    return;   // LEDs stay red, nothing poured
  }
  while (Serial.available()) {
    Serial.read();
  }
  const int count = TAP_COUNT;
  if (cycles > 0) {
    LOGF("DL: %ld cycles, pour %lu ms. Any key stops.\n", cycles, pourMs);
  } else {
    LOGF("DL: looping until a key is pressed, pour %lu ms\n", pourMs);
  }
  for (long c = 1; cycles == 0 || c <= cycles; c++) {
    LOGF("DL cycle %ld start, free RAM %d bytes\n", c, freeRam());
    for (int tap = 1; tap <= count; tap++) {
      LOGF("DL cycle %ld: tap %d at %ld,%ld dispenser %d pos %ld\n", c, tap,
           TAP_GANTRY_X[tap - 1], TAP_GANTRY_Y[tap - 1], tapUnit(tap) + 1, tapPos(tap));
      if (!goToTap(tap)) {
        Serial.println(F("DL stopped: move failed"));
        return;
      }
      leds.fill(COLOR_DL_POUR);
      tapPour(tap, pourMs);   // open, hold, close, rest
      leds.stop();
      if (Serial.available()) {
        while (Serial.available()) {
          Serial.read();
        }
        Serial.println(F("DL stopped (taps closed)"));
        return;
      }
    }
  }
  leds.stop();
  Serial.println(F("DL done (taps closed)"));
}

// SL: servo loop test. No gantry positions are tied to the servos, so the
// gantry does not move. For servo 1..4: run forward SERVO_RUN_MS, stop and
// hold dwellMs, run back SERVO_RUN_MS, disable (detached, pin LOW), rest
// 0.5 s, next servo. cycles = 0 runs until a key is pressed. Any key stops
// after the current servo has gone back and been disabled.
void servoLoop(long cycles, unsigned long dwellMs) {
  if (!ensureHomed(F("SL"))) {
    return;
  }
  while (Serial.available()) {
    Serial.read();
  }
  if (cycles > 0) {
    LOGF("SL: %ld cycles, run %d ms each way, dwell %lu ms. Any key stops.\n",
         cycles, SERVO_RUN_MS, dwellMs);
  } else {
    LOGF("SL: looping until a key is pressed, run %d ms each way, dwell %lu ms\n",
         SERVO_RUN_MS, dwellMs);
  }
  for (long c = 1; cycles == 0 || c <= cycles; c++) {
    LOGF("SL cycle %ld start, free RAM %d bytes\n", c, freeRam());
    for (int sv = 1; sv <= SERVO_COUNT; sv++) {
      LOGF("SL cycle %ld: servo %d (pin %d) at %ld,%ld\n", c, sv, SERVO_PINS[sv - 1],
           SERVO_GANTRY_X[sv - 1], SERVO_GANTRY_Y[sv - 1]);
      if (!goToServo(sv)) {
        Serial.println(F("SL stopped: move failed"));
        return;
      }
      delay(SERVO_SETTLE_MS);
      servoPour(sv, dwellMs, SERVO_BURP_COUNT);   // pour + burp + refill wait
      delay(TAP_STOP_MS);                    // 0.5 s rest
      if (Serial.available()) {
        while (Serial.available()) {
          Serial.read();
        }
        servosDisableAll();
        Serial.println(F("SL stopped (all servos disabled)"));
        return;
      }
    }
  }
  servosDisableAll();
  Serial.println(F("SL done (all servos disabled)"));
}

// ---------- Drink flow ----------
// start -> home, ready -> present position, MK -> chain of stations,
// then present: present position + orange chase to the centre, then purple.


static String lastDrink;   // steps of the last good MK, for "MK" alone

// Ready: gantry to the present position (dispenser stays), LEDs purple
static bool goToPresent() {
  LOGF("Present position: gantry %ld,%ld\n", (long)PRESENT_X, (long)PRESENT_Y);
  Serial.flush();
  return routedMove(PRESENT_X, PRESENT_Y, getDAll(), COLOR_DL_MOVE);
}

// Present: go to the present position, orange chase to the centre, then purple
static void presentDrink() {
  if (!goToPresent()) {
    return;   // move failed: LEDs stay red
  }
  leds.startCenterChase(COLOR_PRESENT, PRESENT_CHASE_CYCLES);
  while (leds.isAnimating()) {
    leds.update();   // ends with the idle colour
  }
}

// Parse "S1 T2:2500, S3:3000 ..." (spaces and/or commas between steps).
// Every step is checked; returns the count, or -1 with a message.
static int parseDrink(const String& text, DrinkStep* out) {
  int count = 0;
  int i = 0;
  const int len = text.length();
  while (i < len) {
    while (i < len && (text[i] == ' ' || text[i] == ',' || text[i] == '\t')) {
      i++;
    }
    if (i >= len) {
      break;
    }
    int j = i;
    while (j < len && text[j] != ' ' && text[j] != ',' && text[j] != '\t') {
      j++;
    }
    String tok = text.substring(i, j);   // e.g. "S1" or "T2:2500"
    i = j;

    if (count >= DRINK_MAX_STEPS) {
      LOGF("ERROR: more than %d steps\n", DRINK_MAX_STEPS);
      return -1;
    }
    const char kind = tok[0];
    if (kind != 'S' && kind != 'T') {
      LOGF("ERROR: step %d '%s': use S1..S%d (servo) or T1..T%d (tap)\n",
           count + 1, tok.c_str(), SERVO_COUNT, TAP_COUNT);
      return -1;
    }
    String num = tok.substring(1);
    String time;
    String burpText;
    const int colon = num.indexOf(':');
    if (colon >= 0) {
      time = num.substring(colon + 1);
      num = num.substring(0, colon);
      const int colon2 = time.indexOf(':');
      if (colon2 >= 0) {
        burpText = time.substring(colon2 + 1);
        time = time.substring(0, colon2);
      }
    }
    long v[1];
    const int max = kind == 'S' ? SERVO_COUNT : TAP_COUNT;
    if (readNumbers(num, v, 1) != 1 || v[0] < 1 || v[0] > max) {
      LOGF("ERROR: step %d '%s': number must be 1..%d\n", count + 1, tok.c_str(), max);
      return -1;
    }
    long ms = kind == 'S' ? SERVO_DWELL_MS : DEFAULT_POUR_MS;
    if (colon >= 0 && time.endsWith("G")) {   // T1:30G = 30 grams
      const float g = time.substring(0, time.length() - 1).toFloat();
      const long gm = kind == 'T' && g > 0 ? gramsToMs((int)v[0], g) : -1;
      if (gm < 0) {
        LOGF("ERROR: step %d '%s': grams only for taps, more than 0, e.g. T1:30G\n", count + 1, tok.c_str());
        return -1;
      }
      ms = gm;
      printGrams((int)v[0], g, ms);
    } else if (colon >= 0) {
      long t[1];
      if (readNumbers(time, t, 1) != 1 || t[0] < 0 || t[0] > 60000) {
        LOGF("ERROR: step %d '%s': time must be 0..60000 ms\n", count + 1, tok.c_str());
        return -1;
      }
      ms = t[0];
    }
    long burps = SERVO_BURP_COUNT;
    if (burpText.length() > 0) {
      long b[1];
      if (kind != 'S' || readNumbers(burpText, b, 1) != 1 || b[0] < 0 || b[0] > SERVO_BURP_MAX_COUNT) {
        LOGF("ERROR: step %d '%s': burps only for servos, 0..%d\n", count + 1, tok.c_str(), SERVO_BURP_MAX_COUNT);
        return -1;
      }
      burps = b[0];
    }
    out[count].kind  = kind;
    out[count].n     = (int)v[0];
    out[count].ms    = ms;
    out[count].burps = (int)burps;
    count++;
  }
  if (count == 0) {
    Serial.println(F("ERROR: no steps. Example: MK S1 T2:2500"));
    return -1;
  }
  return count;
}

// Stop everything that dispenses (taps and servos are already closed /
// disabled at the end of each step; this makes sure)
static void dispensersSafe() {
  tapsOff();
  servosDisableAll();
}

// Look-ahead: current dispenser positions, with each dispenser turned to
// the first tap it is used for from step 'from' on. Off when
// CONCURRENT_D_MOVE is false (dispensers then only turn at their own tap).
static DPos lookAhead(const DrinkStep* steps, int from, int n) {
  DPos d = getDAll();
  if (!CONCURRENT_D_MOVE) {
    return d;
  }
  bool set[DISPENSER_UNITS] = {};
  for (int k = from; k < n; k++) {
    if (steps[k].kind == 'T' && !set[tapUnit(steps[k].n)]) {
      set[tapUnit(steps[k].n)] = true;
      d = withTap(d, steps[k].n);
    }
  }
  return d;
}

// MK: make a drink from a list of stations, then present it
void makeDrink(const String& stepsText) {
  DrinkStep steps[DRINK_MAX_STEPS];
  const int n = parseDrink(stepsText, steps);
  if (n < 0) {
    Serial.println(F("Nothing moved"));
    return;
  }
  lastDrink = stepsText;
  if (!ensureHomed(F("MK"))) {
    dispensersSafe();
    return;
  }
  while (Serial.available()) {
    Serial.read();
  }
  LOGF("MK: %d steps. Any key stops after the current step, X stops a move.\n", n);
  Serial.println(F("MK: button press = next ingredient, long press = abort"));
  buttonClear();

  for (int i = 0; i < n; i++) {
    const DrinkStep& st = steps[i];
    bool ok;
    if (st.kind == 'S') {
      LOGF("MK step %d/%d: servo %d at %ld,%ld hold %ld ms, %d burps\n", i + 1, n, st.n,
           SERVO_GANTRY_X[st.n - 1], SERVO_GANTRY_Y[st.n - 1], st.ms, st.burps);
      const DPos ahead = lookAhead(steps, i + 1, n);
      ok = goToServo(st.n, &ahead);
      if (ok && !buttonLongPress()) {
        buttonDelay(SERVO_SETTLE_MS);
        buttonClear();     // presses during the move don't count
        long skipped;
        servoPour(st.n, (unsigned long)st.ms, st.burps, true, &skipped);   // a key is seen just below
        if (skipped >= 0) {
          LOGF("EVENT SKIP S%d %ld\n", st.n, skipped);
        }
      }
    } else {
      LOGF("MK step %d/%d: tap %d at %ld,%ld dispenser %d d=%ld pour %ld ms\n", i + 1, n, st.n,
           TAP_GANTRY_X[st.n - 1], TAP_GANTRY_Y[st.n - 1], tapUnit(st.n) + 1, tapPos(st.n), st.ms);
      const DPos ahead = lookAhead(steps, i + 1, n);   // other dispensers get ready
      ok = goToTap(st.n, &ahead);
      if (ok && !buttonLongPress()) {
        buttonClear();     // presses during the move don't count
        leds.fill(COLOR_DL_POUR);
        const unsigned long held = tapPour(st.n, (unsigned long)st.ms, true);   // open, hold, close, rest
        leds.stop();
        if (held + 20 < (unsigned long)st.ms) {     // the button ended it early
          LOGF("EVENT SKIP T%d %lu\n", st.n, held);
        }
      }
    }
    // Long press = abort. A press that is still down after a skip may
    // turn into one: wait for it to be released (at most BUTTON_LONG_MS).
    if (ok && (buttonLongPress() || (buttonIsDown() && buttonWaitRelease()))) {
      dispensersSafe();
      Serial.println(F("EVENT ABORT"));
      LOGF("MK stopped by button (long press) at step %d/%d (taps closed, servos off)\n", i + 1, n);
      buttonClear();
      goToPresent();
      return;
    }
    if (!ok) {
      dispensersSafe();
      LOGF("MK stopped at step %d/%d: move failed or X pressed\n", i + 1, n);
      if (isHomed()) {
        goToPresent();
      } else {
        Serial.println(F("Not homed any more: send H"));
      }
      return;
    }
    if (Serial.available()) {
      while (Serial.available()) {
        Serial.read();
      }
      dispensersSafe();
      LOGF("MK stopped by user after step %d/%d (taps closed, servos off)\n", i + 1, n);
      goToPresent();
      return;
    }
  }
  Serial.println(F("MK done, presenting"));
  presentDrink();
}

// ---------- Demo show ----------
// Wait ms with the lights running. Returns true if a key or the button
// was pressed (also a press during the move before it).
static bool demoWait(unsigned long ms) {
  const unsigned long t0 = millis();
  do {
    leds.update();
    buttonUpdate();
    if (Serial.available() || buttonTakePress()) {
      return true;
    }
  } while (millis() - t0 < ms);
  return false;
}

// DEMO: no taps, no servos. Both dispensers turn through their slots (in
// opposite directions) while the gantry tours DEMO_POINTS, rainbow on the
// LEDs, then back to the present position with the idle colour.
void runDemo() {
  if (!ensureHomed(F("DEMO"))) {
    return;
  }
  while (Serial.available()) {
    Serial.read();
  }
  const int nPoints = sizeof(DEMO_POINTS) / sizeof(DEMO_POINTS[0]);
  LOGF("DEMO: %d moves x %d. No taps or servos. Any key or button press stops after the current move.\n",
       nPoints, DEMO_ROUNDS);
  buttonClear();
  demoMode = true;
  leds.startRainbow();
  bool ok = true;
  int step = 0;
  for (int r = 0; r < DEMO_ROUNDS && ok; r++) {
    for (int i = 0; i < nPoints && ok; i++, step++) {
      DPos d;
      for (int u = 0; u < DISPENSER_UNITS; u++) {
        // dispenser 1 goes 1,2,3,2,1..., dispenser 2 the other way round
        const int cycle[] = {0, 1, 2, 1};
        int k = cycle[step % 4];
        if (u % 2 == 1) k = DISPENSER_SLOTS - 1 - k;
        d.v[u] = DISPENSER_POSITIONS[u][k];
      }
      LOGF("DEMO %d/%d: gantry %ld,%ld\n", step + 1, nPoints * DEMO_ROUNDS,
           DEMO_POINTS[i][0], DEMO_POINTS[i][1]);
      ok = routedMove(DEMO_POINTS[i][0], DEMO_POINTS[i][1], d, COLOR_MOVE);
      if (ok && demoWait(DEMO_PAUSE_MS)) {
        Serial.println(F("DEMO stopped by user"));
        while (Serial.available()) Serial.read();
        break;
      }
    }
  }
  demoMode = false;
  if (!ok) {
    Serial.println(F("DEMO stopped: move failed or X pressed"));
    return;   // LEDs red (from the failed move)
  }
  // Finale: back to the present position, park the dispensers, chase to the centre
  DPos park;
  for (int u = 0; u < DISPENSER_UNITS; u++) {
    park.v[u] = DISPENSER_POSITIONS[u][START_SLOT - 1];
  }
  if (!routedMove(PRESENT_X, PRESENT_Y, park, COLOR_MOVE)) {
    return;
  }
  leds.startCenterChase(COLOR_PRESENT, PRESENT_CHASE_CYCLES);
  while (leds.isAnimating()) {
    leds.update();   // ends with the idle colour
  }
  Serial.println(F("DEMO done"));
}

// ---------- Button ----------
// Idle: triple press = DEMO (runs here, no phone needed). One or two
// presses do nothing, so a stray press is harmless. During MK and DEMO
// the button is read by those commands (see Button.h).
static void runLine(String line);

static void buttonIdle() {
  buttonUpdate();
  const int n = buttonTakeCount();
  if (n == 0) {
    return;
  }
  LOGF("button: %d press%s\n", n, n == 1 ? "" : "es");
  if (n == 3) {
    Serial.println(F("EVENT DEMO"));
    runLine("DEMO");
  }
}

bool homeAndPark() {
  leds.fill(COLOR_HOMING);
  if (KEEPOUT_ENABLED) {
    // Position is unknown before homing, so homing can't be routed. X homes
    // along the current Y and can pass under the dispenser; Y then homes at
    // X = 0, which is clear of the zone.
    Serial.println(F("WARNING: homing can't avoid the dispenser - make sure the glass is not near it"));
  }
  if (!homeAll()) {
    return false;     // LEDs stay red
  }
  Serial.println(F("Homed"));
  leds.stop();
  DPos park;
  for (int u = 0; u < DISPENSER_UNITS; u++) {
    park.v[u] = DISPENSER_POSITIONS[u][START_SLOT - 1];
  }
  return moveWithLeds(getX(), getY(), park, COLOR_START_MOVE);
}

// Read up to max whole numbers from s.
// Returns how many, or -1 if there's anything else in it or too many.
static int readNumbers(const String& s, long* nums, int max) {
  const char* p = s.c_str();
  int n = 0;
  while (*p) {
    while (*p == ' ' || *p == '\t') {
      p++;
    }
    if (!*p) {
      break;
    }
    char* end;
    long v = strtol(p, &end, 10);
    if (end == p || n >= max) {
      return -1;
    }
    nums[n++] = v;
    p = end;
  }
  return n;
}

// Parse "G x y", "D n", "A x y n" or a chain "CG x y, x y" / "CD n, n" / "CA x y n, ...".
// A chain part without its own prefix uses the previous part's kind.
// Every value is checked here, so a bad part means nothing moves.
// Returns the number of steps, or -1 if anything is wrong.
static int parseSteps(const String& line, Step* out) {
  const bool chain = line.startsWith("C");
  int count = 0;
  char kind = 0;
  int start = 0;

  while (start <= (int)line.length()) {
    int comma = line.indexOf(',', start);
    if (comma < 0) {
      comma = line.length();
    }
    String part = line.substring(start, comma);
    start = comma + 1;
    part.trim();
    if (part.length() == 0) {
      continue;   // trailing comma
    }

    if (part.startsWith("C")) {
      part.remove(0, 1);  // "CG" -> "G"
    }
    if (part.length() > 0 && (part[0] == 'G' || part[0] == 'D' || part[0] == 'A')) {
      kind = part[0];
      part.remove(0, 1);
    }
    if (kind == 0) {
      Serial.println(F("ERROR: move must start with G, D, A, CG, CD or CA"));
      return -1;
    }
    if (count >= CHAIN_MAX_STEPS) {
      LOGF("ERROR: more than %d moves\n", CHAIN_MAX_STEPS);
      return -1;
    }

    long nums[3];
    const int need = kind == 'G' ? 2 : kind == 'D' ? 1 : 3;
    if (readNumbers(part, nums, 3) != need) {
      LOGF("ERROR: move %d: %c needs %s\n", count + 1, kind,
                    kind == 'G' ? "x y" : kind == 'D' ? "a slot" : "x y slot");
      return -1;
    }

    Step& s = out[count];
    s.kind = kind;
    s.x    = kind == 'D' ? 0 : nums[0];
    s.y    = kind == 'D' ? 0 : nums[1];
    s.slot = kind == 'G' ? 0 : (int)nums[need - 1];

    // G / A / chains are manual moves: they go straight and may go under a
    // dispenser (keep-out ignored, kk 2026-11-27). Drinks, GT/GS, PR, DEMO
    // still route around the keep-out zones.
    if (kind != 'D' && (s.x < 0 || s.x > X_MAX_STEPS || s.y < 0 || s.y > Y_MAX_STEPS)) {
      LOGF("ERROR: move %d (%ld, %ld) outside 0..%d x 0..%d\n",
                    count + 1, s.x, s.y, X_MAX_STEPS, Y_MAX_STEPS);
      return -1;
    }
    if (kind != 'G' && (s.slot < 1 || s.slot > TAP_COUNT)) {
      LOGF("ERROR: move %d: slot %d, must be 1..%d\n", count + 1, s.slot, TAP_COUNT);
      return -1;
    }
    count++;
  }

  if (count == 0) {
    Serial.println(F("ERROR: no moves"));
    return -1;
  }
  if (!chain && count > 1) {
    Serial.println(F("ERROR: use CG, CD or CA for more than one move"));
    return -1;
  }
  return count;
}

// Run moves in order. Any key stops a chain after the current move.
static bool runSteps(const Step* steps, int count) {
  if (!isHomed()) {
    Serial.println(F("ERROR: home first (H)"));
    return false;
  }
  while (Serial.available()) {
    Serial.read();
  }
  if (count > 1) {
    LOGF("Chain: %d moves, %d ms dwell. Any key stops after the current move.\n",
                  count, CHAIN_DWELL_MS);
  }

  unsigned long chainStart = millis();
  for (int i = 0; i < count; i++) {
    const Step& s = steps[i];
    const long x = s.kind == 'D' ? getX() : s.x;
    const long y = s.kind == 'D' ? getY() : s.y;
    const DPos d = s.kind == 'G' ? getDAll() : withTap(getDAll(), s.slot);

    if (s.kind == 'G') {
      LOGF("[%d/%d] gantry to (%ld, %ld)\n", i + 1, count, x, y);
    } else if (s.kind == 'D') {
      LOGF("[%d/%d] dispenser %d to slot %d\n", i + 1, count, tapUnit(s.slot) + 1, s.slot);
    } else {
      LOGF("[%d/%d] gantry to (%ld, %ld), dispenser %d to slot %d\n", i + 1, count, x, y,
           tapUnit(s.slot) + 1, s.slot);
    }

    if (s.kind != 'D' && KEEPOUT_ENABLED && keepoutInside(x, y)) {
      Serial.println(F("note: target is under a dispenser (manual move, keep-out ignored) - no glass!"));
    }
    if (!moveWithLeds(x, y, d, COLOR_MOVE)) {   // straight line, no keep-out routing
      LOGF("Stopped at move %d/%d: move failed\n", i + 1, count);
      return false;
    }

    if (i < count - 1) {
      delay(CHAIN_DWELL_MS);
      if (Serial.available()) {
        while (Serial.available()) {
          Serial.read();
        }
        LOGF("Chain stopped by user after move %d/%d\n", i + 1, count);
        return false;
      }
    }
  }
  if (count > 1) {
    LOGF("Chain done: %d moves in %lu ms\n", count, millis() - chainStart);
  }
  return true;
}

// "G ...", "D ...", "A ..." and their chain forms "CG ...", "CD ...", "CA ..."
static bool isMoveCommand(const String& cmd) {
  const int k = cmd.startsWith("C") ? 1 : 0;
  return (int)cmd.length() > k + 1 && strchr("GDA", cmd[k]) != nullptr && cmd[k + 1] == ' ';
}

void handleCommand(String cmd) {
  cmd.trim();
  cmd.toUpperCase();

  if (cmd == "H") {
    if (homeAndPark()) {
      goToPresent();   // ready
    }
  } else if (isMoveCommand(cmd)) {
    Step steps[CHAIN_MAX_STEPS];
    int n = parseSteps(cmd, steps);
    if (n < 0) {
      Serial.println(F("Nothing moved"));
      return;
    }
    runSteps(steps, n);
  } else if (cmd.startsWith("GT ") || cmd.startsWith("GS ")) {
    const bool tap = cmd[1] == 'T';
    long nums[1];
    const int n = readNumbers(cmd.substring(3), nums, 1);
    const int count = tap ? TAP_COUNT : SERVO_COUNT;
    if (n != 1 || nums[0] < 1 || nums[0] > count) {
      LOGF("ERROR: %s n, n = 1..%d\n", tap ? "GT" : "GS", count);
      return;
    }
    if (ensureHomed(tap ? F("GT") : F("GS"))) {
      if (tap) {
        goToTap((int)nums[0]);
      } else {
        goToServo((int)nums[0]);
      }
    }
  } else if (cmd == "MK" || cmd.startsWith("MK ")) {
    String list = cmd.substring(2);
    list.trim();
    if (list.length() == 0) {
      if (lastDrink.length() == 0) {
        Serial.println(F("ERROR: no previous drink. Example: MK S1 T2:2500"));
        return;
      }
      list = lastDrink;
      Serial.print(F("Repeating: MK "));
      Serial.println(list);
    }
    makeDrink(list);
  } else if (cmd == "KZ") {
    keepoutPrint();
    return;
  } else if (cmd.startsWith("PATH ")) {
    long nums[2];
    if (readNumbers(cmd.substring(5), nums, 2) != 2) {
      Serial.println(F("ERROR: PATH x y"));
      return;
    }
    long wx[ROUTE_MAX_POINTS];
    long wy[ROUTE_MAX_POINTS];
    const int n = planRoute(getX(), getY(), nums[0], nums[1], wx, wy);
    LOGF("Path from %ld,%ld to %ld,%ld%s:\n", getX(), getY(), nums[0], nums[1],
         isHomed() ? "" : " (not homed: from 0,0)");
    if (n < 0) {
      Serial.println(F("  no safe route"));
      return;
    }
    for (int i = 0; i < n; i++) {
      LOGF("  %d: %ld,%ld%s\n", i + 1, wx[i], wy[i],
           keepoutInside(wx[i], wy[i]) ? "  (in zone: leaving it)" : "");
    }
    if (keepoutInside(nums[0], nums[1])) {
      Serial.println(F("  note: target is under the dispenser (keep-out zone); moves there are refused"));
    }
    return;
  } else if (cmd == "DEMO") {
    runDemo();
  } else if (cmd == "PR") {
    if (ensureHomed(F("PR"))) {
      goToPresent();
    }
  } else if (cmd.startsWith("BURP ")) {
    long nums[3];
    const int n = readNumbers(cmd.substring(5), nums, 3);
    const long count = n >= 2 ? nums[1] : SERVO_BURP_COUNT;
    const long ms = n == 3 ? nums[2] : SERVO_BURP_MS;
    if (n < 1 || nums[0] < 1 || nums[0] > SERVO_COUNT || count < 1 || count > SERVO_BURP_MAX_COUNT ||
        ms < 10 || ms > 5000) {
      LOGF("ERROR: BURP n [count] [ms], n = 1..%d, count 1..%d, ms 10..5000\n", SERVO_COUNT, SERVO_BURP_MAX_COUNT);
      return;
    }
    while (Serial.available()) {
      Serial.read();
    }
    leds.fill(COLOR_SERVO);
    servoBurp((int)nums[0], (int)count, (unsigned long)ms);
    leds.stop();
    while (Serial.available()) {
      Serial.read();
    }
    return;
  } else if (cmd == "SL" || cmd.startsWith("SL ")) {
    long nums[2];
    const int n = readNumbers(cmd.substring(2), nums, 2);
    const long cycles = n >= 1 ? nums[0] : 0;
    const long dwell = n == 2 ? nums[1] : SERVO_DWELL_MS;
    if (n < 0 || cycles < 0 || dwell < 0 || dwell > SERVO_RUN_MAX_MS) {
      Serial.println(F("ERROR: SL [cycles] [dwellMs], cycles >= 0, dwell 0..60000"));
      return;
    }
    servoLoop(cycles, (unsigned long)dwell);
    return;
  } else if (cmd == "DL" || cmd.startsWith("DL ")) {
    long nums[2];
    const int n = readNumbers(cmd.substring(2), nums, 2);
    const long cycles = n >= 1 ? nums[0] : 0;
    const long pour = n == 2 ? nums[1] : DEFAULT_POUR_MS;
    if (n < 0 || cycles < 0 || pour < 0 || pour > TAP_HOLD_MAX_MS) {
      LOGF("ERROR: DL [cycles] [ms], cycles >= 0, ms = 0..%ld\n", (long)TAP_HOLD_MAX_MS);
      return;
    }
    dispenserLoop(cycles, (unsigned long)pour);
  } else if (cmd == "LT" || cmd == "L") {
    ledTest();
    return;
  } else if (cmd.startsWith("TG ")) {
    String rest = cmd.substring(3);
    rest.trim();
    const int sp = rest.indexOf(' ');
    const long t = sp > 0 ? rest.substring(0, sp).toInt() : 0;
    const float g = sp > 0 ? rest.substring(sp + 1).toFloat() : 0;
    const long ms = t >= 1 && t <= TAP_COUNT && g > 0 ? gramsToMs((int)t, g) : -1;
    if (ms < 0) {
      LOGF("ERROR: TG n grams, n = 1..%d, e.g. TG 1 30\n", TAP_COUNT);
      return;
    }
    printGrams((int)t, g, ms);
    tapPour((int)t, (unsigned long)ms);
    return;
  } else if (cmd == "TC") {
    tapsCloseAll();
    return;
  } else if (cmd.startsWith("T ") || cmd.startsWith("SV ")) {
    const bool tap = cmd[0] == 'T';
    long nums[2];
    const int n = readNumbers(cmd.substring(tap ? 2 : 3), nums, 2);
    const int count = tap ? TAP_COUNT : SERVO_COUNT;
    if (n < 1 || nums[0] < 1 || nums[0] > count) {
      LOGF("ERROR: %s n [ms], n = 1..%d\n", tap ? "T" : "SV", count);
      return;
    }
    if (tap) {
      const long hold = n == 2 ? nums[1] : TAP_HOLD_MS;
      if (hold < 0 || hold > TAP_HOLD_MAX_MS) {
        LOGF("ERROR: hold must be 0..%ld ms\n", (long)TAP_HOLD_MAX_MS);
        return;
      }
      tapPour((int)nums[0], (unsigned long)hold);
    } else if (n == 2) {
      if (labs(nums[1]) > SERVO_RUN_MAX_MS) {
        LOGF("ERROR: servo time must be -%ld..%ld ms\n", (long)SERVO_RUN_MAX_MS, (long)SERVO_RUN_MAX_MS);
        return;
      }
      servoRun((int)nums[0], nums[1]);
    } else {
      servoTest((int)nums[0]);
    }
    return;
  } else if (cmd == "S") {
    endstopMonitor(15000);
  } else if (cmd == "P") {
    // printed below
  } else if (cmd == "IDLE") {
    goIdle(F(""));
    return;
  } else if (cmd == "OFF") {
    motorsEnable(false);
    tapsOff();
    servosDisableAll();
    leds.clear();
    Serial.println(F("Motors off"));
  } else {
    printHelp();
    return;
  }
  printStatus();
  for (int u = 0; u < DISPENSER_UNITS; u++) {
    const int slot = currentSlot(u);
    if (slot > 0) {
      LOGF("Dispenser %d at slot %d\n", u + 1, slot);
    }
  }
}

void setup() {
  motionInit();     // drivers off first (EN HIGH) - only pin setup, no motion

  Serial.begin(SERIAL_BAUD, BRIDGE_ENABLED, BRIDGE_I2C_ADDR, BRIDGE_I2C_HZ, BRIDGE_POLL_MS);   // USB + BLE bridge
  Serial.println();
  Serial.println(F("=== Bartender boot ==="));
  printResetCause();
  LOGF("boot: free RAM %d bytes\n", freeRam());
  Serial.flush();
  bootStep(F("endstop pull-ups set (same as sketch)"));
  checkDuplicatePins();
  keepoutCheckStations();

  buttonInit();
  bootStep(F("taps off, servos disabled"));
  actuatorsInit();  // tap motors off, servos disabled (no pulses)
  bootStep(F("leds"));
  leds.begin();
  if (LED_ENABLED) {
    Serial.print(F("boot: "));
    ledTest();        // ends on the idle colour
  }
  bootStep(F("leds done"));
  bootStep(F("help"));
  printHelp();
  Serial.flush();

  if (CLOSE_TAPS_ON_BOOT) {
    bootStep(F("closing taps"));
    tapsCloseAll();
    bootStep(F("taps closed"));
  } else {
    bootStep(F("tap closing at boot is off (CLOSE_TAPS_ON_BOOT false)"));
  }
  if (HOME_ON_BOOT) {
    bootStep(F("homing"));
    // Same start as the tested stepper sketch: settle, show the switches,
    // wait 3 s, drop anything typed meanwhile, then home.
    delay(500);
    printStatus();
    Serial.println(F("Homing in 3 s..."));
    delay(3000);
    while (Serial.available()) {
      Serial.read();
    }
    if (homeAndPark() && PRESENT_ON_BOOT) {
      goToPresent();   // ready
    }
  }
  printStatus();
}

// ---------- Idle mode ----------
// All motors off, LEDs stay on (slow idle glow). Commands run to the end
// before loop() comes back, so idle can never start in the middle of a
// drink, a loop or homing.
static bool idleNow = false;

// ---------- Status for apps ----------
static String lastCmd;
static bool lastFailed = false;

// One line, e.g. "STATUS state=ready homed=1 x=1540 y=10 d=570 d2=570 last=MK S1 T2"
// d = dispenser 1 (same as before), d2, d3 ... = the others
void printStatusLine(const char* state) {
  if (state == nullptr) {
    state = idleNow ? "idle" : (lastFailed ? "error" : "ready");
  }
  LOGF("STATUS state=%s homed=%d x=%ld y=%ld d=%ld", state, isHomed() ? 1 : 0,
       getX(), getY(), getD(0));
  for (int u = 1; u < DISPENSER_UNITS; u++) {
    LOGF(" d%d=%ld", u + 1, getD(u));
  }
  LOGF(" last=%s\n", lastCmd.c_str());
}

void goIdle(const __FlashStringHelper* why) {
  if (IDLE_REHOME_ON_WAKE) {
    motorsEnable(false);   // homing dropped: the next drink/GT/GS/PR homes first
  } else {
    motorsIdle();          // homed position kept
  }
  tapsOff();
  servosDisableAll();
  leds.startBreathe(COLOR_IDLE);
  idleNow = true;
  Serial.print(F("idle: motors off"));
  Serial.println(why);
  printStatusLine(nullptr);
}

static unsigned long lastActivity = 0;

// Run one command line with the busy/DONE/ERR status lines around it
// (from serial/BLE, or "DEMO" from a triple press)
static void runLine(String line) {
  idleNow = false;
  lastCmd = line;
  printStatusLine("busy");
  dualSerial.resetError();
  handleCommand(line);        // any move turns the drivers back on
  lastFailed = dualSerial.errorSeen();
  if (lastFailed) {
    LOGF("ERR %s %s\n", line.c_str(), dualSerial.errorText());
  } else {
    LOGF("DONE %s\n", line.c_str());
  }
  printStatusLine(nullptr);
  buttonClear();              // presses during the command don't count as idle presses
  lastActivity = millis();    // after the command (and its motion) ends
}

void loop() {
  if (Serial.available()) {
    String line = Serial.readStringUntil('\n');
    if (line.length() > 0) {
      Serial.print(F("> "));
      Serial.println(line);
      line.trim();
      if (line.equalsIgnoreCase("ST")) {
        printStatusLine(nullptr);   // status only: no state change
        return;
      }
      runLine(line);
    }
  }
  if (IDLE_TIMEOUT_MS > 0 && !idleNow && millis() - lastActivity >= (unsigned long)IDLE_TIMEOUT_MS) {
    goIdle(F(" (no command for IDLE_TIMEOUT_MS)"));
  }
  leds.update();   // idle glow
  fanUpdate();     // fan off FAN_OFF_DELAY_MS after the motors went off
  buttonIdle();    // triple press = DEMO
}
