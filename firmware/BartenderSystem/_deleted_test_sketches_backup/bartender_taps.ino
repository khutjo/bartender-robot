// =====================================================================
//  Bartender – 3 dispenser (tap) DC motor test, Mega + RAMPS
//  Motors on dual H-bridges, IN1/IN2 per motor. Plain on/off, no PWM.
//  Uses your calibration: open = CW 300 ms, close = CCW 350 ms,
//  500 ms stop before reversing. All taps close on boot.
//
//  Runs by itself: taps 1, 2, 3 open/close in turn, over and over.
//  Serial 115200:
//    1-3 = repeat just that tap            A = all three in turn (default)
//    S   = stop                            C = close all and stop
//    T <ms> = hold-open time
//  Wiring: H-bridge GND to RAMPS GND. Pins are on the RAMPS AUX-4
//  header (the long 2x18 one): check a RAMPS 1.4 AUX pinout for positions.
// =====================================================================
const int IN1[3] = {23, 27, 16};   // motor 1, 2, 3
const int IN2[3] = {25, 29, 17};

const int OPEN_MS  = 300;          // CW run = open
const int CLOSE_MS = 350;          // CCW run = close
const int STOP_MS  = 500;          // rest before reversing
unsigned long holdMs = 1000;       // how long the tap stays open in the test

void motorOff(int m) { digitalWrite(IN1[m], LOW);  digitalWrite(IN2[m], LOW); }
void motorCW(int m)  { digitalWrite(IN2[m], LOW);  digitalWrite(IN1[m], HIGH); }
void motorCCW(int m) { digitalWrite(IN1[m], LOW);  digitalWrite(IN2[m], HIGH); }

void closeTap(int m) {
  motorCCW(m); delay(CLOSE_MS); motorOff(m);
}

void testTap(int m) {
  Serial.print(F("Tap ")); Serial.print(m + 1); Serial.println(F(": open"));
  motorCW(m); delay(OPEN_MS); motorOff(m);
  delay(max((unsigned long)STOP_MS, holdMs));
  Serial.print(F("Tap ")); Serial.print(m + 1); Serial.println(F(": close"));
  closeTap(m);
  delay(STOP_MS);
}

void closeAll() {
  Serial.println(F("Closing all taps"));
  for (int m = 0; m < 3; m++) { closeTap(m); delay(STOP_MS); }
}

void setup() {
  for (int m = 0; m < 3; m++) {
    pinMode(IN1[m], OUTPUT); pinMode(IN2[m], OUTPUT); motorOff(m);
  }
  Serial.begin(115200);
  delay(500);
  Serial.println(F("\nTap motor test. Cycling all taps. Send 1-3, A, S, C or T <ms>."));
  closeAll();
}

char mode = 'A';   // runs on its own like the servo test

// Read a command. Returns true if one arrived.
bool readCommand() {
  bool got = false;
  while (Serial.available()) {
    char c = toupper(Serial.read());
    if (c == 'A' || c == 'S' || (c >= '1' && c <= '3')) {
      mode = c; got = true;
      Serial.print(F("Mode ")); Serial.println(c);
    } else if (c == 'C') { closeAll(); mode = 'S'; got = true; }
    else if (c == 'T') {
      long v = Serial.parseInt();
      if (v >= 0 && v <= 60000) { holdMs = v; Serial.print(F("Hold open ")); Serial.print(holdMs); Serial.println(F(" ms")); }
    }
  }
  return got;
}

void loop() {
  readCommand();
  if (mode == 'S') return;                      // stopped, waiting for a command
  if (mode == 'A') { for (int m = 0; m < 3 && mode == 'A'; m++) { testTap(m); readCommand(); } }
  else testTap(mode - '1');
  readCommand();
  delay(1000);                                   // gap before the next cycle
}
