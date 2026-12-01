/*
 * Bartender BLE bridge: ESP32-C3  <->  Mega 2560 (I2C)
 * Board: ESP32C3 Dev Module (Arduino-ESP32 core 2.x or 3.x)
 *
 * Android app  --BLE Nordic UART-->  ESP32-C3  --I2C (ESP = slave 0x42)-->  Mega
 *
 * BLE: name "Bartender", Nordic UART Service (same UUIDs as RobotBle.kt):
 *   6E400002 RX  app writes command lines ("MK S1 T2\n")
 *   6E400003 TX  robot output lines as notifications
 *
 * I2C: the Mega is the master and polls this board, because an I2C slave
 * can't start a transfer. Everything is in 32-byte frames.
 *   Mega reads 32 bytes  -> [0xA5][seq][len][len bytes of app input ...]
 *                            len 0 = nothing waiting.
 *   Mega writes 'A' seq  -> ack: that frame arrived, prepare the next one.
 *                            Until the ack comes the same frame is resent,
 *                            so nothing is lost or doubled.
 *   Mega writes 'T' len data... -> robot output text (up to 29 bytes),
 *                            forwarded to the app as BLE notifications.
 *
 * WIRING (important):
 *   The Mega has 10k pull-ups to 5 V on SDA/SCL (D20/D21). The ESP32-C3 is
 *   NOT 5 V tolerant, so use a bidirectional level shifter (e.g. BSS138
 *   module): LV = ESP 3.3V, HV = Mega 5V, GND common.
 *     Mega D20 (SDA) -> HV1 ... LV1 -> ESP GPIO I2C_SDA
 *     Mega D21 (SCL) -> HV2 ... LV2 -> ESP GPIO I2C_SCL
 *     Mega GND -> shifter GND -> ESP GND
 *   Power the ESP from its own 5 V / USB, or from the 5 V rail into its 5V pin.
 *
 * The USB serial port prints what goes each way, for testing.
 */

#include <Wire.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>

// ---------- settings ----------
#define DEVICE_NAME   "Bartender"
#define I2C_ADDR      0x42
#define I2C_SDA       6        // ESP32-C3 GPIO (avoid 2, 8, 9: boot strapping pins)
#define I2C_SCL       7
#define I2C_HZ        400000   // must match BRIDGE_I2C_HZ on the Mega
#define USB_BAUD      115200
#define USB_LOG       true     // print traffic on the USB serial port

#define SERVICE_UUID  "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define RX_UUID       "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"
#define TX_UUID       "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"

#define FRAME_SIZE    32
#define FRAME_DATA    (FRAME_SIZE - 3)
#define FRAME_MAGIC   0xA5

// ---------- byte ring buffers (one writer, one reader each) ----------
template <int N>
struct Ring {
  volatile uint16_t head = 0, tail = 0;
  uint8_t buf[N];
  bool push(uint8_t c) {
    uint16_t n = (head + 1) % N;
    if (n == tail) return false;   // full: drop
    buf[head] = c;
    head = n;
    return true;
  }
  int pop() {
    if (head == tail) return -1;
    uint8_t c = buf[tail];
    tail = (tail + 1) % N;
    return c;
  }
  int count() const { return (head + N - tail) % N; }
};

Ring<1024> toMega;   // app -> Mega (filled by BLE + USB, emptied by I2C frames)
Ring<2048> toApp;    // Mega -> app (filled by I2C, emptied by loop() to BLE)

// BLE and the USB serial both add to toMega: guard so they can't collide
portMUX_TYPE toMegaMux = portMUX_INITIALIZER_UNLOCKED;
void pushToMega(uint8_t c) {
  taskENTER_CRITICAL(&toMegaMux);
  toMega.push(c);
  taskEXIT_CRITICAL(&toMegaMux);
}

// ---------- current frame for the Mega ----------
uint8_t frame[FRAME_SIZE];
volatile bool frameAcked = true;
uint8_t seq = 0;

// Build the next frame from toMega (only after the last one was acked)
void prepareFrame() {
  if (!frameAcked) return;
  uint8_t len = 0;
  while (len < FRAME_DATA) {
    int c = toMega.pop();
    if (c < 0) break;
    frame[3 + len++] = (uint8_t)c;
  }
  if (len == 0) {
    frame[0] = FRAME_MAGIC; frame[1] = seq; frame[2] = 0;   // nothing waiting
    return;
  }
  seq = (seq == 255) ? 1 : seq + 1;   // never 0
  frame[0] = FRAME_MAGIC;
  frame[1] = seq;
  frame[2] = len;
  frameAcked = false;
}

// ---------- I2C callbacks ----------
void onI2CRequest() {
  if (frameAcked) prepareFrame();
  Wire.write(frame, FRAME_SIZE);
}

void onI2CReceive(int n) {
  if (n <= 0) return;
  int kind = Wire.read();
  if (kind == 'A' && n >= 2) {
    int s = Wire.read();
    if (!frameAcked && s == frame[1]) {
      frameAcked = true;
    }
  } else if (kind == 'T' && n >= 2) {
    int len = Wire.read();
    for (int i = 0; i < len && Wire.available(); i++) {
      toApp.push((uint8_t)Wire.read());
    }
  }
  while (Wire.available()) Wire.read();
}

