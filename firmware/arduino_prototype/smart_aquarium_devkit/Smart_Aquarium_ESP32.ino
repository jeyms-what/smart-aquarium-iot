#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <MQTT.h>                 // MQTT by 256dpi: supports QoS 1 publish/subscribe
#include <ArduinoJson.h>
#include <Preferences.h>
#include <time.h>
#include <math.h>
#include <string.h>
#include <esp_system.h>
#include <hd44780.h>
#include <hd44780ioClass/hd44780_I2Cexp.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <ESP32Servo.h>

// ============================================================
// AQUACARE - Arduino IDE bench firmware for 30-pin ESP32 DevKit
//
// Integration path:
// ESP32 -> Wi-Fi -> Mosquitto -> Node.js backend -> REST API -> Flutter
//
// This is an experimental Arduino bench target. It does not replace
// the repository's official ESP-IDF firmware baseline.
//
// Never expose this development MQTT broker to the public internet.
// ============================================================

// Keep real credentials in a local secrets.h file which is ignored by Git.
// Copy secrets.example.h to secrets.h and edit that local copy.
#if __has_include("secrets.h")
  #include "secrets.h"
#else
  #define WIFI_SSID "SET_WIFI_SSID_IN_secrets.h"
  #define WIFI_PASSWORD "SET_WIFI_PASSWORD_IN_secrets.h"
  #define MQTT_BROKER_HOST "192.168.1.100"
  #define MQTT_BROKER_PORT 1883
  #define MQTT_DEVICE_USERNAME "aquarium_001"
  #define MQTT_DEVICE_PASSWORD "SET_DEVICE_PASSWORD_IN_secrets.h"
#endif

// -------------------- DEVICE ID -------------------------------
constexpr char DEVICE_ID[] = "aquarium_001";
constexpr char MQTT_CLIENT_ID[] = "aquarium_001_esp32";

// -------------------- PIN MAP ---------------------------------
constexpr uint8_t TRIG_PIN = 18;
constexpr uint8_t ECHO_PIN = 19;
constexpr uint8_t PUMP_PIN = 27;       // MOSFET driver input ONLY
constexpr uint8_t SERVO_PIN = 26;
constexpr uint8_t TEMP_PIN = 23;       // DS18B20 DATA
constexpr uint8_t TDS_PIN = 33;        // ADC1
constexpr uint8_t PH_PIN = 34;         // ADC1, input-only
constexpr uint8_t TURBIDITY_PIN = 32;  // ADC1
constexpr uint8_t SDA_PIN = 21;
constexpr uint8_t SCL_PIN = 22;

// -------------------- MQTT TOPICS ------------------------------
char telemetryTopic[80];
char availabilityTopic[80];
char commandTopic[80];
char commandAckTopic[80];
char stateTopic[80];

// -------------------- NETWORK OBJECTS -------------------------
WiFiClient networkClient;
MQTTClient mqttClient(1536);
Preferences storage;

// -------------------- LCD / SENSOR OBJECTS --------------------
hd44780_I2Cexp lcd;
bool lcdReady = false;

OneWire oneWire(TEMP_PIN);
DallasTemperature temperatureSensor(&oneWire);

Servo feeder;
bool feederReady = false;

// -------------------- WATER LEVEL / PUMP SETTINGS --------------
constexpr float EMPTY_DISTANCE_CM = 30.0f; // Measure actual empty-tank distance.
constexpr float LOW_LEVEL_CM = 8.0f;
constexpr float TARGET_LEVEL_CM = 10.0f;
constexpr bool PUMP_IS_REFILL = true;      // false = drain pump

// Keep false until pump driver, current rating, power path, and
// plumbing have been verified. The app's pump-ON command is rejected
// while this is false. Pump-OFF remains accepted as a safe command.
constexpr bool ENABLE_PUMP = false;
constexpr uint32_t MAX_PUMP_RUN_MS = 60000UL;

// -------------------- FEEDER SETTINGS --------------------------
constexpr int SERVO_CLOSED = 20;
constexpr int SERVO_OPEN = 65;
constexpr uint32_t FEED_INTERVAL_MS = 12UL * 60UL * 60UL * 1000UL;
constexpr uint32_t FEED_OPEN_TIME_MS = 700UL;
constexpr uint32_t MANUAL_FEED_COOLDOWN_MS = 30000UL;

