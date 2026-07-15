// === UNO REMOTE ===
// Dial on A0
// Panic LED on D5 (for shake)
// Blue "mode" LED on D6 (shows vibration pattern)
// Button on D10 (toggles mode '4' - holding breath)
//
// Sends '0','1','2','3','4' over Serial (TX D1) to IoT bridge.
// '4' = hold breath pulses (0.25s) on wristband.

const int DIAL_PIN      = A0;
const int BUTTON_PIN    = 10;
const int PANIC_LED_PIN = 5;
const int MODE_LED_PIN  = 6;

int stableMode        = 0;   // 0..3
int modeCandidate     = 0;
int candidateCount    = 0;
const int REQUIRED_STABLE_READS = 4;

bool continuousMode    = false;

bool ledState               = LOW;
unsigned long ledLastToggle = 0;
unsigned long ledCurrentInterval = 0;

char modeToChar(int mode, bool cont) {
  if (cont) return '4';
  if (mode < 0) mode = 0;
  if (mode > 3) mode = 3;
  return char('0' + mode);
}

int currentLevel(int mode, bool cont) {
  if (cont) return 4;
  return mode;
}

void updateModeLed(int mode, bool cont) {
  unsigned long now = millis();
  int level = currentLevel(mode, cont);

  if (level <= 0) {
    ledState = LOW;
    ledCurrentInterval = 0;
    digitalWrite(MODE_LED_PIN, LOW);
    return;
  }

  unsigned long onTime, offTime;

  if (level == 1) { onTime = 4000; offTime = 6000; }
  else if (level == 2) { onTime = 3000; offTime = 3500; }
  else if (level == 3) { onTime = 2000; offTime = 2000; }
  else { onTime = 250; offTime = 250; } // level 4

  if (ledCurrentInterval == 0) {
    ledState = HIGH;
    digitalWrite(MODE_LED_PIN, HIGH);
    ledCurrentInterval = onTime;
    ledLastToggle = now;
    return;
  }

  if (now - ledLastToggle >= ledCurrentInterval) {
    ledState = !ledState;
    digitalWrite(MODE_LED_PIN, ledState ? HIGH : LOW);
    ledCurrentInterval = ledState ? onTime : offTime;
    ledLastToggle = now;
  }
}

int dialToModeHysteresis(int raw, int currentMode) {
  const int T01 = 256;
  const int T12 = 512;
  const int T23 = 768;
  const int HYS = 25;

  int m = currentMode;

  if (m == 0) {
    if (raw > T01 + HYS) m = 1;
  } else if (m == 1) {
    if (raw < T01 - HYS) m = 0;
    else if (raw > T12 + HYS) m = 2;
  } else if (m == 2) {
    if (raw < T12 - HYS) m = 1;
    else if (raw > T23 + HYS) m = 3;
  } else {
    if (raw < T23 - HYS) m = 2;
  }

  if (m < 0) m = 0;
  if (m > 3) m = 3;
  return m;
}

void setup() {
  pinMode(DIAL_PIN, INPUT);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(PANIC_LED_PIN, OUTPUT);
  pinMode(MODE_LED_PIN, OUTPUT);

  digitalWrite(PANIC_LED_PIN, LOW);
  digitalWrite(MODE_LED_PIN, LOW);

  Serial.begin(115200);

  Serial.println("UNO Remote booted."); // DEBUG

  for (int i = 0; i < 3; i++) {
    digitalWrite(MODE_LED_PIN, HIGH);
    delay(100);
    digitalWrite(MODE_LED_PIN, LOW);
    delay(100);
  }
}

void loop() {
  unsigned long now = millis();

  // BUTTON debounce
  bool reading = digitalRead(BUTTON_PIN);

  static bool lastButtonReading = HIGH;
  static unsigned long lastDebounceTime = 0;
  const unsigned long DEBOUNCE_MS = 50;

  if (reading != lastButtonReading) {
    lastDebounceTime = now;
    lastButtonReading = reading;
  }

  if (now - lastDebounceTime > DEBOUNCE_MS) {
    static bool buttonState = HIGH;
    if (reading != buttonState) {
      buttonState = reading;
      if (buttonState == LOW) {
        continuousMode = !continuousMode;
        ledCurrentInterval = 0;
      }
    }
  }

  // DIAL with hysteresis
  int raw = analogRead(DIAL_PIN);
  int newCandidate = dialToModeHysteresis(raw, stableMode);

  if (newCandidate != modeCandidate) {
    modeCandidate  = newCandidate;
    candidateCount = 1;
  } else if (candidateCount < REQUIRED_STABLE_READS) {
    candidateCount++;
  }

  if (candidateCount == REQUIRED_STABLE_READS && stableMode != modeCandidate) {
    stableMode = modeCandidate;
    ledCurrentInterval = 0;
  }

  // SEND on change
  static int  lastSentMode       = -1;
  static bool lastSentContinuous = false;

  if (stableMode != lastSentMode || continuousMode != lastSentContinuous) {
    char c = modeToChar(stableMode, continuousMode);

    Serial.write(c);          // to IoT bridge
    Serial.print(" Sent: ");  // DEBUG readable
    Serial.println(c);

    lastSentMode       = stableMode;
    lastSentContinuous = continuousMode;
  }

  // LISTEN for 'S'
  while (Serial.available() > 0) {
    char c = Serial.read();
    if (c == 'S') {
      Serial.println(" Panic received: S"); // DEBUG
      for (int i = 0; i < 5; i++) {
        digitalWrite(PANIC_LED_PIN, HIGH);
        delay(150);
        digitalWrite(PANIC_LED_PIN, LOW);
        delay(150);
      }
    }
  }

  updateModeLed(stableMode, continuousMode);
  delay(10);
}
