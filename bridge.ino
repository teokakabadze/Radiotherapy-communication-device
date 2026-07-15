// manages communication between wristband and the remote controller
#include <ArduinoBLE.h>

// Nordic UART Service (NUS) UUIDs
const char* NUS_SERVICE_UUID = "6E400001-B5A3-F393-E0A9-E50E24DCCA9E";
const char* NUS_RX_UUID      = "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"; // central -> peripheral
const char* NUS_TX_UUID      = "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"; // peripheral -> central

BLEDevice         nusPeripheral;
BLECharacteristic nusRxChar;  // write to this
BLECharacteristic nusTxChar;  // read from this

bool connected = false;

// connects to wristand using bluetooth
bool connectToWristband() {
  Serial.println("Scanning for wristband (NUS service)...");
  BLE.scanForUuid(NUS_SERVICE_UUID);

  while (true) {
    BLEDevice peripheral = BLE.available();
    if (!peripheral) {
      BLE.poll();
      continue;
    }

    Serial.print("Found device: ");
    Serial.print(peripheral.address());
    Serial.print("  name: \"");
    Serial.print(peripheral.localName());
    Serial.println("\"");

    Serial.println("Connecting...");
    BLE.stopScan();

    if (!peripheral.connect()) {
      Serial.println("Connect failed, rescanning...");
      BLE.scanForUuid(NUS_SERVICE_UUID);
      continue;
    }

    Serial.println("Discovering attributes...");
    if (!peripheral.discoverAttributes()) {
      Serial.println("Attr discovery failed, disconnecting & rescanning.");
      peripheral.disconnect();
      BLE.scanForUuid(NUS_SERVICE_UUID);
      continue;
    }

    BLECharacteristic rx = peripheral.characteristic(NUS_RX_UUID);
    BLECharacteristic tx = peripheral.characteristic(NUS_TX_UUID);

    if (!rx || !rx.canWrite()) {
      Serial.println("RX char not found or not writable, disconnecting.");
      peripheral.disconnect();
      BLE.scanForUuid(NUS_SERVICE_UUID);
      continue;
    }

    if (!tx) {
      Serial.println("TX char not found, disconnecting.");
      peripheral.disconnect();
      BLE.scanForUuid(NUS_SERVICE_UUID);
      continue;
    }

    // Try to subscribe to TX notifications (for 'S' shake)
    if (tx.canSubscribe()) {
      if (!tx.subscribe()) {
        Serial.println("Failed to subscribe to TX char, disconnecting.");
        peripheral.disconnect();
        BLE.scanForUuid(NUS_SERVICE_UUID);
        continue;
      }
    }

    nusPeripheral = peripheral;
    nusRxChar     = rx;
    nusTxChar     = tx;
    connected     = true;

    Serial.println("Wristband connected!");
    return true;
  }
}

void setup() {
  Serial.begin(115200);    // USB to PC
  Serial1.begin(115200);   // wired connection to UNO (remote controller)

  if (!BLE.begin()) {
    Serial.println("Starting BLE failed!");
    while (1);
  }

  connectToWristband();
}

void loop() {
  BLE.poll();

  if (connected && !nusPeripheral.connected()) {
    Serial.println("Lost BLE connection, reconnecting...");
    connected = false;
    connectToWristband();
  }

  // ----- UNO (remote) -> IoT -> Wristband for breathing commands -----
  while (Serial1.available() > 0) {
    char c = Serial1.read();

    if (c >= '0' && c <= '4') {   // 0..3 (breathing speed) + 4 (hold breath pulses)
      if (connected && nusRxChar && nusRxChar.canWrite()) {
        uint8_t b = (uint8_t)c;
        nusRxChar.writeValue(&b, 1);
        Serial.print("Forwarded mode: ");
        Serial.println(c);
      } else {
        Serial.println("BLE not ready to forward mode.");
      }
    }
  }

  // ----- Wristband -> IoT -> UNO for shake ('S') -----
  if (connected && nusTxChar) {
    // Check if there is new data from wristband
    if (nusTxChar.valueUpdated()) {
      uint8_t buf[20];
      int len = nusTxChar.readValue(buf, sizeof(buf));

      for (int i = 0; i < len; i++) {
        char c = (char)buf[i];
        if (c == 'S') {
          Serial.println("Received 'S' (shake) from wristband, forwarding to UNO");
          Serial1.write('S');
        }
      }
    }
  }

  delay(10);
}