// -------------------- SENSOR CALIBRATION -----------------------
// Enter actual sensor-side voltage measured in pH 7.00 and 4.00
// calibration solutions. PH remains invalid until two-point calibration.
constexpr float PH7_V = 0.0f;
constexpr float PH4_V = 0.0f;

// TDS formula is an estimate; calibrate with an appropriate standard.
constexpr float TDS_FACTOR = 1.0f;

// If a 10k upper / 20k lower divider is installed, set ratio to 1.5.
// If no divider is used, 1.0 is safe ONLY if the board output is
// independently confirmed never to exceed the ESP32 ADC input range.
constexpr float TDS_DIVIDER_RATIO = 1.0f;
constexpr float PH_DIVIDER_RATIO = 1.0f;
constexpr float TURBIDITY_DIVIDER_RATIO = 1.0f;

// -------------------- SCHEDULES --------------------------------
constexpr uint32_t SENSOR_SAMPLE_INTERVAL_MS = 1000UL;
constexpr uint32_t TELEMETRY_INTERVAL_MS = 10000UL;
constexpr uint32_t WIFI_RETRY_INTERVAL_MS = 10000UL;
constexpr uint32_t MQTT_RETRY_INTERVAL_MS = 5000UL;
constexpr uint32_t DS18B20_CONVERSION_MS = 800UL;

// -------------------- GLOBAL STATE -----------------------------
float waterDepth = NAN;
float temperature = NAN;
float tds = NAN;
float ph = NAN;
float phVoltage = NAN;
float turbidityVoltage = NAN;

bool feeding = false;
bool pumpOn = false;
bool pumpFault = false;
bool pumpManualOverride = false;
bool pumpManualOn = false;
uint8_t lowLevelSamples = 0;

uint32_t lastSample = 0;
uint32_t lastTelemetry = 0;
uint32_t lastWiFiAttempt = 0;
uint32_t lastMqttAttempt = 0;
uint32_t feederOpenedAt = 0;
uint32_t pumpStartedAt = 0;
uint32_t lastFeed = 0;

bool tempConversionPending = false;
uint32_t tempRequestTime = 0;
bool timeSyncRequested = false;
bool mqttWasConnected = false;

uint64_t telemetrySequence = 0;

// MQTT library callbacks must only enqueue messages. Command execution
// and QoS 1 acknowledgements happen after mqttClient.loop() returns.
constexpr uint8_t MQTT_COMMAND_QUEUE_DEPTH = 4;
constexpr size_t MQTT_COMMAND_BUFFER_SIZE = 768;
char mqttCommandQueue[MQTT_COMMAND_QUEUE_DEPTH][MQTT_COMMAND_BUFFER_SIZE];
uint8_t mqttQueueHead = 0;
uint8_t mqttQueueTail = 0;
uint8_t mqttQueueCount = 0;
uint32_t mqttQueueDrops = 0;

// ============================================================
// TIME / NTP
// ============================================================
bool clockIsSynchronized() {
  return time(nullptr) > 1700000000;
}

void startNtpSync() {
  if (timeSyncRequested) return;

  // Backend timestamps are UTC ISO-8601 strings.
  setenv("TZ", "UTC0", 1);
  tzset();
  configTzTime("UTC0", "pool.ntp.org", "time.google.com");
  timeSyncRequested = true;
  Serial.println("NTP time synchronization requested.");
}

bool formatUtcNow(char* output, size_t outputSize) {
  time_t now = time(nullptr);
  if (now <= 1700000000) return false;

  struct tm utcTime;
  if (gmtime_r(&now, &utcTime) == nullptr) return false;

  return strftime(output, outputSize, "%Y-%m-%dT%H:%M:%SZ", &utcTime) > 0;
}

time_t parseUtcIso8601(const char* input) {
  if (input == nullptr) return 0;

  int year, month, day, hour, minute, second;
  if (sscanf(input, "%4d-%2d-%2dT%2d:%2d:%2dZ",
             &year, &month, &day, &hour, &minute, &second) != 6) {
    return 0;
  }

  if (year < 2020 || month < 1 || month > 12 ||
      day < 1 || day > 31 || hour > 23 ||
      minute > 59 || second > 60) {
    return 0;
  }

  struct tm value = {};
  value.tm_year = year - 1900;
  value.tm_mon = month - 1;
  value.tm_mday = day;
  value.tm_hour = hour;
  value.tm_min = minute;
  value.tm_sec = second;
  value.tm_isdst = 0;

  // TZ is explicitly set to UTC in startNtpSync().
  return mktime(&value);
}

