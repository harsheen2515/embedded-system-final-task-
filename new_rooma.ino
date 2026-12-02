
// =================================================
// ROOM A - FIRE / SMOKE / TEMPERATURE MONITOR
// FINAL PI INTEGRATION FIRMWARE
// JSON-ONLY SERIAL OUTPUT
// =================================================

#include <DHT.h>
#include <Servo.h>
#include <avr/wdt.h>

// ================= PIN CONFIGURATION ================
#define MQ2_PIN A0
#define FLAME_PIN 3
#define DHT_PIN 2

#define PUMP 11
#define BUZZER 8
#define LED_RED 9
#define LED_GREEN 10
#define SERVO_PIN 5

#define DHT_TYPE DHT22

// ================= SENSOR LOGIC ===================
#define FLAME_ACTIVE LOW

// Relay active LOW
#define PUMP_ON LOW
#define PUMP_OFF HIGH

// ================= CALIBRATION ====================
#define MQ2_STABILIZE_TIME 20000UL
#define MQ2_SAMPLE_COUNT 40
#define MQ2_SAMPLE_INTERVAL 500UL

#define TEMP_WARNING_DELTA 5.0
#define TEMP_CRITICAL_DELTA 10.0
#define TEMP_ABSOLUTE_CRITICAL 45.0

#define MQ2_MIN_WARNING_DELTA 80
#define MQ2_MIN_CRITICAL_DELTA 120
#define MQ2_ABSOLUTE_CRITICAL 850

#define FLAME_CONFIRM_COUNT 3
#define FLAME_CLEAR_COUNT 10

// ================= TIMING ========================
#define DHT_INTERVAL 2000UL
#define SERVO_INTERVAL 30UL
#define DATA_INTERVAL 1000UL
#define HEARTBEAT_INTERVAL 2000UL

// ================= OBJECTS ========================
DHT dht(DHT_PIN, DHT_TYPE);
Servo fireServo;

// ================= SENSOR VARIABLES ================
int smokeRaw = 0;
float currentTemp = NAN;

float smokeBaseline = 0;
float temperatureBaseline = NAN;

float smokeWarningThreshold = 0;
float smokeCriticalThreshold = 0;

float tempWarningThreshold = NAN;
float tempCriticalThreshold = NAN;

int flameCount = 0;
int flameClearCount = 0;
bool flameDetected = false;

int smokeCriticalCount = 0;
int tempCriticalCount = 0;

bool smokeCritical = false;
bool tempCritical = false;

bool warningState = false;
bool criticalState = false;
bool pumpState = false;

int servoAngle = 20;
int servoDirection = 1;

// ================= FAULT MONITORING =============
bool dhtFault = false;
int dhtFailureCount = 0;
int dhtSuccessCount = 0;

#define DHT_FAILURE_LIMIT 3
#define DHT_RECOVERY_COUNT 2

// ================= INTERRUPT ======================
volatile bool flameInterruptFlag = false;

void flameISR() {
  flameInterruptFlag = true;
}

// ================= TIMERS ========================
unsigned long lastDHT = 0;
unsigned long lastServo = 0;
unsigned long lastData = 0;
unsigned long lastHeartbeat = 0;

// =================================================
// MQ2 READING
// =================================================
int readMQ2Average() {
  long total = 0;

  for (int i = 0; i < 10; i++) {
    total += analogRead(MQ2_PIN);
    delay(5);
  }

  return total / 10;
}

// =================================================
// SERIAL COMMUNICATION - JSON ONLY
// =================================================
void sendHeartbeat() {
  Serial.print("{\"board\":\"ROOM_A\",\"type\":\"HEARTBEAT\",\"uptime\":");
  Serial.print(millis());
  Serial.println("}");
}

void sendDataPacket() {
  Serial.print("{\"board\":\"ROOM_A\",\"type\":\"DATA\",\"smoke\":");
  Serial.print(smokeRaw);

  Serial.print(",\"temp\":");

  if (isnan(currentTemp)) {
    Serial.print("null");
  } else {
    Serial.print(currentTemp, 1);
  }

  Serial.print(",\"flame\":");
  Serial.print(flameDetected ? 1 : 0);

  Serial.print(",\"warning\":");
  Serial.print(warningState ? 1 : 0);

  Serial.print(",\"critical\":");
  Serial.print(criticalState ? 1 : 0);

  Serial.print(",\"pump\":");
  Serial.print(pumpState ? 1 : 0);

  Serial.print(",\"servo\":");
  Serial.print(servoAngle);

  Serial.print(",\"sensor_fault\":");
  Serial.print(dhtFault ? 1 : 0);

  Serial.println("}");
}

