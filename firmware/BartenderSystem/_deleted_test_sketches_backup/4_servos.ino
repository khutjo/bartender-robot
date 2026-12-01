// =====================================================================
//  Bartender – 4 continuous-rotation servo test (Mega + RAMPS servo header)
//  Each servo in turn: spin one way, stop, spin the other way, then
//  DISABLE (detach + pin LOW = no pulses, so it can't creep).
//
//  Serial 115200: send 1-4 to test one servo, A for all in turn (default),
//  S to stop and disable everything.
//  Wiring: signal + GND on the RAMPS servo header, servo + from the
//  servo step-down (not the RAMPS 5V pins), step-down GND to RAMPS GND.
// =====================================================================
#include <Servo.h>
 
const int SERVO_PINS[4] = {11, 6, 5, 4};   // RAMPS SER1..SER4
 
// Pulse widths in microseconds. 1500 is roughly "stop" on most CR servos;
// further from 1500 = faster. Adjust STOP_US per servo if one creeps.
const int STOP_US[4] = {1500, 1500, 1500, 1500};
const int SPEED_US   = 300;      // 1500 +/- this (max useful ~500)
const unsigned long RUN_MS   = 600;    // time spinning each way
const unsigned long PAUSE_MS = 500;    // stop between directions
 
Servo servos[4];
char mode = 'A';
 
bool readCommand() {
  bool got = false;
  while (Serial.available()) {
    char c = toupper(Serial.read());
    if (c == 'A' || (c >= '1' && c <= '4') || c == 'S') {
      mode = c; got = true;
      Serial.print(F("Mode ")); Serial.println(c);
    }
  }
  return got;
}
 
void disableServo(int i) {
  servos[i].detach();
  pinMode(SERVO_PINS[i], OUTPUT);
  digitalWrite(SERVO_PINS[i], LOW);     // no pulses = servo idle
}
 
// Wait up to ms, returning early (true) if a new command arrives
bool waitOrCmd(unsigned long ms) {
  unsigned long t = millis();
  while (millis() - t < ms) if (readCommand()) return true;
  return false;
}
 
void testServo(int i) {
  Serial.print(F("Servo ")); Serial.print(i + 1); Serial.println(F(": forward"));
  servos[i].attach(SERVO_PINS[i]);
  servos[i].writeMicroseconds(STOP_US[i] + SPEED_US);
  if (waitOrCmd(RUN_MS)) { disableServo(i); return; }
 
  servos[i].writeMicroseconds(STOP_US[i]);
  if (waitOrCmd(PAUSE_MS)) { disableServo(i); return; }
 
  Serial.print(F("Servo ")); Serial.print(i + 1); Serial.println(F(": reverse"));
  servos[i].writeMicroseconds(STOP_US[i] - SPEED_US);
  if (waitOrCmd(RUN_MS)) { disableServo(i); return; }
 
  disableServo(i);
  Serial.print(F("Servo ")); Serial.print(i + 1); Serial.println(F(": disabled"));
  waitOrCmd(PAUSE_MS);
}
 
void setup() {
  Serial.begin(115200);
  for (int i = 0; i < 4; i++) disableServo(i);
  delay(500);
  Serial.println(F("\nCR servo test. Send 1-4, A (all) or S (stop)."));
}
 
void loop() {
  readCommand();
  if (mode == 'S') return;               // all disabled, wait for a command
  if (mode == 'A') { for (int i = 0; i < 4 && mode == 'A'; i++) testServo(i); }
  else testServo(mode - '1');
}
 
 