void createUuid(char* output, size_t outputSize) {
  uint8_t bytes[16];
  for (size_t i = 0; i < sizeof(bytes); ++i) {
    bytes[i] = static_cast<uint8_t>(esp_random() & 0xFF);
  }

  // RFC 4122 version 4 / variant bits.
  bytes[6] = (bytes[6] & 0x0F) | 0x40;
  bytes[8] = (bytes[8] & 0x3F) | 0x80;

  snprintf(output, outputSize,
           "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
           bytes[0], bytes[1], bytes[2], bytes[3],
           bytes[4], bytes[5], bytes[6], bytes[7],
           bytes[8], bytes[9], bytes[10], bytes[11],
           bytes[12], bytes[13], bytes[14], bytes[15]);
}

// ============================================================
// PERSISTENT DEVICE STATE
// ============================================================
void initializeStorage() {
  storage.begin("aquacare", false);
  telemetrySequence = storage.getULong64("seq", 0);
}

uint64_t nextTelemetrySequence() {
  telemetrySequence++;
  storage.putULong64("seq", telemetrySequence);
  return telemetrySequence;
}

bool commandWasSeen(const char* commandId) {
  for (uint8_t i = 0; i < 8; ++i) {
    String key = "cmd" + String(i);
    String saved = storage.getString(key.c_str(), "");
    if (saved.equals(commandId)) return true;
  }
  return false;
}

void rememberCommand(const char* commandId) {
  uint8_t index = storage.getUChar("cmdidx", 0) % 8;
  String key = "cmd" + String(index);
  storage.putString(key.c_str(), commandId);
  storage.putUChar("cmdidx", (index + 1) % 8);
}

// ============================================================
// LCD: update only changed lines; do not clear during page turns.
// ============================================================
void lcdLine(uint8_t row, const char* message) {
  if (!lcdReady || row > 1) return;

  static char previous[2][17] = {{0}, {0}};
  char padded[17];
  snprintf(padded, sizeof(padded), "%-16.16s", message);

  if (strcmp(previous[row], padded) == 0) return;
  strcpy(previous[row], padded);

  lcd.setCursor(0, row);
  lcd.print(padded);
}

// ============================================================
// DS18B20: asynchronous conversion
// ============================================================
void startTemperatureConversion() {
  temperatureSensor.requestTemperatures();
  tempRequestTime = millis();
  tempConversionPending = true;
}

void serviceTemperatureSensor() {
  if (!tempConversionPending) return;
  if (millis() - tempRequestTime < DS18B20_CONVERSION_MS) return;

  float value = temperatureSensor.getTempCByIndex(0);
  if (value == DEVICE_DISCONNECTED_C || !isfinite(value) ||
      value < 0.0f || value > 55.0f) {
    temperature = NAN;
  } else {
    temperature = value;
  }

  tempConversionPending = false;
  startTemperatureConversion();
}

// ============================================================
// ANALOG SENSOR VOLTAGE
// ============================================================
float readVoltage(uint8_t pin, float dividerRatio) {
  constexpr int SAMPLES = 24;
  uint32_t totalMillivolts = 0;

  for (int i = 0; i < SAMPLES; ++i) {
    totalMillivolts += analogReadMilliVolts(pin);
    delayMicroseconds(150);
  }

  float adcVoltage = (totalMillivolts / (float)SAMPLES) / 1000.0f;
  return adcVoltage * dividerRatio;
}

// ============================================================
// HC-SR04 WATER DEPTH
// ============================================================
float readWaterLevel() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  unsigned long duration = pulseIn(ECHO_PIN, HIGH, 30000UL);
  if (duration == 0) return NAN;

  float distance = duration * 0.0343f / 2.0f;
  if (distance < 2.0f || distance > EMPTY_DISTANCE_CM + 2.0f) {
    return NAN;
  }

  return fmaxf(0.0f, EMPTY_DISTANCE_CM - distance);
}

// ============================================================
// TDS ESTIMATE
// ============================================================
float calculateTDS(float voltage, float temp) {
  if (!isfinite(voltage)) return NAN;

  float tempValue = isfinite(temp) ? temp : 25.0f;
  float coefficient = 1.0f + 0.02f * (tempValue - 25.0f);
  if (coefficient <= 0.0f) return NAN;

  float v = voltage / coefficient;
  float ppm = (133.42f * v * v * v
             - 255.86f * v * v
             + 857.39f * v) * 0.5f;

  return fmaxf(0.0f, ppm * TDS_FACTOR);
}