// ---------- BLE ----------
BLEServer* server = nullptr;
BLECharacteristic* txChar = nullptr;
volatile bool bleConnected = false;
bool wasConnected = false;

class ServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer*) override { bleConnected = true; }
  void onDisconnect(BLEServer*) override { bleConnected = false; }
};

class RxCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* c) override {
    auto v = c->getValue();   // std::string (core 2.x) or String (core 3.x)
    for (size_t i = 0; i < v.length(); i++) {
      pushToMega((uint8_t)v[i]);
    }
    if (USB_LOG) {
      Serial.print(F("app> "));
      for (size_t i = 0; i < v.length(); i++) Serial.write((uint8_t)v[i]);
      if (v.length() == 0 || v[v.length() - 1] != '\n') Serial.println();
    }
  }
};

// Send everything waiting in toApp as notifications, cut at newlines or
// at the packet size the phone agreed to (MTU - 3).
void flushToApp() {
  static uint8_t pkt[244];
  static size_t pktLen = 0;
  static unsigned long lastByteMs = 0;
  size_t maxLen = 20;
  if (bleConnected && server) {
    uint16_t mtu = server->getPeerMTU(server->getConnId());
    if (mtu > 23) maxLen = min((size_t)(mtu - 3), sizeof(pkt));
  }
  int c;
  while ((c = toApp.pop()) >= 0) {
    if (USB_LOG) Serial.write((uint8_t)c);
    pkt[pktLen++] = (uint8_t)c;
    lastByteMs = millis();
    if (c == '\n' || pktLen >= maxLen) {
      if (bleConnected) {
        txChar->setValue(pkt, pktLen);
        txChar->notify();
        delay(3);   // let the BLE stack keep up with long outputs
      }
      pktLen = 0;
    }
  }
  // A partial line with no more bytes coming: send it anyway
  if (pktLen > 0 && millis() - lastByteMs > 50) {
    if (bleConnected) {
      txChar->setValue(pkt, pktLen);
      txChar->notify();
    }
    pktLen = 0;
  }
}

void setup() {
  Serial.begin(USB_BAUD);
  delay(200);
  Serial.println();
  Serial.println(F("=== Bartender BLE bridge (ESP32-C3, I2C slave) ==="));

  frame[0] = FRAME_MAGIC; frame[1] = 0; frame[2] = 0;
  Wire.onReceive(onI2CReceive);
  Wire.onRequest(onI2CRequest);
  if (!Wire.begin((uint8_t)I2C_ADDR, I2C_SDA, I2C_SCL, I2C_HZ)) {
    Serial.println(F("ERROR: I2C slave did not start"));
  } else {
    Serial.printf("I2C slave 0x%02X on SDA %d, SCL %d\n", I2C_ADDR, I2C_SDA, I2C_SCL);
  }

  BLEDevice::init(DEVICE_NAME);
  BLEDevice::setMTU(247);
  server = BLEDevice::createServer();
  server->setCallbacks(new ServerCallbacks());
  BLEService* svc = server->createService(SERVICE_UUID);
  txChar = svc->createCharacteristic(TX_UUID, BLECharacteristic::PROPERTY_NOTIFY);
  txChar->addDescriptor(new BLE2902());
  BLECharacteristic* rxChar = svc->createCharacteristic(
      RX_UUID, BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  rxChar->setCallbacks(new RxCallbacks());
  svc->start();
  // Advert packets hold only 31 bytes: flags (3) + 128-bit service UUID (18)
  // + name (11) is too much and the advert silently fails. So the name goes
  // in the advert (what phones list) and the service UUID in the scan response.
  BLEAdvertising* adv = BLEDevice::getAdvertising();
  BLEAdvertisementData advData;
  advData.setFlags(0x06);   // general discoverable, BLE only
  advData.setName(DEVICE_NAME);
  adv->setAdvertisementData(advData);
  BLEAdvertisementData scanData;
  scanData.setCompleteServices(BLEUUID(SERVICE_UUID));
  adv->setScanResponseData(scanData);
  adv->setScanResponse(true);
  BLEDevice::startAdvertising();
  Serial.print(F("BLE advertising as \"" DEVICE_NAME "\", address "));
  Serial.println(BLEDevice::getAddress().toString().c_str());
}

void loop() {
  // Heartbeat every 10 s so you can see it is alive and what it's doing
  static unsigned long lastBeat = 0;
  if (millis() - lastBeat > 10000) {
    lastBeat = millis();
    Serial.printf("bridge alive: BLE %s, address %s\n", bleConnected ? "connected" : "advertising",
                  BLEDevice::getAddress().toString().c_str());
  }
  if (bleConnected != wasConnected) {
    wasConnected = bleConnected;
    Serial.println(bleConnected ? F("BLE: app connected") : F("BLE: app disconnected"));
    if (!bleConnected) {
      delay(300);
      BLEDevice::startAdvertising();   // let the app reconnect
    }
  }
  // Typing in the ESP's own Serial Monitor goes to the Mega too (handy for tests)
  while (Serial.available()) {
    pushToMega((uint8_t)Serial.read());
  }
  flushToApp();
}
