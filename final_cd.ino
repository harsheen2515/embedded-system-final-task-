
#include <Wire.h>
#include <WiFiNINA.h>
#include <WiFiUdp.h>
#include <Adafruit_SleepyDog.h>

// ==================================================
// ROOM C + ROOM D FINAL INTEGRATED SYSTEM
// Arduino Nano 33 IoT
// ==================================================

// ---------------- WIFI ----------------
char WIFI_SSID[] = "HARSHEEN";
char WIFI_PASS[] = "harsheen2515";

IPAddress PI_IP(172, 20, 10, 13);
const unsigned int PI_UDP_PORT = 5005;

WiFiUDP udp;
bool udpStarted = false;
const unsigned int UDP_LOCAL_PORT = 5006;

// ---------------- ROOM C: MPU6050 ----------------
#define MPU_ADDR 0x68

#define GREEN_LED 4
#define RED_LED 5
#define BUZZER 6

float baseX = 0;
float baseY = 0;
float baseZ = 0;

float vibration = 0;

const int THRESHOLD = 4500;

bool alertActive = false;
unsigned long alertStart = 0;
const unsigned long ALERT_DURATION = 3000;

bool mpuFault = false;
int mpuFailureCount = 0;

// ---------------- ROOM D: ULTRASONIC ----------------
#define ENTRY_TRIG 7
#define ENTRY_ECHO 8

#define EXIT_TRIG 9
#define EXIT_ECHO 10

int peopleInside = 0;
int entryCount = 0;
int exitCount = 0;

// Prevent repeated counting while someone stays in front
bool entryBlocked = false;
bool exitBlocked = false;

const int DETECT_DISTANCE = 50;
const int REARM_DISTANCE = 70;

// Stagger readings
unsigned long lastEntryRead = 0;
unsigned long lastExitRead = 0;

const unsigned long SENSOR_INTERVAL = 60;

float entryDistance = 999;
float exitDistance = 999;

bool entrySensorFault = false;
bool exitSensorFault = false;

// ---------------- TIMING ----------------
unsigned long lastDashboard = 0;
unsigned long lastData = 0;
unsigned long lastHeartbeat = 0;
unsigned long lastWiFiAttempt = 0;

const unsigned long DASHBOARD_INTERVAL = 1000;
const unsigned long DATA_INTERVAL = 1000;
const unsigned long HEARTBEAT_INTERVAL = 2000;
const unsigned long WIFI_RETRY_INTERVAL = 10000;

// ==================================================
// MPU6050 READ
// ==================================================

bool readMPU(int16_t &x, int16_t &y, int16_t &z) {

  Wire.beginTransmission(MPU_ADDR);
  Wire.write(0x3B);

  if (Wire.endTransmission(false) != 0)
    return false;

  uint8_t received = Wire.requestFrom(
    MPU_ADDR, (uint8_t)6, (uint8_t)true);

  if (received != 6 || Wire.available() < 6)
    return false;

  x = ((int16_t)Wire.read() << 8) | Wire.read();
  y = ((int16_t)Wire.read() << 8) | Wire.read();
  z = ((int16_t)Wire.read() << 8) | Wire.read();

  return true;
}

// ==================================================
// ULTRASONIC DISTANCE
// ==================================================

float getDistance(int trigPin, int echoPin) {

  digitalWrite(trigPin, LOW);
  delayMicroseconds(3);

  digitalWrite(trigPin, HIGH);
  delayMicroseconds(10);
  digitalWrite(trigPin, LOW);

  unsigned long duration = pulseIn(echoPin, HIGH, 25000);

  if (duration == 0)
    return 999;

  return duration * 0.0343 / 2.0;
}

// ==================================================
// ROOM C: EARTHQUAKE DETECTION
// ==================================================

void updateEarthquake() {

  int16_t x, y, z;

  if (!readMPU(x, y, z)) {

    mpuFailureCount++;

    if (mpuFailureCount >= 5)
      mpuFault = true;

    return;
  }

  mpuFailureCount = 0;
  mpuFault = false;

  float dx = abs(x - baseX);
  float dy = abs(y - baseY);
  float dz = abs(z - baseZ);

  vibration = max(dx, max(dy, dz));

  if (vibration > THRESHOLD && !alertActive) {

    alertActive = true;
    alertStart = millis();

    Serial.println("EARTHQUAKE ALERT!");
  }

  if (alertActive &&
      millis() - alertStart >= ALERT_DURATION) {

    alertActive = false;
  }

  digitalWrite(RED_LED, alertActive ? HIGH : LOW);
  digitalWrite(GREEN_LED, alertActive ? LOW : HIGH);

  if (alertActive)
    tone(BUZZER, 1500);
  else
    noTone(BUZZER);
}

// ==================================================
// ROOM D: ENTRY
// ==================================================