// ============================================================
// pH ESTIMATE
// ============================================================
float calculatePH(float voltage) {
  if (!isfinite(voltage)) return NAN;
  if (fabsf(PH4_V - PH7_V) < 0.05f) return NAN;

  float value = 7.0f + (voltage - PH7_V) * 3.0f / (PH4_V - PH7_V);
  if (value < 0.0f || value > 14.0f) return NAN;
  return value;
}

// ============================================================
// PUMP CONTROL
// ============================================================
void setPump(bool state) {
  if (state && !pumpOn) pumpStartedAt = millis();

  pumpOn = state;
  digitalWrite(PUMP_PIN, pumpOn ? HIGH : LOW);
}

void updatePump(float depth) {
  if (!ENABLE_PUMP) {
    setPump(false);
    return;
  }

  if (!isfinite(depth) || pumpFault) {
    setPump(false);
    lowLevelSamples = 0;
    return;
  }

  bool startCondition;
  bool stopCondition;

  if (PUMP_IS_REFILL) {
    startCondition = depth <= LOW_LEVEL_CM;
    stopCondition = depth >= TARGET_LEVEL_CM;
  } else {
    startCondition = depth >= TARGET_LEVEL_CM;
    stopCondition = depth <= LOW_LEVEL_CM;
  }

  if (pumpManualOverride) {
    if (!pumpManualOn || stopCondition) {
      setPump(false);
      if (stopCondition) pumpManualOn = false;
    } else {
      setPump(true);
    }
  } else {
    if (pumpOn) {
      if (stopCondition) {
        setPump(false);
        lowLevelSamples = 0;
      }
    } else if (startCondition) {
      if (++lowLevelSamples >= 3) {
        setPump(true);
        lowLevelSamples = 0;
      }
    } else {
      lowLevelSamples = 0;
    }
  }

  if (pumpOn && millis() - pumpStartedAt >= MAX_PUMP_RUN_MS) {
    setPump(false);
    pumpFault = true;
    pumpManualOn = false;
    Serial.println("PUMP TIMEOUT: output disabled; inspect pump and plumbing.");
  }
}

// ============================================================
// SERVO FEEDER (non-blocking)
// ============================================================
bool startFeeding() {
  if (!feederReady || feeding) return false;

  feeding = true;
  feederOpenedAt = millis();
  lastFeed = feederOpenedAt;
  feeder.write(SERVO_OPEN);

  Serial.println("Feeder commanded OPEN.");
  return true;
}

void updateFeeder(bool manualRequest) {
  if (!feederReady) return;

  uint32_t now = millis();

  if (feeding) {
    if (now - feederOpenedAt >= FEED_OPEN_TIME_MS) {
      feeder.write(SERVO_CLOSED);
      feeding = false;
      Serial.println("Feeder commanded CLOSED.");
    }
    return;
  }

  bool manualReady = manualRequest &&
                     (now - lastFeed >= MANUAL_FEED_COOLDOWN_MS);
  bool automaticReady = now - lastFeed >= FEED_INTERVAL_MS;

  if (manualReady || automaticReady) startFeeding();
}

// ============================================================
// LCD DISPLAY
// ============================================================
void showReadings(uint8_t page) {
  if (!lcdReady) return;

  char line1[32];
  char line2[32];

  if (page == 0) {
    if (isfinite(waterDepth)) snprintf(line1, sizeof(line1), "Water: %.1f cm", waterDepth);
    else strcpy(line1, "Water: No echo");

    if (isfinite(temperature)) snprintf(line2, sizeof(line2), "Temp: %.1f C", temperature);
    else strcpy(line2, "Temp: Error");
  } else if (page == 1) {
    if (isfinite(tds)) snprintf(line1, sizeof(line1), "TDS: %.0f ppm", tds);
    else strcpy(line1, "TDS: Error");

    if (isfinite(ph)) snprintf(line2, sizeof(line2), "pH: %.2f", ph);
    else strcpy(line2, "pH: Calibrate");
  } else {
    if (isfinite(turbidityVoltage)) snprintf(line1, sizeof(line1), "Turbidity: %.2fV", turbidityVoltage);
    else strcpy(line1, "Turbidity: Error");

    if (!ENABLE_PUMP) strcpy(line2, "Pump: DISABLED");
    else if (pumpFault) strcpy(line2, "Pump: TIMEOUT");
    else strcpy(line2, pumpOn ? "Pump: ON" : "Pump: OFF");
  }

  lcdLine(0, line1);
  lcdLine(1, line2);
}

