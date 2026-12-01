#pragma once
// ======================================================
//  Bartender system – XY gantry + 2 dispensers + 6 taps + 4 servos – configuration
//  Board: Arduino Mega 2560 + RAMPS 1.4
//  Change values here, nothing else needs editing.
//  Requires libraries: Adafruit NeoPixel, Servo (bundled with the IDE)
//
//  Every pin and timing below is copied from the test sketches that were
//  confirmed working on the real hardware (bartender_stepper.ino,
//  bartender_taps.ino, 4_servos.ino).
// ======================================================
#include <Arduino.h>

// The pins below only exist on the Mega. Stop with a clear message if the
// IDE is still set to another board (e.g. the old ESP32C3 Dev Module).
#if !defined(__AVR_ATmega2560__)
#error "Wrong board: select Tools > Board > Arduino AVR Boards > Arduino Mega or Mega 2560 (Processor: ATmega2560)"
#endif

#include <Adafruit_NeoPixel.h>
#include "types.h"

// ---------- Microstepping ----------
// All 3 jumpers fitted under every driver = 1/16.
// All positions below stay in FULL steps – the code scales them.
#define MICROSTEPS      16

// ---------- Stepper axes (RAMPS X, Y, Z sockets) ----------
// HOME_DIR = DIR level that moves TOWARD the endstop (flip if it runs away).
// CRUISE_US = delay between microsteps when cruising (smaller = faster).
// MAX_STEPS = travel from home in full steps.
// Endstop headers: switch between S and - (GND). Which header is which
// switch was found with setup_tests/endstop_test (2026-11-26).

// X axis (gantry) – RAMPS X socket, X-MIN endstop
#define X_STEP_PIN      54
#define X_DIR_PIN       55
#define X_EN_PIN        38
#define X_ENDSTOP_PIN   2       // X-MAX header (setup test 1, 2026-11-26)
#define X_HOME_DIR      HIGH    // setup test 2: DIR HIGH went toward the switch
#define X_CRUISE_US     300
#define X_MAX_STEPS     1600

// Y axis (gantry) – RAMPS Y socket, Y-MIN endstop
#define Y_STEP_PIN      60
#define Y_DIR_PIN       61
#define Y_EN_PIN        56
#define Y_ENDSTOP_PIN   15      // Y-MAX header (setup test 1, 2026-11-26)
#define Y_HOME_DIR      LOW     // setup test 2: DIR HIGH went away from the switch
#define Y_CRUISE_US     300
#define Y_MAX_STEPS     1650

// ---------- Dispensers (one stepper + endstop each) ----------
// DISPENSER_UNITS = how many rotating dispensers. Each one has 3 slots
// with its own tap motor under each slot. Taps are numbered across all
// dispensers: dispenser 1 = taps 1..3, dispenser 2 = taps 4..6, and so on.
// To add one: raise DISPENSER_UNITS and add one entry to every D_ array
// below and 3 entries to TAP_GANTRY_X/Y, TAP_IN1/IN2.
#define DISPENSER_UNITS 2
// Sockets from setup test 2, endstops from setup test 1 (2026-11-26).
//                                   disp 1 (Z socket)  disp 2 (E0 socket)
constexpr uint8_t D_STEP_PIN[]    = { 46,               26 };
constexpr uint8_t D_DIR_PIN[]     = { 48,               28 };
constexpr uint8_t D_EN_PIN[]      = { 62,               24 };
constexpr uint8_t D_ENDSTOP_PIN[] = { 3 /* X-MIN */,    14 /* Y-MIN */ };
constexpr uint8_t D_HOME_DIR[]    = { HIGH,             LOW };   // setup test 2
constexpr int     D_CRUISE_US[]   = { 400,              400 };
constexpr long    D_MAX_STEPS[]   = { 4000,             4000 };

// Drivers are enabled with EN LOW (A4988 / DRV8825 on RAMPS)
#define STEP_PULSE_US   5       // STEP high time
#define DIR_SETUP_US    10      // wait after changing DIR

// ---------- Ramp (same for every axis) ----------
#define RAMP_STEPS      400     // microsteps to speed up / slow down
#define START_US        1500    // delay per microstep at the start/end of a ramp

// ---------- Moves ----------
// false (default) = the dispenser moves first on its own, then X and Y move
//         together in a straight line (diagonal) and arrive together, with
//         the tested step timing and ramp on the axis that has further to go.
// true  = one axis at a time (dispenser, then X, then Y), like the sketch.
#define MOVE_ONE_AXIS_AT_A_TIME  false
// CONCURRENT_D_MOVE true (default, needs MOVE_ONE_AXIS_AT_A_TIME false):
//   the dispenser turns at the same time as the gantry moves. Each keeps
//   its own tested speed and ramp; whichever has further to go finishes
//   last. In MK chains the dispenser already turns to the NEXT tap while
//   the gantry goes to a servo. false = dispenser first, then the gantry.
#define CONCURRENT_D_MOVE        true

