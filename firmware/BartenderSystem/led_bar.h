#pragma once
#include <Adafruit_NeoPixel.h>
#include "config.h"

class LedBar {
public:
  LedBar();

  void begin();
  void fill(const Rgb& color);
  void clear();

  void startChase(Direction toward, const Rgb& color);  // runs until stop()
  void startGantryChase();                               // runs until stop()
  void startCenterChase(const Rgb& color, int cycles);  // stops by itself
  void startBreathe(const Rgb& color);                   // slow glow, until changed
  void startRainbow();                                   // demo show, until changed
  bool isRainbow() const { return mode_ == Mode::Rainbow; }
  void stop();                                           // show COLOR_IDLE

  bool update();            // draws the next frame if due; true if it drew one
  bool isAnimating() const;
  bool isGantryChase() const { return mode_ == Mode::Gantry; }

private:
  enum class Mode { Static, Chase, Gantry, Center, Breathe, Rainbow };

  void drawFrame();
  void drawGantryFrame();
  int  toIndex(int fromLeft) const;
  int  centerPeriod() const;
  int  gantryPeriod() const;
  uint32_t toColor(const Rgb& c);
  void show();   // send the frame to both strips

  Adafruit_NeoPixel strip_;    // dispenser 1 (LED_PIN); all drawing goes here
  Adafruit_NeoPixel strip2_;   // dispenser 2 (LED2_PIN); copy of strip_
  Mode      mode_   = Mode::Static;
  Direction toward_ = Direction::Right;
  Rgb       color_  = { 0, 0, 0 };
  int       frame_  = 0;
  int       totalFrames_ = 0;
  unsigned long lastFrameMs_ = 0;
};