// ============================================================
// MQTT TELEMETRY
// ============================================================
void addReading(JsonObject readings, const char* name,
                float value, const char* unit) {
  JsonObject item = readings.createNestedObject(name);

  if (isfinite(value)) {
    item["value"] = value;
    item["valid"] = true;
  } else {
    item["value"] = nullptr;
    item["valid"] = false;
  }

  item["unit"] = unit;
}

bool publishTelemetry() {
  if (!mqttClient.connected()) return false;

  char measuredAt[25];
  if (!formatUtcNow(measuredAt, sizeof(measuredAt))) {
    Serial.println("Telemetry skipped: waiting for NTP time.");
    return false;
  }

  StaticJsonDocument<1024> doc;

  doc["schema_version"] = 1;
  doc["device_id"] = DEVICE_ID;

  char eventId[37];
  createUuid(eventId, sizeof(eventId));
  doc["event_id"] = eventId;

  doc["sequence"] = nextTelemetrySequence();
  doc["measured_at"] = measuredAt;
  doc["time_quality"] = "ntp_synced";

  JsonObject readings = doc.createNestedObject("readings");

  addReading(readings, "water_temperature", temperature, "degC");
  addReading(readings, "water_level", waterDepth, "cm");
  addReading(readings, "tds", tds, "ppm");
  addReading(readings, "ph", ph, "pH");
  addReading(readings, "turbidity", turbidityVoltage, "V");

  char payload[1200];
  size_t length = serializeJson(doc, payload, sizeof(payload));

  if (length == 0 || length >= sizeof(payload)) {
    Serial.println("Telemetry JSON serialization failed.");
    return false;
  }

  // QoS 1: ask broker to acknowledge telemetry delivery.
  bool ok = mqttClient.publish(telemetryTopic, payload, false, 1);

  if (ok) {
    Serial.printf("MQTT telemetry published; sequence=%llu\n",
                  static_cast<unsigned long long>(telemetrySequence));
  } else {
    Serial.println("MQTT telemetry publish failed.");
  }

  return ok;
}

// ============================================================
// MQTT COMMAND ACKNOWLEDGEMENT
// Persist one pending ACK in NVS and retry until broker PUBACK.
// ============================================================
bool flushPendingCommandAck() {
  if (!mqttClient.connected()) return false;

  String pending = storage.getString("pendingAck", "");
  if (pending.length() == 0) return true;

  bool ok = mqttClient.publish(commandAckTopic, pending, false, 1);
  if (ok) {
    storage.remove("pendingAck");
  }

  return ok;
}

void publishCommandAck(const char* commandId,
                       const char* status,
                       const char* resultKey,
                       const char* resultValue) {
  if (!mqttClient.connected()) return;

  char occurredAt[25];
  if (!formatUtcNow(occurredAt, sizeof(occurredAt))) {
    Serial.println("Cannot ACK command: NTP time is unavailable.");
    return;
  }

  StaticJsonDocument<512> doc;
  doc["command_id"] = commandId;
  doc["device_id"] = DEVICE_ID;
  doc["status"] = status;

  // No independent physical feedback is installed. Never claim verified.
  doc["state_verified"] = false;

  JsonObject resultingState = doc.createNestedObject("resulting_state");
  if (resultKey != nullptr && resultValue != nullptr) {
    resultingState[resultKey] = resultValue;
  }
  resultingState["feedback"] = "not_installed";

  doc["occurred_at"] = occurredAt;

  String payload;
  serializeJson(doc, payload);

  // Save before attempting QoS 1 publish so a brief network failure does
  // not silently discard the device acknowledgement.
  storage.putString("pendingAck", payload);

  bool ok = flushPendingCommandAck();
  Serial.printf("Command ACK %s: %s\n",
                commandId,
                ok ? "broker acknowledged" : "queued for retry");
}