// ---------- Endstops ----------
// Normally-open switch to GND with internal pull-up -> reads LOW when pressed
#define ENDSTOP_PRESSED_LEVEL  LOW
// Switch must read pressed this many steps in a row before it counts
#define ENDSTOP_HITS           3

// ---------- Homing (all axes) ----------
#define HOME_ON_BOOT      true    // home everything and park the dispenser at power-up
#define HOME_FAST_US      600     // delay per microstep, first approach
#define HOME_SLOW_US      1500    // delay per microstep, second approach
#define HOME_BACKOFF      40      // full steps to back off after the first touch
#define HOME_OFFSET       5       // final position off the switch = position 0
#define HOME_MAX_STEPS    5000    // give up if switch not found within this

// ---------- Dispenser positions (full steps from that dispenser's home) ----------
// One row per dispenser: slot 1, slot 2, slot 3. Slot n sits over tap n
// of that dispenser.
constexpr int  DISPENSER_SLOTS = 3;
constexpr long DISPENSER_POSITIONS[DISPENSER_UNITS][DISPENSER_SLOTS] = {
  { 50, 570, 1110 },   // dispenser 1 (taps 1-3)
  { 50, 570, 1110 },   // dispenser 2 (taps 4-6), same build as dispenser 1
};
#define START_SLOT          2       // where every dispenser goes after homing
#define SETTLE_MS           1500    // pause after a dispenser move so liquid settles

// ---------- Stations: gantry X Y (full steps, same as "G x y") ----------
// Taps: gantry position under each tap. While pouring tap t, its dispenser
// turns to the slot over that tap (DISPENSER_POSITIONS above).
// From kk 2026-11-26: each dispenser turns over one spot, so all 3 of its
// taps share one gantry position.
constexpr long TAP_GANTRY_X[] = {  560,  560,  560,     // taps 1-3 (dispenser 1)
                                  1100, 1100, 1100 };   // taps 4-6 (dispenser 2)
constexpr long TAP_GANTRY_Y[] = {  600,  600,  600,     // dispenser 1 moved to y 600 (kk 2026-11-27)
                                   650,  650,  650 };
// Servos / liqueur dispensers
constexpr long SERVO_GANTRY_X[] = { 1540, 1070, 540, 50 };   // servo 1, 2, 3, 4
constexpr long SERVO_GANTRY_Y[] = { 1440, 1440, 1440, 1440 };
#define SERVO_SETTLE_MS     1000    // pause at a servo station before it runs

// Present position: where the finished drink is handed over, and where
// the robot waits when ready (after homing).
// Moved 2026-11-26 (was 1540, 10) so the gantry never has to pass under a
// dispenser to get there.
#define PRESENT_X           1540
#define PRESENT_Y           950
#define PRESENT_ON_BOOT     true    // after homing at power-up, go to PRESENT
#define DRINK_MAX_STEPS     10      // most stations in one MK drink

// ---------- Dispenser keep-out zones (gantry X Y, full steps) ----------
// With a glass on the gantry, the glass is too tall to pass under a
// dispenser. Each dispenser's footprint is a rectangle: x0,y0 = one corner,
// x1,y1 = the opposite corner (same units as "G x y"). Moves never enter a
// rectangle (+ KEEPOUT_MARGIN) and go around the corners instead. Tap
// stations must sit outside, at least KEEPOUT_MARGIN away (checked at boot).
// 2026-11-27: kk asked for plain rectangles instead of the measured arch.
// These are first guesses from the old arch, shifted by the tap spacing:
// each tap station is at least 50 steps outside its rectangle. Measure the real
// corners with G and edit; up to 4 rectangles.
constexpr long KEEPOUT_RECTS[][4] = {
  //  x0   y0    x1    y1
  {    0,   0,  630,  550 },   // dispenser 1 (taps 1-3 at 560,600)
  {  620,   0, 1170,  600 },   // dispenser 2 (taps 4-6 at 1100,650)
};
constexpr int KEEPOUT_RECT_COUNT = sizeof(KEEPOUT_RECTS) / sizeof(KEEPOUT_RECTS[0]);
#define KEEPOUT_ENABLED     true
#define KEEPOUT_MARGIN      30      // extra clearance around each rectangle

