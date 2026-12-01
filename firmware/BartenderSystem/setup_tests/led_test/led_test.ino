/*
 * Bartender setup test 5: LED STRIPS (one per dispenser)
 * Board: Arduino Mega 2560 + RAMPS 1.4
 * Serial Monitor: 115200, "Newline"
 * Library: Adafruit NeoPixel
 *
 * Strips: dispenser 1 on D19 (Z-MAX S pin), dispenser 2 on D18 (Z-MIN S pin).
 * For each strip:
 *   1. whole strip red, then green, then blue (1 s each) -> are the colours right?
 *   2. LEDs light one at a time from LED 1 -> how many lit, and which end
 *      lit first (the end nearest the dispenser's switch, or the far end)?
 * Then it prints a block to paste.
 *
 * MAX_LEDS is set high (30): extra pixels past the end of the strip are
 * simply not there, so counting what lights tells us the real length.
 * Stepper drivers off, taps and servos off. White is kept dim.
 */

#include <Adafruit_NeoPixel.h>

#if !defined(__AVR_ATmega2560__)
#error "Select Tools > Board > Arduino Mega or Mega 2560"
#endif

#define MAX_LEDS    30
#define BRIGHTNESS  60
#define STEP_MS     250   // per LED in the count chase

const uint8_t STRIP_PIN[] = {19, 18};
const char* const STRIP_NAME[] = {"Dispenser 1 (D19)", "Dispenser 2 (D18)"};
const int NS = 2;

const uint8_t STEPPER_EN[] = {38, 56, 62, 24, 30};
const uint8_t LOW_PINS[]   = {23, 25, 27, 29, 31, 33, 35, 37, 39, 41, 16, 17,  // taps
                              11, 6, 5, 4};                                    // servos

Adafruit_NeoPixel strip(MAX_LEDS, 19, NEO_GRB + NEO_KHZ800);

char colours[NS][20];
char count[NS][12];
char firstEnd[NS][24];

void flushInput() {
  delay(20);
  while (Serial.available()) Serial.read();
}

String readLine() {
  while (!Serial.available()) {}
  String l = Serial.readStringUntil('\n');
  l.trim();
  l.toUpperCase();
  flushInput();
  return l;
}

void fill(uint8_t r, uint8_t g, uint8_t b) {
  for (int i = 0; i < MAX_LEDS; i++) strip.setPixelColor(i, r, g, b);
  strip.show();
}

void setup() {
  for (uint8_t p : STEPPER_EN) { pinMode(p, OUTPUT); digitalWrite(p, HIGH); }
  for (uint8_t p : LOW_PINS)   { pinMode(p, OUTPUT); digitalWrite(p, LOW); }
  for (uint8_t p : STRIP_PIN)  { pinMode(p, OUTPUT); digitalWrite(p, LOW); }

  Serial.begin(115200);
  delay(300);
  Serial.println();
  Serial.println(F("=== Bartender setup test 5: LED STRIPS ==="));

  for (int s = 0; s < NS; s++) {
    strcpy(colours[s], "skipped");
    strcpy(count[s], "-");
    strcpy(firstEnd[s], "-");
    Serial.println();
    Serial.print(STRIP_NAME[s]);
    Serial.println(F(": send Enter to test it (K = skip)"));
    if (readLine() == "K") continue;

    strip.setPin(STRIP_PIN[s]);
    strip.begin();
    strip.setBrightness(BRIGHTNESS);
    strip.clear();
    strip.show();

    String l;
    while (true) {
      Serial.println(F("  red..."));   fill(255, 0, 0);   delay(1000);
      Serial.println(F("  green...")); fill(0, 255, 0);   delay(1000);
      Serial.println(F("  blue..."));  fill(0, 0, 255);   delay(1000);
      strip.clear(); strip.show();
      Serial.println(F("  Did you see RED, GREEN, BLUE in that order?  Y / N = wrong colours (type what you saw) / 0 = nothing lit / R = again"));
      l = readLine();
      if (l != "R") break;
    }
    if (l == "Y" || l == "") strcpy(colours[s], "OK (GRB)");
    else if (l == "0") strcpy(colours[s], "NOTHING LIT");
    else snprintf(colours[s], sizeof(colours[s]), "saw: %s", l.c_str());

    if (l == "0") {
      Serial.println(F("  nothing lit: check 5V/GND to the strip, GND joined to RAMPS GND, data into DIN end"));
      continue;
    }

    while (true) {
      Serial.println(F("  counting: LEDs light one at a time from LED 1 (green, stays on)..."));
      strip.clear();
      for (int i = 0; i < MAX_LEDS; i++) {
        strip.setPixelColor(i, 0, 200, 0);
        strip.show();
        delay(STEP_MS);
      }
      delay(1000);
      strip.clear(); strip.show();
      Serial.println(F("  How many LEDs lit? (number, R = again)"));
      l = readLine();
      if (l != "R") break;
    }
    snprintf(count[s], sizeof(count[s]), "%s", l.c_str());
    Serial.println(F("  Which end lit first?  S = end nearest the dispenser's switch,  F = far end,  L = left,  RT = right"));
    l = readLine();
    if (l == "S") strcpy(firstEnd[s], "switch end");
    else if (l == "F") strcpy(firstEnd[s], "far end");
    else if (l == "L") strcpy(firstEnd[s], "left");
    else if (l == "RT") strcpy(firstEnd[s], "right");
    else snprintf(firstEnd[s], sizeof(firstEnd[s]), "%s", l.c_str());
  }
  strip.clear();
  strip.show();

  Serial.println();
  Serial.println(F("=== PASTE FROM HERE ==="));
  Serial.println(F("LED TEST"));
  for (int s = 0; s < NS; s++) {
    Serial.print(STRIP_NAME[s]);
    Serial.print(F(": colours "));
    Serial.print(colours[s]);
    Serial.print(F(", LEDs "));
    Serial.print(count[s]);
    Serial.print(F(", LED 1 at "));
    Serial.println(firstEnd[s]);
  }
  Serial.println(F("=== END ==="));
}

void loop() {}
