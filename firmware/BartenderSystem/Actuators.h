#pragma once
#include <Arduino.h>

// Taps (DC motors on H-bridges) and continuous-rotation servos.
// Timings and attach/detach behaviour are the same as the tested
// bartender_taps.ino and 4_servos.ino sketches. Tap and servo numbers
// are 1-based like the serial commands.

// Call once in setup(): taps off, servos disabled
void actuatorsInit();

// Close one tap (CCW for TAP_CLOSE_MS) / all taps (with TAP_STOP_MS between)
void tapClose(int tap);
void tapsCloseAll();

// Open tap, hold it open holdMs (at least TAP_STOP_MS), close, rest TAP_STOP_MS.
// stopOnButton: a button press (or long press) ends the hold early.
// Returns how long the tap was held open (ms, after the open stroke).
unsigned long tapPour(int tap, unsigned long holdMs, bool stopOnButton = false);

// All tap motors off (no movement, tap stays where it is)
void tapsOff();

// Servo test cycle: forward SERVO_RUN_MS, stop SERVO_PAUSE_MS, reverse
// SERVO_RUN_MS, then disable
void servoTest(int servo);

// Spin for |ms| (ms > 0 forward, ms < 0 reverse), then disable
// stopOnKey false = always runs the full time (used by the SL loop)
void servoRun(int servo, long ms, bool stopOnKey = true);

// Burp: count short strokes (forward ms, pause, back ms + extra, pause),
// then disable. A key press stops after the current stroke is back down.
// Returns false if stopped by a key (the key is left unread).
bool servoBurp(int servo, int count, unsigned long ms);

// Detach + pin LOW = no pulses, so it can't creep
void servoDisable(int servo);
void servosDisableAll();