// ---------- Taps (3 DC motors per dispenser on dual H-bridges, RAMPS AUX-4) ----------
// IN1/IN2 per motor, plain on/off, no PWM. H-bridge GND to RAMPS GND.
// IN1 = open pin, IN2 = close pin. Wiring from kk + setup tests 3/3c
// (2026-11-26). Tap 1 of a dispenser = the slot nearest its switch.
// D16/D17 are now taps, so Serial2 is no longer free for the ESP bridge.
// The old D33-D18 link is gone (test 3c), so D33 is fine to use now.
//                              D1T1 D1T2 D1T3  D2T1 D2T2 D2T3
constexpr uint8_t TAP_IN1[] = { 23,  35,  39,   27,  17,  31 };   // open
constexpr uint8_t TAP_IN2[] = { 25,  37,  41,   29,  16,  33 };   // close
// 2026-11-27 MK test: T1/T3 opened the motor under the other end slot, so
// taps 1 and 3 of each dispenser were swapped to match the slot positions.
// Test 4: D2 T2 opens on D17 (swapped vs the H-bridge labels). D1 T2 on
// 35/37 did not move yet (wiring check pending).
constexpr int     TAP_COUNT = sizeof(TAP_IN1) / sizeof(TAP_IN1[0]);

// Every tap must sit under a dispenser slot, and every array must have one
// entry per dispenser / tap. These stop the build with a message if not.
static_assert(TAP_COUNT == DISPENSER_UNITS * DISPENSER_SLOTS, "TAP_IN1/IN2 need 3 taps per dispenser");
static_assert(sizeof(TAP_IN2) == sizeof(TAP_IN1), "TAP_IN1 and TAP_IN2 need the same count");
static_assert(sizeof(TAP_GANTRY_X) / sizeof(TAP_GANTRY_X[0]) == TAP_COUNT, "TAP_GANTRY_X needs one entry per tap");
static_assert(sizeof(TAP_GANTRY_Y) / sizeof(TAP_GANTRY_Y[0]) == TAP_COUNT, "TAP_GANTRY_Y needs one entry per tap");
static_assert(sizeof(D_STEP_PIN) == DISPENSER_UNITS && sizeof(D_DIR_PIN) == DISPENSER_UNITS &&
              sizeof(D_EN_PIN) == DISPENSER_UNITS && sizeof(D_ENDSTOP_PIN) == DISPENSER_UNITS &&
              sizeof(D_HOME_DIR) == DISPENSER_UNITS, "D_ pin arrays need one entry per dispenser");
static_assert(sizeof(D_CRUISE_US) / sizeof(D_CRUISE_US[0]) == DISPENSER_UNITS &&
              sizeof(D_MAX_STEPS) / sizeof(D_MAX_STEPS[0]) == DISPENSER_UNITS, "D_CRUISE_US / D_MAX_STEPS need one entry per dispenser");
#define TAP_OPEN_MS         300     // CW run = open
#define TAP_CLOSE_MS        350     // CCW run = close
#define TAP_STOP_MS         500     // rest before reversing
#define TAP_HOLD_MS         1000    // default time a tap stays open (T n)
#define TAP_HOLD_MAX_MS     60000
#define DEFAULT_POUR_MS     2000    // DL loop: time each tap stays open
// Tap flow, for pours by weight (MK T1:30G, TG 1 30):
//   grams = TAP_G_PER_S * hold seconds + TAP_G_OFFSET    (hold = T n ms)
// From kk's tap flow log 2026-11-28: 3 pours per tap at 1200 / 2400 / 3600 ms
//   T1 29 / 44.3 / 57 g   T2 12 / 24 / 37   T3 12 / 23 / 33
//   T4  8 / 18   / 24     T5 14 / 32 / 47   T6  9 / 20 / 30
constexpr float TAP_G_PER_S[]  = { 11.67, 10.42, 8.75, 6.67, 13.75, 8.75 };
constexpr float TAP_G_OFFSET[] = { 15.4,  -0.7,  1.7,  0.7,  -2.0,  -1.3 };
static_assert(sizeof(TAP_G_PER_S) / sizeof(TAP_G_PER_S[0]) == TAP_COUNT &&
              sizeof(TAP_G_OFFSET) / sizeof(TAP_G_OFFSET[0]) == TAP_COUNT, "TAP_G_PER_S / TAP_G_OFFSET need one entry per tap");
// Close all 3 taps at power-up (like the tap test sketch).
// Set to false while the Mega restarts during "Closing all taps":
// homing then runs straight away and the taps can be tested with TC / T n.
#define CLOSE_TAPS_ON_BOOT  false

