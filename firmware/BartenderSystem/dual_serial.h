#pragma once
// USB Serial + the ESP32-C3 BLE bridge (I2C) as one port.
// config.h does "#define Serial dualSerial" after including this, so all the
// existing Serial.print / LOGF / readStringUntil code talks to both:
//  - output goes to USB and, line by line, to the bridge (-> the app)
//  - input is read from either (USB first), so a command, a chain-stop key
//    or X works from the Serial Monitor or from the app
// It also watches the output for error lines, so a command can be reported
// as DONE or ERR for apps.
//
// I2C: the Mega is master, the ESP32-C3 slave (see BartenderBridge.ino for
// the frame format). The bridge is polled at most every pollMs, so it adds
// well under 1 ms now and then, also during moves.
#include <Arduino.h>

class DualSerial : public Stream {
public:
  // bridge false = USB only (I2C pins never touched)
  void begin(unsigned long usbBaud, bool bridge, uint8_t addr, unsigned long i2cHz, unsigned long pollMs);
  int available() override;
  int read() override;
  int peek() override;
  void flush() override;
  size_t write(uint8_t c) override;
  size_t write(const uint8_t* buf, size_t size) override;
  using Print::write;
  operator bool() { return true; }

  bool bridgeOnline() const { return online_; }

  // Error watch: any output line starting with "ERROR" or containing
  // "FAILED" or "stopped" since resetError()
  void resetError();
  bool errorSeen() const { return err_; }
  const char* errorText() const { return errText_; }

private:
  void track(uint8_t c);
  void poll();               // fetch app input from the bridge (rate limited)
  void sendOut();            // send buffered output to the bridge
  void outByte(uint8_t c);

  bool bridge_ = false;
  bool online_ = false;      // last I2C transfer worked
  uint8_t addr_ = 0x42;
  unsigned long pollMs_ = 50;
  unsigned long lastPoll_ = 0;
  uint8_t lastSeq_ = 0;

  static const uint8_t RX_SIZE = 128;
  uint8_t rx_[RX_SIZE];
  uint8_t rxHead_ = 0, rxTail_ = 0;

  uint8_t out_[29];
  uint8_t outLen_ = 0;

  char line_[48];
  uint8_t len_ = 0;
  bool err_ = false;
  char errText_[48] = "";
};

extern DualSerial dualSerial;