// ============================================================
// MQTT COMMAND VALIDATION / EXECUTION
// ============================================================
void enqueueMqttMessage(String &topic, String &payload) {
  if (topic != String(commandTopic)) return;

  if (payload.length() >= MQTT_COMMAND_BUFFER_SIZE ||
      mqttQueueCount >= MQTT_COMMAND_QUEUE_DEPTH) {
    mqttQueueDrops++;
    Serial.println("MQTT command queue full/oversized; command was not queued.");
    return;
  }

  payload.toCharArray(
    mqttCommandQueue[mqttQueueTail],
    MQTT_COMMAND_BUFFER_SIZE
  );

  mqttQueueTail = (mqttQueueTail + 1) % MQTT_COMMAND_QUEUE_DEPTH;
  mqttQueueCount++;
}

void processMqttCommandPayload(const char* rawPayload) {
  StaticJsonDocument<768> doc;
  DeserializationError error = deserializeJson(doc, rawPayload);

  if (error) {
    Serial.printf("Rejected malformed command JSON: %s\n", error.c_str());
    return;
  }

  const char* commandId = doc["command_id"] | "";
  const char* deviceId = doc["device_id"] | "";
  const char* command = doc["command"] | "";
  const char* issuedAtText = doc["issued_at"] | "";
  const char* expiresAtText = doc["expires_at"] | "";

  if (strlen(commandId) != 36 || strcmp(deviceId, DEVICE_ID) != 0) {
    Serial.println("Rejected command: invalid command ID or device ID.");
    return;
  }

  if (commandWasSeen(commandId)) {
    Serial.printf("Duplicate command ignored: %s\n", commandId);
    publishCommandAck(commandId, "rejected", "reason", "duplicate_command");
    return;
  }

  time_t issuedAt = parseUtcIso8601(issuedAtText);
  time_t expiresAt = parseUtcIso8601(expiresAtText);
  time_t now = time(nullptr);

  if (!clockIsSynchronized() || issuedAt == 0 || expiresAt == 0 ||
      expiresAt <= issuedAt || expiresAt - issuedAt > 60 ||
      now > expiresAt || issuedAt > now + 5) {
    rememberCommand(commandId);
    publishCommandAck(commandId, "rejected", "reason", "invalid_or_expired_time");
    return;
  }

  if (strcmp(command, "FEED_NOW") == 0) {
    if (!feederReady) {
      rememberCommand(commandId);
      publishCommandAck(commandId, "rejected", "reason", "servo_unavailable");
      return;
    }

    if (feeding) {
      rememberCommand(commandId);
      publishCommandAck(commandId, "rejected", "reason", "feeder_busy");
      return;
    }

    if (millis() - lastFeed < MANUAL_FEED_COOLDOWN_MS) {
      rememberCommand(commandId);
      publishCommandAck(commandId, "rejected", "reason", "feeding_cooldown");
      return;
    }

    bool started = startFeeding();
    rememberCommand(commandId);

    publishCommandAck(
      commandId,
      started ? "executed" : "failed",
      "feeder",
      started ? "commanded_open" : "not_started"
    );

    return;
  }

  if (strcmp(command, "SET_PUMP") == 0) {
    const char* requestedState = doc["requested_state"] | "";

    if (strcmp(requestedState, "OFF") == 0) {
      pumpManualOverride = true;
      pumpManualOn = false;
      setPump(false);
      rememberCommand(commandId);
      publishCommandAck(commandId, "executed", "pump", "commanded_off");
      return;
    }

    if (strcmp(requestedState, "ON") != 0) {
      rememberCommand(commandId);
      publishCommandAck(commandId, "rejected", "reason", "invalid_pump_target");
      return;
    }

    if (!ENABLE_PUMP) {
      rememberCommand(commandId);
      publishCommandAck(commandId, "rejected", "reason", "pump_disabled_in_firmware");
      return;
    }

    if (pumpFault || !isfinite(waterDepth)) {
      rememberCommand(commandId);
      publishCommandAck(commandId, "rejected", "reason", "pump_fault_or_invalid_level");
      return;
    }

    bool unsafe = PUMP_IS_REFILL
      ? waterDepth >= TARGET_LEVEL_CM
      : waterDepth <= LOW_LEVEL_CM;

    if (unsafe) {
      rememberCommand(commandId);
      publishCommandAck(commandId, "rejected", "reason", "water_level_interlock");
      return;
    }

    pumpManualOverride = true;
    pumpManualOn = true;
    setPump(true);
    rememberCommand(commandId);
    publishCommandAck(commandId, "executed", "pump", "commanded_on");
    return;
  }

  rememberCommand(commandId);
  publishCommandAck(commandId, "rejected", "reason", "unsupported_command");
}

