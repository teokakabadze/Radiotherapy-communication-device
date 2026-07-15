#include <bluefruit.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_LSM303_Accel.h>
#include <math.h>

// ========== BLE UART ==========
BLEUart bleuart;

// ========== MOTOR + BLUE LED ==========
const int motorPin   = 2;   // transistor base (through resistor)
const int blueLedPin = 6;   // BLUE LED mirrors motor state

int  currentLevel    = 0;   // 0=off,1=slow,2=med,3=fast,4=hold breath pulses
bool motorState      = false;
unsigned long lastToggle      = 0;
unsigned long currentInterval = 0;

// ========== ACCELEROMETER ==========
Adafruit_LSM303_Accel_Unified accel = Adafruit_LSM303_Accel_Unified(30301);
bool accelOK = false;

// ===== Shake detection (intentional shake filter) =====
// Orientation independent: uses magnitude change, not axis direction.
bool  hasLastMag = false;
float lastMag    = 0.0f;

const float SHAKE_DELTA_THRESHOLD     = 6.0f;     // bigger change = more likely intentional shake
const unsigned long SHAKE_DEBOUNCE_MS = 1000;     // 1s lockout after sending 'S'

// Anti-spam / intentional filter:
const unsigned long SHAKE_WINDOW_MS = 1000;        // must occur within this time window
const int SHAKE_SPIKES_REQUIRED     = 3;          // require N spikes to confirm shake

int shakeSpikeCount = 0;
unsigned long shakeWindowStart = 0;
unsigned long lastShakeTime = 0;

// Helper: whenever motor changes, mirror it on blue LED
void motorOn()  {
  motorState = true;
  digitalWrite(motorPin,   HIGH);
  digitalWrite(blueLedPin, HIGH);
}

void motorOff() {
  motorState = false;
  digitalWrite(motorPin,   LOW);
  digitalWrite(blueLedPin, LOW);
}

void startAdv() {
  Bluefruit.Advertising.stop();
  Bluefruit.Advertising.clearData();
  Bluefruit.ScanResponse.clearData();

  Bluefruit.Advertising.addFlags(BLE_GAP_ADV_FLAGS_LE_ONLY_GENERAL_DISC_MODE);
  Bluefruit.Advertising.addTxPower();

  // Advertise UART service
  Bluefruit.Advertising.addService(bleuart);
  Bluefruit.ScanResponse.addName();

  Bluefruit.Advertising.restartOnDisconnect(true);
  Bluefruit.Advertising.setInterval(32, 244);
  Bluefruit.Advertising.setFastTimeout(30);
  Bluefruit.Advertising.start(0);  // forever
}

// Handle command from connector: '0'..'4'
void handleCommand(char c) {
  if (c >= '0' && c <= '4') {
    currentLevel = c - '0';

    Serial.print("Cmd received: ");
    Serial.println(c);

    // Reset pattern timing but KEEP this level until changed
    currentInterval = 0;
    motorOff();
    lastToggle = millis();
  }
}

void updateMotorPattern() {
  // Level 0: always off
  if (currentLevel == 0) {
    motorOff();
    return;
  }

  unsigned long onTime, offTime;

  // Breathing timings and hold breath pulses
  if (currentLevel == 1) {
    onTime = 4000;  offTime = 6000;   // slow
  } else if (currentLevel == 2) {
    onTime = 3000;  offTime = 3500;   // medium
  } else if (currentLevel == 3) {
    onTime = 2000;  offTime = 2000;   // fast
  } else if (currentLevel == 4) {
    onTime = 250;   offTime = 250;    // hold breath pulses (button mode)
  } else {
    onTime = 2000;  offTime = 2000;   // fallback
  }

  unsigned long now = millis();

  // First cycle after a mode change: start with motor ON
  if (currentInterval == 0) {
    motorOn();
    currentInterval = onTime;
    lastToggle = now;
    return;
  }

  // Toggle ON/OFF whenever the current interval expires
  if (now - lastToggle >= currentInterval) {
    if (motorState) {
      motorOff();
      currentInterval = offTime;
    } else {
      motorOn();
      currentInterval = onTime;
    }
    lastToggle = now;
  }
}

// Intentional shake detection: require multiple spikes in a short window
void checkShake() {
  if (!accelOK) return;
  if (!Bluefruit.connected()) return;

  sensors_event_t event;
  accel.getEvent(&event);

  float ax = event.acceleration.x;
  float ay = event.acceleration.y;
  float az = event.acceleration.z;

  float mag = sqrtf(ax*ax + ay*ay + az*az);  // total accel magnitude

  if (!hasLastMag) {
    hasLastMag = true;
    lastMag = mag;
    return;
  }

  float delta = fabsf(mag - lastMag);
  lastMag = mag;

  unsigned long now = millis();

  // Debounce lockout after last confirmed shake
  if (now - lastShakeTime < SHAKE_DEBOUNCE_MS) {
    return;
  }

  // Count spikes
  if (delta > SHAKE_DELTA_THRESHOLD) {
    if (shakeSpikeCount == 0) {
      shakeWindowStart = now;
      shakeSpikeCount = 1;
    } else {
      if (now - shakeWindowStart <= SHAKE_WINDOW_MS) {
        shakeSpikeCount++;
      } else {
        // window expired, restart window
        shakeWindowStart = now;
        shakeSpikeCount = 1;
      }
    }

    if (shakeSpikeCount >= SHAKE_SPIKES_REQUIRED) {
      // Confirm shake
      lastShakeTime = now;
      shakeSpikeCount = 0;

      Serial.println("SHAKE CONFIRMED -> sending 'S'");
      bleuart.write('S');
    }
  }

  // If the time window expired without enough spikes, reset
  if (shakeSpikeCount > 0 && (now - shakeWindowStart > SHAKE_WINDOW_MS)) {
    shakeSpikeCount = 0;
  }
}

void setup() {
  Serial.begin(115200);
  delay(500);  // give USB a moment

  Serial.println("Wristband booting...");

  pinMode(motorPin,   OUTPUT);
  pinMode(blueLedPin, OUTPUT);
  motorOff();

  // Little "hello" buzz so we know code is running
  motorOn();  delay(150);
  motorOff(); delay(150);
  motorOn();  delay(150);
  motorOff();

  Serial.println("Starting BLE...");
  if (!Bluefruit.begin()) {
    Serial.println("Bluefruit.begin FAILED!");
    while (1) { delay(100); }
  }

  Bluefruit.setName("Wristband");
  bleuart.begin();   // Nordic UART service
  Serial.println("BLE UART started.");

  Serial.println("Init accelerometer...");
  accelOK = accel.begin();
  if (!accelOK) {
    Serial.println("Accel init FAILED! (shake will be disabled)");
  } else {
    Serial.println("Accel init OK.");
  }

  hasLastMag = false;
  lastMag = 0.0f;
  shakeSpikeCount = 0;

  startAdv();
  Serial.println("Advertising as Wristband...");
}

void loop() {
  if (!Bluefruit.connected()) {
    motorOff();
    currentLevel = 0;
    delay(20);
    return;
  }

  while (bleuart.available()) {
    char c = bleuart.read();
    handleCommand(c);
  }

  updateMotorPattern();
  checkShake();

  delay(5);
}
