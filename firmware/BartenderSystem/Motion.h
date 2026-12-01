#pragma once
#include <Arduino.h>
#include "config.h"

// Target / position of every dispenser, full steps from its home.
// v[0] = dispenser 1, v[1] = dispenser 2, ...
struct DPos {
  long v[DISPENSER_UNITS];
  bool operator==(const DPos& o) const {
    for (int i = 0; i < DISPENSER_UNITS; i++) {
      if (v[i] != o.v[i]) return false;
    }
    return true;
  }
  bool operator!=(const DPos& o) const { return !(*this == o); }
};

// Called continuously while a move runs, with which parts are still moving.
// Keep it short (LED frames): the motors only step between calls.
typedef void (*MoveCallback)(bool gantryMoving, bool dispenserMoving);

// Call once in setup()
void motionInit();

// Drivers on/off (every EN pin; off = motors free, homing is lost)
void motorsEnable(bool on);

// Idle: drivers off but the homed position is kept. The next move turns
// them back on (with a 50 ms wait) by itself.
void motorsIdle();

// Homing – switch is at position 0 of each axis.
// Order: every dispenser (1, 2, ...), then X, then Y
bool homeAll();

// Move gantry and all dispensers together (all must be homed). Full steps;
// targets are clamped to 0..MAX_STEPS. Stops if an endstop is hit, or if
// STOP_CHAR is received (motors off).
bool moveAll(long x, long y, const DPos& d, MoveCallback onMove = nullptr);

// Fan follows the drivers (see FAN_* in config.h). Call fanUpdate() often
// (loop): it turns the fan off FAN_OFF_DELAY_MS after the drivers went off.
void fanUpdate();
bool fanIsOn();

// True if the last homing/move was stopped with STOP_CHAR
bool motionStopped();

// Info (full steps)
long getX();
long getY();
long getD(int unit);   // unit 0 = dispenser 1
DPos getDAll();
bool isHomed();
void printStatus();

// One line: "switches X=open Y=open D1=PRESSED D2=open"
void printSwitches();

// Print every switch change for ms milliseconds (or until a key is sent)
void endstopMonitor(unsigned long ms);
