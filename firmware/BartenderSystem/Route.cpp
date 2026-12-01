#include <math.h>
#include "config.h"
#include "Route.h"
#include "log.h"

// Keep-out rectangles, normalised so x0 < x1 and y0 < y1
static_assert(KEEPOUT_RECT_COUNT >= 1 && KEEPOUT_RECT_COUNT <= 4, "KEEPOUT_RECTS: 1..4 rectangles");
static const int MAX_V = 4 * 4;   // waypoints: 4 corners per rectangle
static float Rx0[KEEPOUT_RECT_COUNT], Ry0[KEEPOUT_RECT_COUNT];
static float Rx1[KEEPOUT_RECT_COUNT], Ry1[KEEPOUT_RECT_COUNT];
static bool built = false;

static const float HALF_MARGIN = KEEPOUT_MARGIN / 2.0f;
static const float SAMPLE_STEP = 8.0f;   // segment check every 8 steps

static void build() {
    if (built) {
        return;
    }
    for (int r = 0; r < KEEPOUT_RECT_COUNT; r++) {
        Rx0[r] = min(KEEPOUT_RECTS[r][0], KEEPOUT_RECTS[r][2]);
        Rx1[r] = max(KEEPOUT_RECTS[r][0], KEEPOUT_RECTS[r][2]);
        Ry0[r] = min(KEEPOUT_RECTS[r][1], KEEPOUT_RECTS[r][3]);
        Ry1[r] = max(KEEPOUT_RECTS[r][1], KEEPOUT_RECTS[r][3]);
    }
    built = true;
}

// Inside any rectangle grown by half the margin
static bool insideF(float x, float y) {
    for (int r = 0; r < KEEPOUT_RECT_COUNT; r++) {
        if (x > Rx0[r] - HALF_MARGIN && x < Rx1[r] + HALF_MARGIN &&
            y > Ry0[r] - HALF_MARGIN && y < Ry1[r] + HALF_MARGIN) {
            return true;
        }
    }
    return false;
}

bool keepoutInside(long x, long y) {
    if (!KEEPOUT_ENABLED) {
        return false;
    }
    build();
    return insideF(x, y);
}

// Distance to the nearest rectangle: positive outside, negative inside
long keepoutClearance(long x, long y) {
    build();
    float best = 1e9f;
    for (int r = 0; r < KEEPOUT_RECT_COUNT; r++) {
        const float dx = max(max(Rx0[r] - x, (float)x - Rx1[r]), 0.0f);
        const float dy = max(max(Ry0[r] - y, (float)y - Ry1[r]), 0.0f);
        float d;
        if (dx == 0 && dy == 0) {   // inside: minus the distance to the nearest edge
            d = -min(min(x - Rx0[r], Rx1[r] - x), min(y - Ry0[r], Ry1[r] - y));
        } else {
            d = sqrtf(dx * dx + dy * dy);
        }
        best = min(best, d);
    }
    return lroundf(best);
}

// Is the straight line clear of the zone? With startInside, the part before
// the line first leaves the zone is allowed, but it must not go back in.
static bool segClear(float ax, float ay, float bx, float by, bool startInside) {
    const float len = sqrtf((bx - ax) * (bx - ax) + (by - ay) * (by - ay));
    const int n = (int)ceilf(len / SAMPLE_STEP);
    bool out = !startInside;
    for (int k = 0; k <= n; k++) {
        const float t = n > 0 ? (float)k / n : 1.0f;
        const bool in = insideF(ax + (bx - ax) * t, ay + (by - ay) * t);
        if (!out) {
            if (!in) out = true;
            continue;
        }
        if (in) {
            return false;
        }
    }
    return true;
}

// Waypoint i: corner (i % 4) of rectangle (i / 4), KEEPOUT_MARGIN outside it
static void offsetVertex(int i, float& x, float& y) {
    const int r = i / 4, c = i % 4;
    x = (c == 0 || c == 3) ? Rx0[r] - KEEPOUT_MARGIN : Rx1[r] + KEEPOUT_MARGIN;
    y = (c < 2) ? Ry0[r] - KEEPOUT_MARGIN : Ry1[r] + KEEPOUT_MARGIN;
}

// Corner waypoints off the machine can't be used
static bool reachable(float x, float y) {
    return x >= 0 && y >= 0 && x <= X_MAX_STEPS && y <= Y_MAX_STEPS;
}

