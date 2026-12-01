/*
 * ESP32-C3 BLE advert test - the bare minimum, nothing else running.
 * Board: ESP32C3 Dev Module. Serial Monitor 115200.
 *
 * Advertises as "BartenderTest" using only the library defaults.
 * Scan with nRF Connect (phone right next to the board).
 *
 * Some ESP32-C3 SuperMini boards have a badly tuned antenna: they are
 * invisible at full power and work at LOWER power. Send p in the Serial
 * Monitor to step through the power levels; each step restarts advertising.
 * Note which levels (if any) make it appear in nRF Connect.
 */

#include <BLEDevice.h>
#include <BLEServer.h>

const esp_power_level_t LEVELS[] = {ESP_PWR_LVL_N12, ESP_PWR_LVL_N9, ESP_PWR_LVL_N6, ESP_PWR_LVL_N3,
                                    ESP_PWR_LVL_N0,  ESP_PWR_LVL_P3, ESP_PWR_LVL_P6, ESP_PWR_LVL_P9};
const char* const LEVEL_NAMES[] = {"-12 dBm", "-9 dBm", "-6 dBm", "-3 dBm", "0 dBm", "+3 dBm", "+6 dBm", "+9 dBm"};
const int NL = sizeof(LEVELS) / sizeof(LEVELS[0]);
int level = -1;   // -1 = library default

void setup() {
  Serial.begin(115200);
  delay(1500);   // time for USB serial to come up
  Serial.println();
  Serial.println("=== ESP32-C3 BLE advert test ===");
  BLEDevice::init("BartenderTest");
  BLEServer* server = BLEDevice::createServer();
  BLEService* svc = server->createService("6E400001-B5A3-F393-E0A9-E50E24DCCA9E");
  svc->start();
  BLEDevice::startAdvertising();
  Serial.print("Advertising as \"BartenderTest\", address ");
  Serial.println(BLEDevice::getAddress().toString().c_str());
  Serial.println("Power: library default. Send p to step through -12 .. +9 dBm.");
}

void loop() {
  if (Serial.available()) {
    char c = Serial.read();
    if (c == 'p' || c == 'P') {
      level = (level + 1) % NL;
      BLEDevice::stopAdvertising();
      BLEDevice::setPower(LEVELS[level]);
      BLEDevice::startAdvertising();
      Serial.print("Power now ");
      Serial.print(LEVEL_NAMES[level]);
      Serial.println(" - scan again in nRF Connect");
    }
  }
  static unsigned long last = 0;
  if (millis() - last > 5000) {
    last = millis();
    Serial.print("alive, advertising, power ");
    Serial.println(level < 0 ? "default" : LEVEL_NAMES[level]);
  }
}
