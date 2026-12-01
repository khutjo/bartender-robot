#include "led_bar.h"

#include <string.h>

LedBar::LedBar() : strip_(LED_COUNT, LED_PIN, LED_TYPE), strip2_(LED_COUNT, LED2_PIN, LED_TYPE) {
}

// Same pixels on both strips: copy the (already brightness-scaled) buffer
void LedBar::show() {
  if (!LED_ENABLED) {
    return;
  }
  strip_.show();
  if (LED2_ENABLED) {
    memcpy(strip2_.getPixels(), strip_.getPixels(), LED_COUNT * 3);
    strip2_.show();
  }
}

void LedBar::begin() {
  if (!LED_ENABLED) {
    return;   // never touch the pin
  }
  strip_.begin();
  strip_.setBrightness(LED_BRIGHTNESS);
  strip_.clear();
  if (LED2_ENABLED) {
    strip2_.begin();
    strip2_.setBrightness(LED_BRIGHTNESS);
    strip2_.clear();
  }
  show();
}

uint32_t LedBar::toColor(const Rgb& c) {
  return strip_.Color(c.r, c.g, c.b);
}

// Convert a physical position counted from the LEFT (home) end
// into the strip's pixel index.
int LedBar::toIndex(int fromLeft) const {
  return LED_FIRST_IS_RIGHT ? (LED_COUNT - 1 - fromLeft) : fromLeft;
}

// Frames in one in-and-out pass of the chase-to-centre (8 for 10 LEDs)
int LedBar::centerPeriod() const {
  const int half = (LED_COUNT + 1) / 2;
  return 2 * (half - 1);
}

// Frames in one there-and-back pass of the gantry chase (18 for 10 LEDs)
int LedBar::gantryPeriod() const {
  return 2 * LED_COUNT - 2;
}

void LedBar::fill(const Rgb& color) {
  mode_ = Mode::Static;
  strip_.fill(toColor(color));
  show();
}

void LedBar::clear() {
  fill(Rgb{ 0, 0, 0 });
}

void LedBar::startChase(Direction toward, const Rgb& color) {
  mode_   = Mode::Chase;
  toward_ = toward;
  color_  = color;
  frame_  = 0;
  drawFrame();
}

void LedBar::startGantryChase() {
  mode_  = Mode::Gantry;
  frame_ = 0;
  drawFrame();
}

void LedBar::startCenterChase(const Rgb& color, int cycles) {
  mode_  = Mode::Center;
  color_ = color;
  frame_ = 0;
  totalFrames_ = cycles * centerPeriod() + 1;  // +1 to end on the outer pair
  drawFrame();
}

void LedBar::stop() {
  fill(COLOR_IDLE);
}

// Breathing and the rainbow run forever in the background, so they don't
// count here (callers wait for isAnimating() to end)
bool LedBar::isAnimating() const {
  return mode_ != Mode::Static && mode_ != Mode::Breathe && mode_ != Mode::Rainbow;
}

void LedBar::startRainbow() {
  mode_  = Mode::Rainbow;
  frame_ = 0;
  lastFrameMs_ = 0;
  update();
}

void LedBar::startBreathe(const Rgb& color) {
  mode_  = Mode::Breathe;
  color_ = color;
  lastFrameMs_ = 0;
  update();
}

bool LedBar::update() {
  if (mode_ == Mode::Static) {
    return false;
  }
  if (mode_ == Mode::Breathe) {
    if (millis() - lastFrameMs_ < 80) {   // few updates: each one pauses serial input ~0.3 ms
      return false;
    }
    lastFrameMs_ = millis();
    // Triangle wave 15%..100% over BREATHE_PERIOD_MS
    const unsigned long t = millis() % BREATHE_PERIOD_MS;
    const unsigned long half = BREATHE_PERIOD_MS / 2;
    const unsigned long up = t < half ? t : BREATHE_PERIOD_MS - t;
    const uint16_t level = 38 + (uint16_t)(217UL * up / half);   // 38..255
    const Rgb c = { (uint8_t)(color_.r * level / 255), (uint8_t)(color_.g * level / 255),
                    (uint8_t)(color_.b * level / 255) };
    strip_.fill(toColor(c));
    show();
    return true;
  }

  if (mode_ == Mode::Rainbow) {
    if (millis() - lastFrameMs_ < 40) {
      return false;
    }
    lastFrameMs_ = millis();
    // Colour wheel spread over the strip, turning a bit every frame
    for (int i = 0; i < LED_COUNT; i++) {
      const uint16_t hue = (uint16_t)(frame_ * 1024U + (uint32_t)i * 65536UL / LED_COUNT);
      strip_.setPixelColor(toIndex(i), strip_.gamma32(strip_.ColorHSV(hue)));
    }
    frame_++;
    show();
    return true;
  }

  unsigned long interval = CHASE_FRAME_MS;
  if (mode_ == Mode::Gantry) {
    interval = GANTRY_FRAME_MS;
  } else if (mode_ == Mode::Center) {
    interval = CENTER_FRAME_MS;
  }
  if (millis() - lastFrameMs_ < interval) {
    return false;
  }

  if (mode_ == Mode::Center && frame_ >= totalFrames_) {
    stop();
    return true;
  }

  drawFrame();
  return true;
}

// Three dots running end to end and turning round at each end:
//   123------- -123------ ... -------123 -------132
//   -------321 ------321- ... 321------- 231-------   (then repeats)
void LedBar::drawGantryFrame() {
  const int last = LED_COUNT - 3;               // left end of the group at the far side
  const int f    = frame_ % gantryPeriod();
  const Rgb* dots[3];
  int pos;

  if (f <= last) {                              // 123 heading right
    pos = f;
    dots[0] = &COLOR_GANTRY_1; dots[1] = &COLOR_GANTRY_2; dots[2] = &COLOR_GANTRY_3;
  } else if (f == last + 1) {                   // 132 turning at the right end
    pos = last;
    dots[0] = &COLOR_GANTRY_1; dots[1] = &COLOR_GANTRY_3; dots[2] = &COLOR_GANTRY_2;
  } else if (f <= 2 * last + 2) {               // 321 heading left
    pos = last - (f - last - 2);
    dots[0] = &COLOR_GANTRY_3; dots[1] = &COLOR_GANTRY_2; dots[2] = &COLOR_GANTRY_1;
  } else {                                      // 231 turning at the left end
    pos = 0;
    dots[0] = &COLOR_GANTRY_2; dots[1] = &COLOR_GANTRY_3; dots[2] = &COLOR_GANTRY_1;
  }

  for (int i = 0; i < 3; i++) {
    strip_.setPixelColor(toIndex(pos + i), toColor(*dots[i]));
  }
}

void LedBar::drawFrame() {
  strip_.clear();
  const uint32_t c = toColor(color_);

  if (mode_ == Mode::Chase) {
    // Single dot travelling toward the side we're moving to
    int p = frame_ % LED_COUNT;
    if (toward_ == Direction::Left) {
      p = LED_COUNT - 1 - p;
    }
    strip_.setPixelColor(toIndex(p), c);
  } else if (mode_ == Mode::Gantry) {
    drawGantryFrame();
  } else {
    // Two dots moving from both ends into the centre and back out
    const int half   = (LED_COUNT + 1) / 2;
    const int period = centerPeriod();
    int offset = (period > 0) ? (frame_ % period) : 0;
    if (offset > half - 1) {
      offset = period - offset;
    }
    strip_.setPixelColor(toIndex(offset), c);
    strip_.setPixelColor(toIndex(LED_COUNT - 1 - offset), c);
  }

  show();
  lastFrameMs_ = millis();
  frame_++;
}
