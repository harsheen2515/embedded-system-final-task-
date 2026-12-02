
#include <avr/wdt.h>

// ================================================
// ROOM B - FLOOD + SOS FINAL INTEGRATION
// Arduino UNO
// ================================================

// Water Sensor
#define WATER_SENSOR A0

// Flood System
#define FLOOD_RELAY 8
#define FLOOD_BUZZER 6
#define FLOOD_RED_LED 5
#define FLOOD_GREEN_LED 4

// SOS System
#define SOS_BUTTON 13
#define SOS_BUZZER 10
#define SOS_RED_LED 3
#define SOS_GREEN_LED 2

// Relay Active LOW
#define RELAY_ON LOW
#define RELAY_OFF HIGH

// Water thresholds
#define WATER_THRESHOLD 400
#define WATER_CLEAR_THRESHOLD 350

// Timing
#define DEBOUNCE_DELAY 50
#define DASHBOARD_INTERVAL 1000
#define DATA_INTERVAL 1000
#define HEARTBEAT_INTERVAL 2000

// ================================================
// STATES
// ================================================

bool floodState = false;
bool sosState = false;

bool lastButtonReading = HIGH;
bool stableButtonState = HIGH;

unsigned long lastDebounceTime = 0;
unsigned long lastDashboard = 0;
unsigned long lastData = 0;
unsigned long lastHeartbeat = 0;
unsigned long lastSensorCheck = 0;

int waterValue = 0;

// Water sensor fault monitoring
bool waterSensorFault = false;
int extremeReadingCount = 0;

// ================================================
// SETUP
// ================================================

void setup() {

  // Watchdog disabled during setup
  wdt_disable();

  Serial.begin(115200);

  pinMode(WATER_SENSOR, INPUT);

  pinMode(FLOOD_RELAY, OUTPUT);
  pinMode(FLOOD_BUZZER, OUTPUT);
  pinMode(FLOOD_RED_LED, OUTPUT);
  pinMode(FLOOD_GREEN_LED, OUTPUT);

  pinMode(SOS_BUTTON, INPUT_PULLUP);
  pinMode(SOS_BUZZER, OUTPUT);
  pinMode(SOS_RED_LED, OUTPUT);
  pinMode(SOS_GREEN_LED, OUTPUT);

  // Safe initial states
  digitalWrite(FLOOD_RELAY, RELAY_OFF);

  digitalWrite(FLOOD_BUZZER, LOW);
  digitalWrite(FLOOD_RED_LED, LOW);
  digitalWrite(FLOOD_GREEN_LED, HIGH);

  digitalWrite(SOS_BUZZER, LOW);
  digitalWrite(SOS_RED_LED, LOW);
  digitalWrite(SOS_GREEN_LED, HIGH);

  waterValue = analogRead(WATER_SENSOR);

  Serial.println();
  Serial.println("==================================");
  Serial.println(" ROOM B SAFETY SYSTEM");
  Serial.println("==================================");
  Serial.println("Flood System : READY");
  Serial.println("SOS System   : READY");
  Serial.println("Water Sensor : A0");
  Serial.println("Pump Relay  : D8");
  Serial.println("SOS Button  : D13");
  Serial.println("Serial      : 115200");
  Serial.println("==================================");

  // Start watchdog after setup
  wdt_enable(WDTO_2S);
}

// ================================================
// SOS BUTTON - DEBOUNCE
// ================================================

void checkSOSButton() {

  bool reading = digitalRead(SOS_BUTTON);

  if (reading != lastButtonReading) {
    lastDebounceTime = millis();
  }

  if (millis() - lastDebounceTime >= DEBOUNCE_DELAY) {

    if (reading != stableButtonState) {

      stableButtonState = reading;

      // Button pressed
      if (stableButtonState == LOW) {

        sosState = !sosState;

        if (sosState) {
          Serial.println("SOS EMERGENCY ACTIVATED");
        } else {
          Serial.println("SOS DEACTIVATED");
        }
      }
    }
  }

  lastButtonReading = reading;
}

// ================================================
// WATER SENSOR FAULT CHECK
// ================================================

void checkWaterSensorFault() {

  if (millis() - lastSensorCheck >= 1000) {

    lastSensorCheck = millis();

    waterValue = analogRead(WATER_SENSOR);

    // Detect persistent extreme readings
    if (waterValue <= 1 || waterValue >= 1022) {
      extremeReadingCount++;
    } else {
      extremeReadingCount = 0;
    }

    // Extreme reading sustained for approximately 10 seconds
    if (extremeReadingCount >= 10) {
      waterSensorFault = true;
    } else if (extremeReadingCount == 0) {
      waterSensorFault = false;
    }
  }
}

// ================================================
// FLOOD SYSTEM
// ================================================