// =================================================
// DHT FAULT MONITOR
// =================================================
void updateDHTFault(float reading) {

  if (isnan(reading) || reading < -40 || reading > 80) {

    dhtFailureCount++;
    dhtSuccessCount = 0;

    if (dhtFailureCount >= DHT_FAILURE_LIMIT) {
      dhtFault = true;
    }

  } else {

    dhtFailureCount = 0;

    if (dhtFault) {

      dhtSuccessCount++;

      if (dhtSuccessCount >= DHT_RECOVERY_COUNT) {
        dhtFault = false;
        dhtSuccessCount = 0;
      }

    } else {
      dhtSuccessCount = 0;
    }
  }
}

// =================================================
// ROOM CALIBRATION
// Startup text disabled - Pi serial must receive JSON
// =================================================
void calibrateRoom() {

  unsigned long startTime = millis();

  while (millis() - startTime < MQ2_STABILIZE_TIME) {

    digitalWrite(LED_GREEN, HIGH);
    digitalWrite(LED_RED, LOW);
    delay(250);

    digitalWrite(LED_GREEN, LOW);
    delay(250);
  }

  long smokeTotal = 0;

  for (int i = 0; i < MQ2_SAMPLE_COUNT; i++) {

    int reading = readMQ2Average();
    smokeTotal += reading;

    delay(MQ2_SAMPLE_INTERVAL - 50);
  }

  smokeBaseline = (float)smokeTotal / MQ2_SAMPLE_COUNT;

  float warningDelta = smokeBaseline * 0.20;

  if (warningDelta < MQ2_MIN_WARNING_DELTA)
    warningDelta = MQ2_MIN_WARNING_DELTA;

  float criticalDelta = smokeBaseline * 0.40;

  if (criticalDelta < MQ2_MIN_CRITICAL_DELTA)
    criticalDelta = MQ2_MIN_CRITICAL_DELTA;

  smokeWarningThreshold = smokeBaseline + warningDelta;
  smokeCriticalThreshold = smokeBaseline + criticalDelta;

  if (smokeWarningThreshold > 1023)
    smokeWarningThreshold = 1023;

  if (smokeCriticalThreshold > 1023)
    smokeCriticalThreshold = 1023;

  // Temperature baseline calibration
  float tempTotal = 0;
  int validTempCount = 0;

  for (int i = 0; i < 10; i++) {

    float t = dht.readTemperature();

    if (!isnan(t) && t >= -40 && t <= 80) {
      tempTotal += t;
      validTempCount++;
    }

    delay(2000);
  }

  if (validTempCount > 0) {

    temperatureBaseline = tempTotal / validTempCount;

    tempWarningThreshold =
      temperatureBaseline + TEMP_WARNING_DELTA;

    tempCriticalThreshold =
      temperatureBaseline + TEMP_CRITICAL_DELTA;

  } else {
    dhtFault = true;
  }

  digitalWrite(LED_GREEN, HIGH);
  digitalWrite(LED_RED, LOW);
}

// =================================================
// SETUP
// =================================================
void setup() {

  wdt_disable();

  Serial.begin(115200);

  pinMode(MQ2_PIN, INPUT);
  pinMode(FLAME_PIN, INPUT);

  pinMode(PUMP, OUTPUT);
  pinMode(BUZZER, OUTPUT);
  pinMode(LED_RED, OUTPUT);
  pinMode(LED_GREEN, OUTPUT);

  // Safe initial state
  digitalWrite(PUMP, PUMP_OFF);
  digitalWrite(BUZZER, LOW);
  digitalWrite(LED_RED, LOW);
  digitalWrite(LED_GREEN, HIGH);

  dht.begin();

  fireServo.attach(SERVO_PIN);
  fireServo.write(servoAngle);

  delay(1000);

  // Flame sensor interrupt
  attachInterrupt(
    digitalPinToInterrupt(FLAME_PIN),
    flameISR,
    FALLING
  );

  calibrateRoom();

  // Watchdog starts after calibration
  wdt_enable(WDTO_2S);

  lastDHT = millis();
  lastServo = millis();
  lastData = millis();
  lastHeartbeat = millis();
}

