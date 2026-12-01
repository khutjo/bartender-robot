// No config.h here on purpose: this file uses the real Serial.
#include "dual_serial.h"
#include <Wire.h>
#include <string.h>

DualSerial dualSerial;

static const uint8_t FRAME_SIZE  = 32;
static const uint8_t FRAME_DATA  = FRAME_SIZE - 3;
static const uint8_t FRAME_MAGIC = 0xA5;
static const unsigned long OFFLINE_RETRY_MS = 2000;   // look for the bridge again

void DualSerial::begin(unsigned long usbBaud, bool bridge, uint8_t addr, unsigned long i2cHz,
                       unsigned long pollMs) {
  Serial.begin(usbBaud);
  bridge_ = bridge;
  addr_ = addr;
  pollMs_ = pollMs;
  if (bridge_) {
    Wire.begin();
    Wire.setClock(i2cHz);
    Wire.setWireTimeout(3000, true);   // never hang on a stuck bus
    lastPoll_ = millis() - OFFLINE_RETRY_MS;
    poll();
    Serial.print(F("bridge: ESP32-C3 at I2C 0x"));
    Serial.print(addr_, HEX);
    Serial.println(online_ ? F(" found") : F(" NOT found (check wiring / level shifter); retrying every 2 s"));
  }
}

// Read one 32-byte frame from the bridge; new data goes into rx_, then ack.
void DualSerial::poll() {
  if (!bridge_) {
    return;
  }
  const unsigned long now = millis();
  if (now - lastPoll_ < (online_ ? pollMs_ : OFFLINE_RETRY_MS)) {
    return;
  }
  lastPoll_ = now;
  const uint8_t freeSpace = (uint8_t)(RX_SIZE - 1 - ((rxHead_ + RX_SIZE - rxTail_) % RX_SIZE));
  if (freeSpace < FRAME_DATA) {
    return;   // let the sketch read what's there first
  }
  const uint8_t n = Wire.requestFrom(addr_, FRAME_SIZE);
  if (n != FRAME_SIZE) {
    while (Wire.available()) Wire.read();
    online_ = false;
    return;
  }
  uint8_t f[FRAME_SIZE];
  for (uint8_t i = 0; i < FRAME_SIZE; i++) {
    f[i] = Wire.read();
  }
  online_ = true;
  if (f[0] != FRAME_MAGIC || f[2] == 0 || f[2] > FRAME_DATA || f[1] == 0) {
    return;   // nothing waiting (or garbage)
  }
  if (f[1] != lastSeq_) {
    for (uint8_t i = 0; i < f[2]; i++) {
      rx_[rxHead_] = f[3 + i];
      rxHead_ = (rxHead_ + 1) % RX_SIZE;
    }
    lastSeq_ = f[1];
  }
  // Ack (again, if it was a repeat because our last ack got lost)
  Wire.beginTransmission(addr_);
  Wire.write('A');
  Wire.write(f[1]);
  Wire.endTransmission();
}

int DualSerial::available() {
  poll();
  return Serial.available() + (rxHead_ + RX_SIZE - rxTail_) % RX_SIZE;
}

int DualSerial::read() {
  if (Serial.available()) {
    return Serial.read();
  }
  poll();
  if (rxHead_ != rxTail_) {
    const uint8_t c = rx_[rxTail_];
    rxTail_ = (rxTail_ + 1) % RX_SIZE;
    return c;
  }
  return -1;
}

int DualSerial::peek() {
  if (Serial.available()) {
    return Serial.peek();
  }
  poll();
  if (rxHead_ != rxTail_) {
    return rx_[rxTail_];
  }
  return -1;
}

void DualSerial::flush() {
  Serial.flush();
  sendOut();
}

// Output to the bridge in frames of up to 29 bytes: a frame goes when a line
// ends or the frame is full. Skipped while the bridge is offline.
void DualSerial::sendOut() {
  if (outLen_ == 0) {
    return;
  }
  if (bridge_ && online_) {
    Wire.beginTransmission(addr_);
    Wire.write('T');
    Wire.write(outLen_);
    Wire.write(out_, outLen_);
    if (Wire.endTransmission() != 0) {
      online_ = false;
    }
  }
  outLen_ = 0;
}

void DualSerial::outByte(uint8_t c) {
  if (!bridge_) {
    return;
  }
  out_[outLen_++] = c;
  if (c == '\n' || outLen_ >= FRAME_DATA) {
    sendOut();
  }
}

size_t DualSerial::write(uint8_t c) {
  track(c);
  Serial.write(c);
  outByte(c);
  return 1;
}

size_t DualSerial::write(const uint8_t* buf, size_t size) {
  Serial.write(buf, size);
  for (size_t i = 0; i < size; i++) {
    track(buf[i]);
    outByte(buf[i]);
  }
  return size;
}

void DualSerial::track(uint8_t c) {
  if (c == '\n') {
    line_[len_] = 0;
    if (strncmp(line_, "ERROR", 5) == 0 || strstr(line_, "FAILED") || strstr(line_, "stopped")) {
      if (!err_) {
        strncpy(errText_, line_, sizeof(errText_) - 1);
        errText_[sizeof(errText_) - 1] = 0;
      }
      err_ = true;
    }
    len_ = 0;
  } else if (c != '\r' && len_ < sizeof(line_) - 1) {
    line_[len_++] = (char)c;
  }
}

void DualSerial::resetError() {
  err_ = false;
  errText_[0] = 0;
}
