#pragma once
#include <Arduino.h>

// Front button (BUTTON_PIN to GND, pull-up), read by polling.
// buttonUpdate() must run often (every few ms): loop(), the move callback
// and every wait during a drink call it. The other calls only read or
// clear what it saw.
//
// What the button does (kk, live demo report 2026-12-01):
//   idle           triple press = DEMO show; single/double press = nothing
//   pouring        press = stop this ingredient now, go to the next one
//                  long press = abort the drink (glass to the front)
//   gantry moving  press ignored; long press = abort once the move ends
//   DEMO running   any press = stop the show after the current move

void buttonInit();
void buttonUpdate();

bool buttonIsDown();

// A new press since the last buttonClear() / buttonTakePress()
bool buttonTakePress();

// Held for BUTTON_LONG_MS (latched until buttonClear())
bool buttonLongPress();

// Idle press count: n quick presses, returned once BUTTON_GAP_MS after
// the last release (0 = nothing ready). A long press is never counted.
int buttonTakeCount();

// Forget presses, the count and the long-press latch
void buttonClear();

// delay(ms) that keeps reading the button
void buttonDelay(unsigned long ms);

// Wait up to ms; ends early on a new press or a long press.
// Returns true if it ended early.
bool buttonHold(unsigned long ms);

// While the button stays down: wait for release or a long press.
// Returns true if it became a long press.
bool buttonWaitRelease();