void checkFloodSystem() {

  waterValue = analogRead(WATER_SENSOR);

  // Flood activation
  if (!floodState && waterValue >= WATER_THRESHOLD) {
    floodState = true;
    Serial.println("FLOOD EMERGENCY DETECTED");
  }

  // Flood clear with hysteresis
  if (floodState && waterValue <= WATER_CLEAR_THRESHOLD) {
    floodState = false;
    Serial.println("WATER LEVEL NORMAL");
  }

  if (floodState) {

    digitalWrite(FLOOD_RELAY, RELAY_ON);
    digitalWrite(FLOOD_BUZZER, HIGH);

    digitalWrite(FLOOD_RED_LED, HIGH);
    digitalWrite(FLOOD_GREEN_LED, LOW);

  } else {

    digitalWrite(FLOOD_RELAY, RELAY_OFF);
    digitalWrite(FLOOD_BUZZER, LOW);

    digitalWrite(FLOOD_RED_LED, LOW);
    digitalWrite(FLOOD_GREEN_LED, HIGH);
  }
}

// ================================================
// SOS SYSTEM
// ================================================

void updateSOSSystem() {

  if (sosState) {

    digitalWrite(SOS_BUZZER, HIGH);
    digitalWrite(SOS_RED_LED, HIGH);
    digitalWrite(SOS_GREEN_LED, LOW);

  } else {

    digitalWrite(SOS_BUZZER, LOW);
    digitalWrite(SOS_RED_LED, LOW);
    digitalWrite(SOS_GREEN_LED, HIGH);
  }
}

// ================================================
// OVERALL STATUS
// ================================================

const char* getOverallStatus() {

  if (floodState && sosState) {
    return "FLOOD_SOS_EMERGENCY";
  }

  if (floodState) {
    return "FLOOD_EMERGENCY";
  }

  if (sosState) {
    return "MANUAL_SOS";
  }

  if (waterSensorFault) {
    return "SENSOR_FAULT";
  }

  return "NORMAL";
}

// ================================================
// JSON DATA FOR RASPBERRY PI
// ================================================

void sendRoomBData() {

  if (millis() - lastData >= DATA_INTERVAL) {

    lastData = millis();

    Serial.print("{\"board\":\"ROOM_B\",\"type\":\"DATA\"");
    Serial.print(",\"water\":");
    Serial.print(waterValue);

    Serial.print(",\"flood\":");
    Serial.print(floodState ? "true" : "false");

    Serial.print(",\"pump\":");
    Serial.print(floodState ? "true" : "false");

    Serial.print(",\"flood_buzzer\":");
    Serial.print(floodState ? "true" : "false");

    Serial.print(",\"sos\":");
    Serial.print(sosState ? "true" : "false");

    Serial.print(",\"sos_buzzer\":");
    Serial.print(sosState ? "true" : "false");

    Serial.print(",\"sensor_fault\":");
    Serial.print(waterSensorFault ? "true" : "false");

    Serial.print(",\"status\":\"");
    Serial.print(getOverallStatus());
    Serial.print("\"");

    Serial.print(",\"uptime\":");
    Serial.print(millis() / 1000);

    Serial.println("}");
  }
}

// ================================================
// HEARTBEAT
// ================================================

void sendHeartbeat() {

  if (millis() - lastHeartbeat >= HEARTBEAT_INTERVAL) {

    lastHeartbeat = millis();

    Serial.print("{\"board\":\"ROOM_B\",\"type\":\"HEARTBEAT\",\"uptime\":");
    Serial.print(millis() / 1000);
    Serial.println("}");
  }
}

// ================================================
// SERIAL DASHBOARD
// ================================================

void printDashboard() {

  if (millis() - lastDashboard >= DASHBOARD_INTERVAL) {

    lastDashboard = millis();

    Serial.println();
    Serial.println("========== ROOM B ==========");

    Serial.print("Water Sensor Value : ");
    Serial.println(waterValue);

    Serial.print("Flood Status      : ");
    Serial.println(floodState ? "WATER DETECTED" : "NORMAL / DRY");

    Serial.print("Pump Status       : ");
    Serial.println(floodState ? "ON" : "OFF");

    Serial.print("Flood Buzzer      : ");
    Serial.println(floodState ? "ON" : "OFF");

    Serial.print("SOS Status        : ");
    Serial.println(sosState ? "ACTIVE" : "INACTIVE");

    Serial.print("SOS Buzzer        : ");
    Serial.println(sosState ? "ON" : "OFF");

    Serial.print("Water Sensor Fault: ");
    Serial.println(waterSensorFault ? "YES" : "NO");

    Serial.print("Overall Status    : ");
    Serial.println(getOverallStatus());

    Serial.println("==========================");
  }
}

// ================================================
// MAIN LOOP
// ================================================

void loop() {

  // Keep watchdog alive
  wdt_reset();

  checkSOSButton();

  checkWaterSensorFault();

  checkFloodSystem();

  updateSOSSystem();

  sendRoomBData();

  sendHeartbeat();

  printDashboard();
}