// ---------- Servos (4 continuous-rotation, RAMPS servo header) ----------
// Signal + GND on the header, servo + from the servo step-down
// (not the RAMPS 5V pins), step-down GND to RAMPS GND.
// When not in use a servo is DISABLED (detached + pin LOW = no pulses, no creep).
constexpr uint8_t SERVO_PINS[]   = { 11, 6, 5, 4 };          // SER1..SER4
constexpr int     SERVO_STOP_US[] = { 1500, 1500, 1500, 1500 }; // adjust if one creeps
constexpr int     SERVO_COUNT    = sizeof(SERVO_PINS) / sizeof(SERVO_PINS[0]);
#define SERVO_SPEED_US      300     // 1500 +/- this (max useful ~500)
#define SERVO_RUN_MS        600     // test: time spinning each way
#define SERVO_PAUSE_MS      500     // test: stop between directions
#define SERVO_DWELL_MS      4000    // servo hold between forward and back (MK S1 default, SL loop); kk 2026-11-27
#define SERVO_RUN_MAX_MS    60000

// Burp: after each liqueur pour (forward, hold, back) the servo pumps the
// optic with a few short up/down strokes while the glass is still there, so
// an air bubble escapes and the shot chamber refills. Then it waits for the
// refill before the gantry moves on.
#define SERVO_BURP_COUNT          3     // strokes after each pour (0 = off)
#define SERVO_BURP_MS             250   // forward spin per stroke (a partial stroke)
#define SERVO_BURP_PAUSE_MS       150   // stop at the top and at the bottom of a stroke
#define SERVO_BURP_BACK_EXTRA_MS  30    // spin back a bit longer so it always ends fully down
#define SERVO_REFILL_WAIT_MS      1000  // wait after the burps before the glass leaves
#define SERVO_BURP_MAX_COUNT      20

// ---------- Chains (CG / CD / CA) ----------
#define CHAIN_MAX_STEPS     32      // most moves one chain can hold
#define CHAIN_DWELL_MS      500     // pause between moves (later: pour here)

// ---------- LEDs (WS2811) ----------
// One strip per dispenser, both 10 LEDs, GRB, LED 1 at the switch end
// (setup test 5, 2026-11-26):
//   dispenser 1 strip: data on D19 (Z-MAX S pin)
//   dispenser 2 strip: data on D18 (Z-MIN S pin)
// Both strips show the same effects (dispenser 2's is a mirror of 1's).
// Power the strips from their own supply (GND joined to RAMPS GND).
// The old D33-D18 link is gone (test 3c), so D18 is free for the LED.
// LED_ENABLED false = no strip pin is ever touched (LED effects skipped).
#define LED_ENABLED         true
#define LED_PIN             19      // dispenser 1 strip
#define LED2_ENABLED        true    // false = only the D19 strip
#define LED2_PIN            18      // dispenser 2 strip
constexpr int  LED_COUNT          = 10;   // per strip
constexpr bool LED_FIRST_IS_RIGHT = false; // LED 1 sits on the left (switch end)

// If colours come out wrong, try NEO_RGB or NEO_BRG
constexpr neoPixelType LED_TYPE = NEO_GRB + NEO_KHZ800;

constexpr uint8_t LED_BRIGHTNESS = 80;     // 0–255

constexpr Rgb COLOR_HOMING     = { 255, 0,   0 };  // solid while homing, and after an error
constexpr Rgb COLOR_START_MOVE = { 0,   255, 0 };  // chase on the first move after homing
constexpr Rgb COLOR_MOVE       = { 0,   255, 0 };  // chase while the dispenser moves
constexpr Rgb COLOR_SAME_SLOT  = { 0,   255, 0 };  // chase-to-centre when already there
constexpr Rgb COLOR_IDLE       = { 178, 10,250 };  // shown when nothing is happening
constexpr Rgb COLOR_DL_MOVE    = { 255, 120, 0 };  // DL loop: amber chase while the dispenser moves
constexpr Rgb COLOR_DL_POUR    = { 0,   255, 0 };  // DL loop: green while a tap pours
constexpr Rgb COLOR_SERVO      = { 0,   0, 255 };  // SL loop: blue while a servo runs
constexpr Rgb COLOR_PRESENT    = { 255, 80,  0 };  // drink ready: orange chase to the centre

// Gantry chase (only the gantry moving): dots 1, 2, 3 of "123-------"
constexpr Rgb COLOR_GANTRY_1   = { 0,   0,   255 };
constexpr Rgb COLOR_GANTRY_2   = { 0,   120, 255 };
constexpr Rgb COLOR_GANTRY_3   = { 0,   255, 255 };