void processQueuedMqttCommand() {
  if (mqttQueueCount == 0) return;

  char payload[MQTT_COMMAND_BUFFER_SIZE];
  strncpy(payload, mqttCommandQueue[mqttQueueHead], sizeof(payload) - 1);
  payload[sizeof(payload) - 1] = '\\0';

  mqttQueueHead = (mqttQueueHead + 1) % MQTT_COMMAND_QUEUE_DEPTH;
  mqttQueueCount--;

  processMqttCommandPayload(payload);
}

// ============================================================
// MQTT CONNECTION
// ============================================================
void buildMqttTopics() {
  snprintf(telemetryTopic, sizeof(telemetryTopic),
           "aquarium/%s/telemetry", DEVICE_ID);
  snprintf(availabilityTopic, sizeof(availabilityTopic),
           "aquarium/%s/availability", DEVICE_ID);
  snprintf(commandTopic, sizeof(commandTopic),
           "aquarium/%s/cmd/request", DEVICE_ID);
  snprintf(commandAckTopic, sizeof(commandAckTopic),
           "aquarium/%s/cmd/ack", DEVICE_ID);
  snprintf(stateTopic, sizeof(stateTopic),
           "aquarium/%s/state", DEVICE_ID);
}

bool connectMqtt() {
  if (WiFi.status() != WL_CONNECTED || !clockIsSynchronized()) return false;
  if (mqttClient.connected()) return true;

  Serial.printf("Connecting to MQTT broker %s:%u...\n",
                MQTT_BROKER_HOST, MQTT_BROKER_PORT);

  // 256dpi Arduino MQTT configures the LWT before CONNECT.
  mqttClient.setWill(availabilityTopic, "offline", true, 1);

  bool connected = mqttClient.connect(
    MQTT_CLIENT_ID,
    MQTT_DEVICE_USERNAME,
    MQTT_DEVICE_PASSWORD
  );

  if (!connected) {
    Serial.printf("MQTT connection failed; state=%d\n", mqttClient.lastError());
    return false;
  }

  mqttClient.subscribe(commandTopic, 1);

  // Retained availability for the backend's availability event handler.
  mqttClient.publish(availabilityTopic, "online", true, 1);

  mqttWasConnected = true;
  lastTelemetry = 0;

  Serial.println("MQTT CONNECTED; subscribed to command topic.");
  return true;
}

void serviceNetwork() {
  uint32_t now = millis();

  if (WiFi.status() != WL_CONNECTED) {
    if (mqttClient.connected()) mqttClient.disconnect();

    mqttWasConnected = false;

    if (now - lastWiFiAttempt >= WIFI_RETRY_INTERVAL_MS) {
      Serial.println("Wi-Fi reconnect attempt...");
      WiFi.disconnect();
      WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
      lastWiFiAttempt = now;
    }
    return;
  }

  if (!clockIsSynchronized()) {
    if (!timeSyncRequested) startNtpSync();
    return;
  }

  if (!mqttClient.connected()) {
    mqttWasConnected = false;

    if (now - lastMqttAttempt >= MQTT_RETRY_INTERVAL_MS) {
      lastMqttAttempt = now;
      connectMqtt();
    }
    return;
  }

  mqttClient.loop();

  // Flush any saved acknowledgement before executing another queued command.
  if (flushPendingCommandAck()) {
    processQueuedMqttCommand();
  }

  if (!mqttWasConnected) {
    mqttWasConnected = true;
    Serial.println("MQTT session active.");
  }

  if (now - lastTelemetry >= TELEMETRY_INTERVAL_MS) {
    lastTelemetry = now;
    publishTelemetry();
  }
}

// ============================================================
// LCD DISPLAY PAGE TIMER
// ============================================================
void updateDisplay() {
  uint8_t page = (millis() / 4000UL) % 3;
  showReadings(page);
}

