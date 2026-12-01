#pragma once
#include <Arduino.h>

// Dispenser keep-out zones (see KEEPOUT_RECTS in config.h).
// With a glass on the gantry, the gantry must not pass under a dispenser.
// Each dispenser is a rectangle; moves that would cross one are routed
// around its corners, KEEPOUT_MARGIN outside it.

constexpr int ROUTE_MAX_POINTS = 16;

// True if (x, y) is in a zone (inside a rectangle + half the margin)
bool keepoutInside(long x, long y);

// Steps from the nearest rectangle to (x, y): positive = outside,
// negative = under a dispenser.
long keepoutClearance(long x, long y);

// Waypoints for a gantry move from (x0, y0) to (x1, y1), ending with the
// target itself. A start inside the zone (e.g. right after homing) is
// allowed: the route leaves the zone and never goes back in. Returns the
// number of points, or -1 if the target is in the zone or no route exists.
// With KEEPOUT_ENABLED false it is just the target.
int planRoute(long x0, long y0, long x1, long y1, long* wx, long* wy);

// Boot check: warn about any station (tap, servo, present) in the zone
void keepoutCheckStations();

// Print the zone settings (KZ command)
void keepoutPrint();