constexpr unsigned long CHASE_FRAME_MS  = 60;  // time per dispenser chase frame
constexpr unsigned long GANTRY_FRAME_MS = 60;  // time per gantry chase frame
constexpr unsigned long CENTER_FRAME_MS = 70;  // time per chase-to-centre frame
constexpr int           CENTER_CHASE_CYCLES = 2;
constexpr int           PRESENT_CHASE_CYCLES = 3;  // 3 x 8 frames x 70 ms = about 1.7 s

// ---------- Serial ----------
// ---------- Idle mode ----------
// Idle = all steppers off (drivers disabled), taps off, servos off; the LEDs
// stay on and slowly "breathe" in the idle colour. Any move wakes it up.
// Entered with IDLE, or by itself after IDLE_TIMEOUT_MS without a command
// (0 = never by itself). Never during a drink, a loop or homing.
#define IDLE_TIMEOUT_MS     60000
// With the drivers off the gantry can be pushed by hand. false = keep the
// homed position and trust it after waking; true = home again before the
// first move after idle (safer if someone may move it).
#define IDLE_REHOME_ON_WAKE false
constexpr unsigned long BREATHE_PERIOD_MS = 3000;  // one slow in-out of the idle glow

#define SERIAL_BAUD         115200

// ---------- Fan (RAMPS D9 MOSFET output) ----------
// On whenever the stepper drivers are on; off FAN_OFF_DELAY_MS after they
// are switched off (idle / OFF / stop). The fan must match the RAMPS input
// voltage (12 V supply = 12 V fan).
#define FAN_ENABLED         true
#define FAN_PIN             9
#define FAN_SPEED           255     // 0..255 (PWM); 255 = full
#define FAN_OFF_DELAY_MS    30000

// ---------- Button (front of the robot) ----------
// Push button between D32 (AUX-4, next to GND) and GND, internal pull-up.
// The firmware handles it (Button.h); the app only hears about it:
//   idle: triple press runs DEMO ("EVENT DEMO"); 1 or 2 presses do nothing
//   pouring (MK): press = stop this ingredient now, next one
//                 ("EVENT SKIP T4 2310" = tap 4 stopped after 2310 ms hold)
//   long press during a drink = abort, glass to the front ("EVENT ABORT")
//   DEMO running: any press stops the show after the current move
#define BUTTON_ENABLED      true
#define BUTTON_PIN          32      // AUX-4, next to its GND pin
#define BUTTON_DEBOUNCE_MS  30
#define BUTTON_GAP_MS       450     // a press later than this after the last one starts a new count
#define BUTTON_MAX_PRESSES  3
#define BUTTON_LONG_MS      1500    // held this long during a drink = abort

// ---------- Demo show (DEMO command) ----------
// No taps or servos: both dispensers spin through their slots while the
// gantry tours the points below (routed around the keep-out zone), with a
// rainbow on the LEDs; then back to the present position and idle colour.
// Any key stops it after the current move, X stops a move at once.
constexpr long DEMO_POINTS[][2] = {
  { 1540, 1440 }, { 1070, 1440 }, { 540, 1440 }, { 1100, 650 },
  { 560, 600 }, { 1100, 1050 }, { 1540, 950 },
};
#define DEMO_ROUNDS         1       // times through the list
#define DEMO_PAUSE_MS       300     // between moves (lights keep running)

// ---------- BLE bridge (ESP32-C3 on I2C: SDA = D20, SCL = D21) ----------
// The Android app talks BLE to the ESP32-C3 (BartenderBridge.ino), which is
// an I2C slave. Commands from the app work exactly like the Serial Monitor,
// and all output goes to both. Status lines for apps: "STATUS ...",
// "DONE <cmd>", "ERR <cmd> <reason>"; the command ST prints the status line.
// Needs a 5V<->3.3V level shifter on SDA/SCL (the Mega pulls them to 5 V).
#define BRIDGE_ENABLED      true
#define BRIDGE_I2C_ADDR     0x42
#define BRIDGE_I2C_HZ       400000  // drop to 100000 if the bridge drops out
#define BRIDGE_POLL_MS      50      // how often the app input is fetched
#define BRIDGE_SDA_PIN      20      // reserved (Mega SDA)
#define BRIDGE_SCL_PIN      21      // reserved (Mega SCL)
// Sending X (on its own) during a move or homing stops everything and
// turns the motors off, like the stepper test sketch.
#define STOP_CHAR           'X'

// USB + BLE bridge as one port for all our code (see dual_serial.h).
// Keep this at the very end of config.h.
#include "dual_serial.h"
#define Serial dualSerial