void updateEntry() {

  if (millis() - lastEntryRead < SENSOR_INTERVAL)
    return;

  lastEntryRead = millis();

  entryDistance = getDistance(ENTRY_TRIG, ENTRY_ECHO);

  entrySensorFault = (entryDistance == 999);

  // Count only one time while detection remains active
  if (entryDistance > 0 &&
      entryDistance < DETECT_DISTANCE &&
      !entryBlocked) {

    peopleInside++;
    entryCount++;

    entryBlocked = true;

    Serial.println("PERSON ENTERED ROOM D");
    Serial.print("Entry count: ");
    Serial.println(entryCount);

    Serial.print("People inside: ");
    Serial.println(peopleInside);
  }

  // Rearm only after the person/object leaves detection zone
  if (entryDistance > REARM_DISTANCE) {

    entryBlocked = false;
  }
}

// ==================================================
// ROOM D: EXIT
// ==================================================

void updateExit() {

  if (millis() - lastExitRead < SENSOR_INTERVAL)
    return;

  lastExitRead = millis();

  exitDistance = getDistance(EXIT_TRIG, EXIT_ECHO);

  exitSensorFault = (exitDistance == 999);

  // Count only one time during an active detection
  if (exitDistance > 0 &&
      exitDistance < DETECT_DISTANCE &&
      !exitBlocked) {

    exitBlocked = true;

    if (peopleInside > 0) {

      peopleInside--;
      exitCount++;

      Serial.println("PERSON EXITED ROOM D");

      Serial.print("Exit count: ");
      Serial.println(exitCount);

      Serial.print("People inside: ");
      Serial.println(peopleInside);
    }
  }

  // Rearm only after exit zone is clear
  if (exitDistance > REARM_DISTANCE) {

    exitBlocked = false;
  }
}

// ==================================================
// WIFI CONNECTION
// ==================================================

void maintainWiFi() {

  if (WiFi.status() == WL_CONNECTED) {

    if (!udpStarted) {

      if (udp.begin(UDP_LOCAL_PORT)) {

        udpStarted = true;

        Serial.println("UDP INITIALIZED SUCCESSFULLY");

        Serial.print("Nano IP: ");
        Serial.println(WiFi.localIP());

      } else {

        Serial.println("UDP INITIALIZATION FAILED");
      }
    }

    return;
  }

  udpStarted = false;

  if (millis() - lastWiFiAttempt >= WIFI_RETRY_INTERVAL) {

    lastWiFiAttempt = millis();

    Serial.println("--------------------------------");
    Serial.println("WiFi connection attempt...");
    Serial.print("SSID: ");
    Serial.println(WIFI_SSID);

    int status = WiFi.begin(WIFI_SSID, WIFI_PASS);

    Serial.print("WiFi.begin result: ");
    Serial.println(status);

    Serial.print("WiFi status code: ");
    Serial.println(WiFi.status());
  }
}

// ==================================================
// UDP TRANSMISSION
// ==================================================

void sendUDP(String packet) {

  if (WiFi.status() != WL_CONNECTED || !udpStarted)
    return;

  if (udp.beginPacket(PI_IP, PI_UDP_PORT) == 1) {

    udp.print(packet);

    udp.endPacket();
  }
}

// ==================================================
// SEND ROOM C + ROOM D DATA
// ==================================================

void sendRoomCDData() {

  if (millis() - lastData < DATA_INTERVAL)
    return;

  lastData = millis();

  // -------- ROOM C --------

  String roomC = "{\"board\":\"ROOM_C\",\"type\":\"DATA\"";

  roomC += ",\"vibration\":";
  roomC += String(vibration, 1);

  roomC += ",\"earthquake\":";
  roomC += alertActive ? "true" : "false";

  roomC += ",\"sensor_fault\":";
  roomC += mpuFault ? "true" : "false";

  roomC += ",\"status\":\"";
  roomC += mpuFault ? "SENSOR_FAULT" :
           alertActive ? "EARTHQUAKE_ALERT" : "NORMAL";

  roomC += "\",\"uptime\":";
  roomC += millis() / 1000;

  roomC += "}";

  // -------- ROOM D --------

  String roomD = "{\"board\":\"ROOM_D\",\"type\":\"DATA\"";

  roomD += ",\"people_inside\":";
  roomD += peopleInside;

  roomD += ",\"entry_count\":";
  roomD += entryCount;

  roomD += ",\"exit_count\":";
  roomD += exitCount;

  roomD += ",\"occupied\":";
  roomD += peopleInside > 0 ? "true" : "false";

  roomD += ",\"entry_sensor_fault\":";
  roomD += entrySensorFault ? "true" : "false";

  roomD += ",\"exit_sensor_fault\":";
  roomD += exitSensorFault ? "true" : "false";

  roomD += ",\"status\":\"";
  roomD += (entrySensorFault || exitSensorFault) ?
           "SENSOR_FAULT" :
           peopleInside > 0 ? "OCCUPIED" : "EMPTY";

  roomD += "\",\"uptime\":";
  roomD += millis() / 1000;

  roomD += "}";

  Serial.println(roomC);
  Serial.println(roomD);

  sendUDP(roomC);
  sendUDP(roomD);
}