// =================================================
// MAIN LOOP
// =================================================
void loop() {

  wdt_reset();

  unsigned long now = millis();

  // ---------------- DHT22 ----------------
  if (now - lastDHT >= DHT_INTERVAL) {

    lastDHT = now;

    float t = dht.readTemperature();

    updateDHTFault(t);

    if (!isnan(t) && t >= -40 && t <= 80) {
      currentTemp = t;
    }
  }

  // ---------------- MQ2 ----------------
  smokeRaw = readMQ2Average();

  // ---------------- FLAME SENSOR ----------------
  bool flameRaw = (digitalRead(FLAME_PIN) == FLAME_ACTIVE);

  bool flameEvent = false;

  if (flameInterruptFlag) {
    flameInterruptFlag = false;
    flameEvent = true;
  }

  if (flameEvent && flameRaw) {
    flameCount++;
    flameClearCount = 0;

  } else if (flameRaw) {
    flameCount++;
    flameClearCount = 0;

  } else {

    flameCount = 0;

    if (flameDetected)
      flameClearCount++;
  }

  // Flame confirmation
  if (flameCount >= FLAME_CONFIRM_COUNT) {
    flameDetected = true;
  }

  // Flame clear confirmation
  if (flameDetected && flameClearCount >= FLAME_CLEAR_COUNT) {
    flameDetected = false;
    flameCount = 0;
    flameClearCount = 0;
  }

  // ---------------- SMOKE ----------------
  bool smokeWarning =
    smokeRaw >= smokeWarningThreshold;

  bool smokeCriticalRaw =
    smokeRaw >= smokeCriticalThreshold ||
    smokeRaw >= MQ2_ABSOLUTE_CRITICAL;

  if (smokeCriticalRaw)
    smokeCriticalCount++;
  else
    smokeCriticalCount = 0;

  smokeCritical =
    (smokeCriticalCount >= 3);

  // ---------------- TEMPERATURE ----------------
  bool tempWarningRaw = false;
  bool tempCriticalRaw = false;

  if (!isnan(currentTemp)) {

    tempCriticalRaw =
      currentTemp >= TEMP_ABSOLUTE_CRITICAL;

    if (!isnan(temperatureBaseline)) {

      tempWarningRaw =
        currentTemp >= tempWarningThreshold;

      if (currentTemp >= tempCriticalThreshold)
        tempCriticalRaw = true;
    }
  }

  if (tempCriticalRaw)
    tempCriticalCount++;
  else
    tempCriticalCount = 0;

  tempCritical =
    (tempCriticalCount >= 2);

  // ---------------- OVERALL STATUS ----------------
  warningState =
    smokeWarning || tempWarningRaw;

  criticalState =
    flameDetected || smokeCritical || tempCritical;

  // ---------------- OUTPUT CONTROL ----------------
  if (criticalState) {

    digitalWrite(LED_RED, HIGH);
    digitalWrite(LED_GREEN, LOW);
    digitalWrite(BUZZER, HIGH);

    // Pump only on confirmed flame
    if (flameDetected) {
      digitalWrite(PUMP, PUMP_ON);
      pumpState = true;
    } else {
      digitalWrite(PUMP, PUMP_OFF);
      pumpState = false;
    }

  } else if (warningState) {

    digitalWrite(LED_RED, HIGH);
    digitalWrite(LED_GREEN, LOW);
    digitalWrite(BUZZER, LOW);

    digitalWrite(PUMP, PUMP_OFF);
    pumpState = false;

  } else {

    digitalWrite(LED_RED, LOW);
    digitalWrite(LED_GREEN, HIGH);
    digitalWrite(BUZZER, LOW);

    digitalWrite(PUMP, PUMP_OFF);
    pumpState = false;
  }

  // ---------------- SERVO SCANNING ----------------
  if (!criticalState &&
      now - lastServo >= SERVO_INTERVAL) {

    lastServo = now;

    servoAngle += servoDirection * 2;

    if (servoAngle >= 160) {
      servoAngle = 160;
      servoDirection = -1;
    }

    if (servoAngle <= 20) {
      servoAngle = 20;
      servoDirection = 1;
    }

    fireServo.write(servoAngle);
  }

  // Freeze servo during emergency
  if (criticalState) {
    fireServo.write(servoAngle);
  }

  // ---------------- PI DATA ----------------
  if (now - lastData >= DATA_INTERVAL) {
    lastData = now;
    sendDataPacket();
  }

  // ---------------- HEARTBEAT ----------------
  if (now - lastHeartbeat >= HEARTBEAT_INTERVAL) {
    lastHeartbeat = now;
    sendHeartbeat();
  }

  wdt_reset();
}
