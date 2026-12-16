/*
 * Autonomous Security Rover - main controller firmware (ESP32-S3)
 *
 * Patrols autonomously, avoids obstacles with a servo-mounted HC-SR04,
 * receives human-detection alerts from the vision pipeline over HTTP,
 * and publishes rover state to Firebase Realtime Database.
 *
 * Configure WIFI_SSID, WIFI_PASSWORD and FIREBASE_URL before flashing.
 */

#include <WiFi.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <ESP32Servo.h>

// ---------- Configuration ----------
const char* WIFI_SSID     = "YOUR_WIFI_SSID";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";
const char* FIREBASE_URL  = "YOUR_FIREBASE_RTDB_URL";  // no trailing slash
const bool  STOP_ON_HUMAN = false;  // true: halt motors on detection

// ---------- Pins ----------
constexpr int PIN_ENA = 4,  PIN_IN1 = 5,  PIN_IN2 = 6;   // left motors
constexpr int PIN_IN3 = 7,  PIN_IN4 = 8,  PIN_ENB = 9;   // right motors
constexpr int PIN_SERVO = 10;
constexpr int PIN_TRIG  = 11;
constexpr int PIN_ECHO  = 12;  // through 1k/2k divider (5V -> 3.3V)
constexpr int PIN_LED_STATUS = 13;
constexpr int PIN_LED_ALERT  = 14;

// ---------- Tuning ----------
constexpr int   DRIVE_SPEED    = 180;   // PWM 0-255
constexpr int   TURN_SPEED     = 170;
constexpr float STOP_DISTANCE  = 30.0;  // cm
constexpr unsigned long TURN_MS = 650;
constexpr unsigned long ALERT_MS = 4000;

enum class State { PATROLLING, SCANNING, TURNING, HUMAN_ALERT };
State state = State::PATROLLING;

Servo scanner;
WebServer server(80);
volatile bool humanAlert = false;
float lastDistance = 999.0;
unsigned long stateStarted = 0;
int turnDirection = 0;  // -1 left, +1 right

// ---------- Motors ----------
void setMotors(int left, int right) {
  digitalWrite(PIN_IN1, left  >= 0 ? HIGH : LOW);
  digitalWrite(PIN_IN2, left  >= 0 ? LOW  : HIGH);
  digitalWrite(PIN_IN3, right >= 0 ? HIGH : LOW);
  digitalWrite(PIN_IN4, right >= 0 ? LOW  : HIGH);
  analogWrite(PIN_ENA, abs(left));
  analogWrite(PIN_ENB, abs(right));
}
void driveForward() { setMotors(DRIVE_SPEED, DRIVE_SPEED); }
void turnLeft()     { setMotors(-TURN_SPEED, TURN_SPEED); }
void turnRight()    { setMotors(TURN_SPEED, -TURN_SPEED); }
void stopMotors()   { setMotors(0, 0); }

// ---------- Ultrasonic ----------
float readDistanceCm() {
  digitalWrite(PIN_TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(PIN_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_TRIG, LOW);
  long duration = pulseIn(PIN_ECHO, HIGH, 30000);
  if (duration == 0) return 999.0;          // no echo = clear path
  return duration * 0.0343f / 2.0f;         // speed of sound, round trip
}

float scanAt(int angle) {
  scanner.write(angle);
  delay(350);                               // let the servo settle
  return readDistanceCm();
}

// ---------- Firebase ----------
String stateName() {
  switch (state) {
    case State::PATROLLING:  return "PATROLLING";
    case State::SCANNING:    return "SCANNING";
    case State::TURNING:     return "TURNING";
    case State::HUMAN_ALERT: return "HUMAN_DETECTED";
  }
  return "UNKNOWN";
}

void publishState() {
  if (WiFi.status() != WL_CONNECTED) return;
  HTTPClient http;
  http.begin(String(FIREBASE_URL) + "/rover.json");
  http.addHeader("Content-Type", "application/json");
  String body = "{\"state\":\"" + stateName() +
                "\",\"distance_cm\":" + String(lastDistance, 1) +
                ",\"human_alert\":" + (humanAlert ? "true" : "false") +
                ",\"updated_ms\":" + String(millis()) + "}";
  http.PUT(body);
  http.end();
}

// Runs on core 0 so network latency never blocks driving on core 1.
void networkTask(void*) {
  for (;;) {
    publishState();
    vTaskDelay(pdMS_TO_TICKS(2000));
  }
}

// ---------- HTTP alert endpoint ----------
void handleEvent() {
  if (server.hasArg("type") && server.arg("type") == "human") {
    humanAlert = true;
  }
  server.send(200, "application/json", "{\"ok\":true}");
}

void enterState(State next) {
  state = next;
  stateStarted = millis();
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_ENA, OUTPUT); pinMode(PIN_IN1, OUTPUT); pinMode(PIN_IN2, OUTPUT);
  pinMode(PIN_IN3, OUTPUT); pinMode(PIN_IN4, OUTPUT); pinMode(PIN_ENB, OUTPUT);
  pinMode(PIN_TRIG, OUTPUT); pinMode(PIN_ECHO, INPUT);
  pinMode(PIN_LED_STATUS, OUTPUT); pinMode(PIN_LED_ALERT, OUTPUT);
  scanner.attach(PIN_SERVO);
  scanner.write(90);
  stopMotors();

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) delay(250);
  Serial.print("Rover IP: ");
  Serial.println(WiFi.localIP());

  server.on("/event", HTTP_GET, handleEvent);
  server.begin();
  xTaskCreatePinnedToCore(networkTask, "network", 8192, nullptr, 1, nullptr, 0);
  digitalWrite(PIN_LED_STATUS, HIGH);
  enterState(State::PATROLLING);
}

void loop() {
  server.handleClient();

  if (humanAlert && state != State::HUMAN_ALERT) {
    if (STOP_ON_HUMAN) stopMotors();
    digitalWrite(PIN_LED_ALERT, HIGH);
    enterState(State::HUMAN_ALERT);
  }

  switch (state) {
    case State::PATROLLING: {
      lastDistance = readDistanceCm();
      if (lastDistance < STOP_DISTANCE) {
        stopMotors();
        enterState(State::SCANNING);
      } else {
        driveForward();
      }
      break;
    }
    case State::SCANNING: {
      float left   = scanAt(150);
      float centre = scanAt(90);
      float right  = scanAt(30);
      scanner.write(90);
      lastDistance = centre;
      if (left < STOP_DISTANCE && centre < STOP_DISTANCE && right < STOP_DISTANCE) {
        delay(1000);                        // boxed in: wait and rescan
      } else {
        turnDirection = (left >= right) ? -1 : 1;
        if (turnDirection < 0) turnLeft(); else turnRight();
        enterState(State::TURNING);
      }
      break;
    }
    case State::TURNING: {
      if (millis() - stateStarted >= TURN_MS) {
        stopMotors();
        enterState(State::PATROLLING);
      }
      break;
    }
    case State::HUMAN_ALERT: {
      digitalWrite(PIN_LED_ALERT, (millis() / 250) % 2);
      if (!STOP_ON_HUMAN) driveForward();
      if (millis() - stateStarted >= ALERT_MS) {
        humanAlert = false;
        digitalWrite(PIN_LED_ALERT, LOW);
        enterState(State::PATROLLING);
      }
      break;
    }
  }
  delay(30);
}