int planRoute(long x0, long y0, long x1, long y1, long* wx, long* wy) {
    if (!KEEPOUT_ENABLED) {
        wx[0] = x1; wy[0] = y1;
        return 1;
    }
    build();
    if (insideF(x1, y1)) {
        return -1;   // target under the dispenser
    }
    const bool startInside = insideF(x0, y0);
    if (segClear(x0, y0, x1, y1, startInside)) {
        wx[0] = x1; wy[0] = y1;
        return 1;
    }

    // Shortest path over: 0 = start, 1 = target, 2.. = rectangle corners
    const int nV = 4 * KEEPOUT_RECT_COUNT;
    const int N = 2 + nV;
    float px[2 + MAX_V], py[2 + MAX_V], dist[2 + MAX_V];
    int prev[2 + MAX_V];
    bool done[2 + MAX_V];
    px[0] = x0; py[0] = y0;
    px[1] = x1; py[1] = y1;
    for (int i = 0; i < nV; i++) {
        offsetVertex(i, px[2 + i], py[2 + i]);
    }
    for (int i = 0; i < N; i++) {
        dist[i] = 1e30f; prev[i] = -1; done[i] = false;
    }
    dist[0] = 0;
    for (int it = 0; it < N; it++) {
        int u = -1;
        for (int i = 0; i < N; i++) {
            if (!done[i] && (u < 0 || dist[i] < dist[u])) u = i;
        }
        if (u < 0 || dist[u] >= 1e30f) break;
        if (u == 1) break;
        done[u] = true;
        for (int v = 0; v < N; v++) {
            if (done[v] || v == u) continue;
            if (v >= 2 && (insideF(px[v], py[v]) || !reachable(px[v], py[v]))) continue;
            const float dx = px[v] - px[u], dy = py[v] - py[u];
            const float w = sqrtf(dx * dx + dy * dy);
            if (dist[u] + w >= dist[v]) continue;
            if (!segClear(px[u], py[u], px[v], py[v], u == 0 && startInside)) continue;
            dist[v] = dist[u] + w;
            prev[v] = u;
        }
    }
    if (prev[1] < 0) {
        return -1;
    }
    // Walk back from the target, then reverse (start not included)
    int chain[2 + MAX_V];
    int n = 0;
    for (int v = 1; v != 0 && n < 2 + MAX_V; v = prev[v]) {
        chain[n++] = v;
    }
    if (n > ROUTE_MAX_POINTS) {
        return -1;
    }
    for (int i = 0; i < n; i++) {
        const int v = chain[n - 1 - i];
        wx[i] = lroundf(px[v]);
        wy[i] = lroundf(py[v]);
    }
    return n;
}

static void checkStation(const __FlashStringHelper* what, int n, long x, long y) {
    const long c = keepoutClearance(x, y);
    if (c < KEEPOUT_MARGIN) {
        Serial.print(F("boot: WARNING "));
        Serial.print(what);
        LOGF(" %d at %ld,%ld is %s the dispenser keep-out zone (clearance %ld, need %d)\n",
             n, x, y, c < HALF_MARGIN ? "INSIDE" : "too close to", c, KEEPOUT_MARGIN);
    }
}

void keepoutCheckStations() {
    if (!KEEPOUT_ENABLED) {
        return;
    }
    build();
    for (int i = 0; i < TAP_COUNT; i++) {
        checkStation(F("tap"), i + 1, TAP_GANTRY_X[i], TAP_GANTRY_Y[i]);
    }
    for (int i = 0; i < SERVO_COUNT; i++) {
        checkStation(F("servo"), i + 1, SERVO_GANTRY_X[i], SERVO_GANTRY_Y[i]);
    }
    checkStation(F("present position"), 1, PRESENT_X, PRESENT_Y);
    Serial.print(F("boot: keep-out stations checked, tap clearance"));
    for (int i = 0; i < TAP_COUNT; i++) {
        LOGF(" %s%ld", i ? "/ " : "", keepoutClearance(TAP_GANTRY_X[i], TAP_GANTRY_Y[i]));
    }
    Serial.println(F(" steps"));
}

void keepoutPrint() {
    build();
    LOGF("Keep-out rectangles (dispensers): %s, margin %d\n", KEEPOUT_ENABLED ? "ON" : "OFF", KEEPOUT_MARGIN);
    for (int r = 0; r < KEEPOUT_RECT_COUNT; r++) {
        LOGF("  %d: x %ld..%ld  y %ld..%ld\n", r + 1, lroundf(Rx0[r]), lroundf(Rx1[r]),
             lroundf(Ry0[r]), lroundf(Ry1[r]));
    }
}
