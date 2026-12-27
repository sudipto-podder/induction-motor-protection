/*
  Anti-Idling + Overload + Stall Protection (Current-Sensing Only)
  ----------------------------------------------------------------------
  One ACS712 current sensor drives three independent protections:

  1. ANTI-IDLING   : current stays below a low threshold for a long time
                      (motor running unloaded / sitting idle) -> cut power.
  2. OVERLOAD       : current stays moderately above full-load current for
                      a sustained period (tens of seconds) -> cut power.
                      Mimics a thermal overload relay's delayed trip behavior.
  3. ANTI-STALL     : current stays very high (near locked-rotor level) for
                      just a couple seconds -> cut power immediately.

  The motor is started manually. This system only handles automatic
  shutoff - it never starts the motor itself, though it will re-engage
  the relay if real load current resumes after an idle-triggered cutoff.

  Hardware:
    - ACS712-20A current sensor, one motor phase wire routed through
      its IP+/IP- terminals in series
    - Relay module driving the contactor coil (which powers the motor)

  Wiring:
    ACS712   VCC  -> 5V
    ACS712   GND  -> GND
    ACS712   OUT  -> A0
    Relay    VCC  -> 5V
    Relay    GND  -> GND
    Relay    IN   -> D8
*/

// ---------- Pin definitions ----------
const int RELAY_PIN = 8;
const int CURRENT_PIN = A0;

// ---------- Relay type ----------
const bool RELAY_ACTIVE_LOW = true;

// ---------- ACS712 current sensing settings ----------
const float ACS712_SENSITIVITY_V_PER_A = 0.100; // 20A module: 100 mV per Amp
const float ADC_REF_VOLTAGE = 5.0;
const int ADC_MAX_VALUE = 1023;
const int CURRENT_SAMPLE_COUNT = 400;
const int CURRENT_SAMPLE_DELAY_US = 200;

// ---------- Tier 1: Anti-idling ----------
// Below this, the motor is considered "not doing real work".
// Tune after watching real no-load current readings from your motor.
const float IDLE_CURRENT_THRESHOLD_A = 0.8;
const unsigned long IDLE_TIMEOUT_MS = 10000; // 10 seconds of low current before shutting off

// ---------- Tier 2: Overload ----------
// Above full-load current but below stall level - motor working too hard.
// Full-load current is roughly 1-1.5A for this motor.
const float OVERLOAD_CURRENT_THRESHOLD_A = 1.1;
const unsigned long OVERLOAD_CONFIRM_MS = 10000; // sustained for 10s before tripping (like a thermal relay)

// ---------- Tier 3: Anti-stall ----------
// Near locked-rotor current level - rotor likely not turning at all.
const float STALL_CURRENT_THRESHOLD_A = 3;
const unsigned long STALL_CONFIRM_MS = 5000; // trips fast - only 5s sustained

// ---------- Shared startup grace period ----------
// Ignore overload/stall checks for this long after a start is detected,
// since normal starting inrush current is naturally very high.
const unsigned long STARTUP_GRACE_MS = 3000;

// ---------- State tracking ----------
bool relayEngaged = true;
unsigned long lastRealLoadSeenAt = 0;   // for idle timeout
bool wasBelowIdle = true;               // used to detect a "motor just started" rising edge
unsigned long motorStartedAt = 0;

bool overloadStreakActive = false;
unsigned long overloadFirstSeenAt = 0;

bool stallStreakActive = false;
unsigned long stallFirstSeenAt = 0;

void setup() {
  Serial.begin(9600);
  pinMode(RELAY_PIN, OUTPUT);

  setRelay(true); // motor may be manually started at any time; keep relay closed by default

  lastRealLoadSeenAt = millis();

  Serial.println("Anti-idling + overload + stall monitor started.");
}