// ==================================================
// HEARTBEAT
// ==================================================

void sendHeartbeat() {

  if (millis() - lastHeartbeat < HEARTBEAT_INTERVAL)
    return;

  lastHeartbeat = millis();

  String heartbeat =
    "{\"board\":\"ROOM_CD\",\"type\":\"HEARTBEAT\",\"uptime\":";

  heartbeat += millis() / 1000;
  heartbeat += "}";

  sendUDP(heartbeat);
}

// ==================================================
// SERIAL DASHBOARD
// ==================================================

void printDashboard() {

  if (millis() - lastDashboard < DASHBOARD_INTERVAL)
    return;

  lastDashboard = millis();

  Serial.println();
  Serial.println("========================================");
  Serial.println(" SMART EMERGENCY MONITORING SYSTEM");
  Serial.println("========================================");

  Serial.println("[ ROOM C - EARTHQUAKE MONITOR ]");

  Serial.print("Vibration Amplitude : ");
  Serial.println(vibration);

  Serial.print("Earthquake Status   : ");
  Serial.println(alertActive ? "DETECTED" : "NORMAL");

  Serial.print("Safety Indicator    : ");
  Serial.println(alertActive ? "RED ALERT" : "GREEN");

  Serial.print("Buzzer             : ");
  Serial.println(alertActive ? "ACTIVE" : "OFF");

  Serial.print("MPU Sensor Fault   : ");
  Serial.println(mpuFault ? "YES" : "NO");

  Serial.println();
  Serial.println("[ ROOM D - OCCUPANCY MONITOR ]");

  Serial.print("Total Entry        : ");
  Serial.println(entryCount);

  Serial.print("Total Exit         : ");
  Serial.println(exitCount);

  Serial.print("People Inside      : ");
  Serial.println(peopleInside);

  Serial.print("Entry Sensor Fault : ");
  Serial.println(entrySensorFault ? "YES" : "NO");

  Serial.print("Exit Sensor Fault  : ");
  Serial.println(exitSensorFault ? "YES" : "NO");

  Serial.print("WiFi Status       : ");
  Serial.println(WiFi.status() == WL_CONNECTED ?
             "CONNECTED" : "DISCONNECTED");

  Serial.print("UDP Status        : ");
  Serial.println(udpStarted ? "READY" : "NOT READY");

  Serial.println("----------------------------------------");
  Serial.println("System Status      : MONITORING ACTIVE");
  Serial.println("========================================");
}

// ==================================================
// SETUP
// ==================================================

void setup() {

  Serial.begin(115200);
  Watchdog.enable(8000);

  Wire.begin();

  pinMode(GREEN_LED, OUTPUT);
  pinMode(RED_LED, OUTPUT);
  pinMode(BUZZER, OUTPUT);

  pinMode(ENTRY_TRIG, OUTPUT);
  pinMode(ENTRY_ECHO, INPUT);

  pinMode(EXIT_TRIG, OUTPUT);
  pinMode(EXIT_ECHO, INPUT);

  digitalWrite(ENTRY_TRIG, LOW);
  digitalWrite(EXIT_TRIG, LOW);

  // Wake MPU6050
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(0x6B);
  Wire.write(0x00);
  Wire.endTransmission();

  // Calibrate earthquake sensor
  Serial.println("Calibrating Earthquake Sensor...");
  Serial.println("Keep MPU6050 stable.");

  long sumX = 0;
  long sumY = 0;
  long sumZ = 0;

  int validSamples = 0;

  for (int i = 0; i < 200; i++) {

    Watchdog.reset();

    int16_t x, y, z;

    if (readMPU(x, y, z)) {

      sumX += x;
      sumY += y;
      sumZ += z;

      validSamples++;
    }

    delay(10);
  }

  if (validSamples > 0) {

    baseX = sumX / (float)validSamples;
    baseY = sumY / (float)validSamples;
    baseZ = sumZ / (float)validSamples;

    mpuFault = false;

  } else {

    mpuFault = true;
  }

  Serial.println("Calibration Complete!");

  digitalWrite(GREEN_LED, HIGH);
  digitalWrite(RED_LED, LOW);
  noTone(BUZZER);

  Serial.println("ROOM C READY");
  Serial.println("ROOM D READY");
  Serial.println("SYSTEM MONITORING STARTED");

  lastWiFiAttempt = millis() - WIFI_RETRY_INTERVAL;
}

// ==================================================
// MAIN LOOP
// ==================================================

void loop() {

  Watchdog.reset();

  maintainWiFi();

  updateEarthquake();

  updateEntry();
  updateExit();

  sendRoomCDData();
  sendHeartbeat();

  printDashboard();
}