// ============================================================
// SETUP
// ============================================================
void setup() {
  Serial.begin(115200);
  delay(300);

  initializeStorage();
  buildMqttTopics();

  pinMode(PUMP_PIN, OUTPUT);
  digitalWrite(PUMP_PIN, LOW);

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  digitalWrite(TRIG_PIN, LOW);

  analogReadResolution(12);
  analogSetPinAttenuation(TDS_PIN, ADC_11db);
  analogSetPinAttenuation(PH_PIN, ADC_11db);
  analogSetPinAttenuation(TURBIDITY_PIN, ADC_11db);

  // LCD: retain the hd44780 library that worked in the user's test.
  Wire.begin(SDA_PIN, SCL_PIN);
  int lcdStatus = lcd.begin(16, 2);

  if (lcdStatus == 0) {
    lcdReady = true;
    lcd.backlight();
    lcd.clear();
    lcdLine(0, "AQUACARE");
    lcdLine(1, "Starting...");
    Serial.println("LCD READY");
  } else {
    Serial.printf("LCD initialization error: %d\n", lcdStatus);
  }

  // DS18B20 asynchronous conversion.
  temperatureSensor.begin();
  temperatureSensor.setResolution(12);
  temperatureSensor.setWaitForConversion(false);
  Serial.printf("DS18B20 detected: %u\n",
                temperatureSensor.getDeviceCount());
  startTemperatureConversion();

  // Servo.
  feeder.setPeriodHertz(50);
  feeder.attach(SERVO_PIN, 500, 2400);
  feederReady = feeder.attached();
  if (feederReady) {
    feeder.write(SERVO_CLOSED);
    Serial.println("SERVO READY");
  } else {
    Serial.println("SERVO ATTACH FAILED");
  }

  uint32_t now = millis();
  lastSample = now;
  // Permit a manual test feed after boot; automatic feed still waits 12 hours.
  lastFeed = now - MANUAL_FEED_COOLDOWN_MS;

  // Wi-Fi and MQTT.
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  lastWiFiAttempt = now;
  mqttClient.begin(MQTT_BROKER_HOST, MQTT_BROKER_PORT, networkClient);
  mqttClient.onMessage(enqueueMqttMessage);
  mqttClient.setOptions(30, true, 5000);

  Serial.println("----------------------------------------");
  Serial.println("AQUACARE ARDUINO MQTT BENCH FIRMWARE");
  Serial.printf("Device ID: %s\n", DEVICE_ID);
  Serial.printf("MQTT broker: %s:%u\n", MQTT_BROKER_HOST, MQTT_BROKER_PORT);
  Serial.println("Telemetry: aquarium/{deviceId}/telemetry");
  Serial.println("Commands: aquarium/{deviceId}/cmd/request");
  Serial.println("Pump: DISABLED by default");
  Serial.println("Send F in Serial Monitor for a local feeder test.");
  Serial.println("----------------------------------------");
}

// ============================================================
// MAIN LOOP - no long delays
// ============================================================
void loop() {
  uint32_t now = millis();

  serviceNetwork();
  serviceTemperatureSensor();

  bool manualFeedRequest = false;

  while (Serial.available()) {
    char command = Serial.read();

    if (command == 'f' || command == 'F') {
      manualFeedRequest = true;
    }

    if ((command == 'r' || command == 'R') && !pumpOn) {
      pumpFault = false;
      Serial.println("Pump fault reset.");
    }
  }

  updateFeeder(manualFeedRequest);

  if (now - lastSample >= SENSOR_SAMPLE_INTERVAL_MS) {
    lastSample = now;

    waterDepth = readWaterLevel();

    float tdsVoltage = readVoltage(TDS_PIN, TDS_DIVIDER_RATIO);
    tds = calculateTDS(tdsVoltage, temperature);

    phVoltage = readVoltage(PH_PIN, PH_DIVIDER_RATIO);
    ph = calculatePH(phVoltage);

    turbidityVoltage = readVoltage(
      TURBIDITY_PIN,
      TURBIDITY_DIVIDER_RATIO
    );

    updatePump(waterDepth);
    updateDisplay();

    Serial.printf(
      "Water: %.1f cm | Temp: %.2f C | TDS est: %.0f ppm | "
      "pH: %.2f | Turbidity: %.3f V | MQTT: %s | Pump: %s | Feeder: %s\n",
      waterDepth,
      temperature,
      tds,
      ph,
      turbidityVoltage,
      mqttClient.connected() ? "CONNECTED" : "OFFLINE",
      !ENABLE_PUMP ? "DISABLED" : (pumpFault ? "FAULT" : (pumpOn ? "ON" : "OFF")),
      feeding ? "OPEN" : "CLOSED"
    );
  }

  // MQTT library requires frequent service; Wi-Fi reconnect and telemetry
  // scheduling are handled above without long blocking delays.
  delay(2);
}