void loop() {
  float currentA = getRmsCurrentAmps();
  unsigned long now = millis();

  Serial.print("Current: ");
  Serial.print(currentA, 3);
  Serial.print(" A | Relay: ");
  Serial.println(relayEngaged ? "ON" : "OFF");

  // ---------- Detect a "motor just started" rising edge ----------
  bool aboveIdleNow = currentA >= IDLE_CURRENT_THRESHOLD_A;
  if (aboveIdleNow && wasBelowIdle) {
    motorStartedAt = now;
    Serial.println("(Rising current detected - treating as motor start, beginning startup grace period.)");
  }
  wasBelowIdle = !aboveIdleNow;
  bool pastGracePeriod = (now - motorStartedAt) >= STARTUP_GRACE_MS;

  // ---------- Tier 1: Anti-idling check ----------
  if (aboveIdleNow) {
    lastRealLoadSeenAt = now;
    if (!relayEngaged) {
      Serial.println(">>> Real load current detected again. Re-engaging relay.");
      setRelay(true);
    }
  } else if (relayEngaged && (now - lastRealLoadSeenAt >= IDLE_TIMEOUT_MS)) {
    Serial.println(">>> No real load for idle timeout period. Cutting power (anti-idling).");
    setRelay(false);
  }

  // ---------- Tier 3: Anti-stall check (checked before overload - more urgent) ----------
  bool stallCondition = relayEngaged && pastGracePeriod && (currentA >= STALL_CURRENT_THRESHOLD_A);

  if (stallCondition) {
    if (!stallStreakActive) {
      stallStreakActive = true;
      stallFirstSeenAt = now;
    }
    if (now - stallFirstSeenAt >= STALL_CONFIRM_MS) {
      Serial.println(">>> Current stuck very high - stall/blocked rotor suspected. Cutting power (anti-stall).");
      setRelay(false);
      stallStreakActive = false;
      overloadStreakActive = false; // reset both since power is now cut
    }
  } else {
    stallStreakActive = false;
  }

  // ---------- Tier 2: Overload check (only if not already in a stall condition) ----------
  bool overloadCondition = relayEngaged && pastGracePeriod && !stallCondition &&
                            (currentA >= OVERLOAD_CURRENT_THRESHOLD_A);

  if (overloadCondition) {
    if (!overloadStreakActive) {
      overloadStreakActive = true;
      overloadFirstSeenAt = now;
    }
    if (now - overloadFirstSeenAt >= OVERLOAD_CONFIRM_MS) {
      Serial.println(">>> Current sustained above overload threshold. Cutting power (overload protection).");
      setRelay(false);
      overloadStreakActive = false;
    }
  } else {
    overloadStreakActive = false;
  }

  delay(300);
}

// ---------- ACS712 helper: measure RMS current over CURRENT_SAMPLE_COUNT samples ----------
float getRmsCurrentAmps() {
  long sum = 0;
  int samples[CURRENT_SAMPLE_COUNT];

  for (int i = 0; i < CURRENT_SAMPLE_COUNT; i++) {
    samples[i] = analogRead(CURRENT_PIN);
    sum += samples[i];
    delayMicroseconds(CURRENT_SAMPLE_DELAY_US);
  }

  float meanAdc = (float)sum / CURRENT_SAMPLE_COUNT;

  double sumSquares = 0;
  for (int i = 0; i < CURRENT_SAMPLE_COUNT; i++) {
    float deviation = samples[i] - meanAdc;
    sumSquares += deviation * deviation;
  }

  float rmsAdc = sqrt(sumSquares / CURRENT_SAMPLE_COUNT);
  float rmsVoltage = rmsAdc * (ADC_REF_VOLTAGE / ADC_MAX_VALUE);
  float rmsCurrent = rmsVoltage / ACS712_SENSITIVITY_V_PER_A;

  return rmsCurrent;
}

// ---------- Relay helper ----------
void setRelay(bool engaged) {
  relayEngaged = engaged;
  bool pinState;

  if (RELAY_ACTIVE_LOW) {
    pinState = engaged ? LOW : HIGH;
  } else {
    pinState = engaged ? HIGH : LOW;
  }

  digitalWrite(RELAY_PIN, pinState);
}
