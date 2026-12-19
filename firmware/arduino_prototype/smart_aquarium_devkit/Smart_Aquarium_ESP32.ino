#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <WebServer.h>
#include <hd44780.h>
#include <hd44780ioClass/hd44780_I2Cexp.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <ESP32Servo.h>
#include <math.h>
#include <string.h>

// ============================================================
// AQUACARE - EXPERIMENTAL ARDUINO IDE BENCH PROTOTYPE
// Target: reported 30-pin ESP32 DevKit / CP2102 board.
// This is NOT the production ESP-IDF + MQTT firmware.
// Its local HTTP endpoints are for trusted-LAN bench testing only.
// ============================================================

// -------------------- PIN CONFIGURATION ----------------------
constexpr uint8_t TRIG_PIN = 18;
constexpr uint8_t ECHO_PIN = 19;
constexpr uint8_t PUMP_PIN = 27;       // MOSFET driver input only
constexpr uint8_t SERVO_PIN = 26;
constexpr uint8_t TEMP_PIN = 23;       // DS18B20 DATA
constexpr uint8_t TDS_PIN = 33;        // ADC1
constexpr uint8_t PH_PIN = 34;         // ADC1, input-only
constexpr uint8_t TURBIDITY_PIN = 32;  // ADC1
constexpr uint8_t SDA_PIN = 21;
constexpr uint8_t SCL_PIN = 22;

// -------------------- WIFI CREDENTIALS -----------------------
// Use a trusted 2.4 GHz Wi-Fi network.
// Never commit real credentials to a public repository.
const char* WIFI_SSID = "YOUR_WIFI_NAME";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";

WebServer server(80);
bool serverStarted = false;
bool wifiWasConnected = false;
uint32_t lastWiFiAttempt = 0;

// -------------------- LCD / SENSOR OBJECTS -------------------
hd44780_I2Cexp lcd;
bool lcdReady = false;

OneWire oneWire(TEMP_PIN);
DallasTemperature temperatureSensor(&oneWire);

Servo feeder;
bool feederReady = false;

// -------------------- SYSTEM SETTINGS ------------------------
// Measure from HC-SR04 face to tank bottom when tank is empty.
constexpr float EMPTY_DISTANCE_CM = 30.0f;
constexpr float LOW_LEVEL_CM = 8.0f;
constexpr float TARGET_LEVEL_CM = 10.0f;

// true = refill pump; false = drain pump.
constexpr bool PUMP_IS_REFILL = true;

// Keep false until MOSFET, pump rating, power, and plumbing
// have been verified independently.
constexpr bool ENABLE_PUMP = false;
constexpr uint32_t MAX_PUMP_RUN_MS = 60000UL;

constexpr int SERVO_CLOSED = 20;
constexpr int SERVO_OPEN = 65;
constexpr uint32_t FEED_INTERVAL = 12UL * 60UL * 60UL * 1000UL;
constexpr uint32_t FEED_OPEN_TIME = 700UL;
constexpr uint32_t FEED_COOLDOWN = 3000UL;

// -------------------- SENSOR CALIBRATION ---------------------
// Replace with measured sensor-output voltages in pH 7 and pH 4
// reference buffers. pH remains unavailable until calibrated.
constexpr float PH7_V = 0.0f;
constexpr float PH4_V = 0.0f;
constexpr float TDS_FACTOR = 1.0f;

// If a 10k (top) / 20k (bottom) divider is used, ratio is 1.5.
// Use 1.0 only when the sensor output is already safe for ESP32 ADC.
constexpr float TDS_DIVIDER_RATIO = 1.0f;
constexpr float PH_DIVIDER_RATIO = 1.0f;
constexpr float TURBIDITY_DIVIDER_RATIO = 1.0f;

// -------------------- GLOBAL STATE ---------------------------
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
uint32_t lastFeed = 0;
uint32_t feederOpenedAt = 0;
uint32_t pumpStartedAt = 0;

// DS18B20 non-blocking conversion state (12-bit conversion ~750 ms).
bool tempConversionPending = false;
uint32_t tempRequestTime = 0;
constexpr uint32_t TEMP_CONVERSION_MS = 800UL;

// ============================================================
// LCD: update only when a line changes; do not clear every page.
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
// DS18B20: asynchronous conversion keeps the loop responsive.
// ============================================================
void startTemperatureConversion() {
  temperatureSensor.requestTemperatures();
  tempRequestTime = millis();
  tempConversionPending = true;
}

void serviceTemperatureSensor() {
  if (!tempConversionPending) return;
  if (millis() - tempRequestTime < TEMP_CONVERSION_MS) return;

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

  for (int i = 0; i < SAMPLES; i++) {
    totalMillivolts += analogReadMilliVolts(pin);
    delayMicroseconds(200);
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
// TDS ESTIMATE (requires calibration against a standard)
// ============================================================
float calculateTDS(float voltage, float temp) {
  if (!isfinite(voltage)) return NAN;

  float tempValue = isfinite(temp) ? temp : 25.0f;
  float coefficient = 1.0f + 0.02f * (tempValue - 25.0f);
  if (coefficient <= 0.0f) return NAN;

  float v = voltage / coefficient;
  float ppm = (133.42f * v * v * v - 255.86f * v * v + 857.39f * v) * 0.5f;
  return fmaxf(0.0f, ppm * TDS_FACTOR);
}

// ============================================================
// pH ESTIMATE (requires two-point calibration)
// ============================================================
float calculatePH(float voltage) {
  if (!isfinite(voltage)) return NAN;
  if (fabsf(PH4_V - PH7_V) < 0.05f) return NAN;

  float value = 7.0f + (voltage - PH7_V) * (4.0f - 7.0f) / (PH4_V - PH7_V);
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

  // Fail safe when the level sensor has no valid reading.
  if (!isfinite(depth)) {
    setPump(false);
    pumpManualOverride = false;
    pumpManualOn = false;
    lowLevelSamples = 0;
    return;
  }

  if (pumpFault) {
    setPump(false);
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
    Serial.println("PUMP TIMEOUT: check pump and plumbing.");
  }
}

// ============================================================
// SERVO FEEDER (non-blocking)
// ============================================================
void startFeeding() {
  if (!feederReady || feeding) return;

  feeding = true;
  feederOpenedAt = millis();
  lastFeed = feederOpenedAt;
  feeder.write(SERVO_OPEN);
  Serial.println("FEEDER OPENED");
}

void updateFeeder(bool manualRequest) {
  if (!feederReady) return;

  uint32_t now = millis();
  if (feeding) {
    if (now - feederOpenedAt >= FEED_OPEN_TIME) {
      feeder.write(SERVO_CLOSED);
      feeding = false;
      Serial.println("FEEDER CLOSED");
    }
    return;
  }

  bool manualReady = manualRequest && (now - lastFeed >= FEED_COOLDOWN);
  bool automaticReady = (now - lastFeed >= FEED_INTERVAL);
  if (manualReady || automaticReady) startFeeding();
}

// ============================================================
// LCD PAGES (rotate every 4 seconds)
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
// JSON HELPER
// ============================================================
String jsonFloat(float value, uint8_t decimals) {
  if (!isfinite(value)) return "null";
  return String(value, decimals);
}

// ============================================================
// LOCAL HTTP API FOR HARDWARE BENCH TESTING ONLY
// This is not the repository's production MQTT/API contract.
// No authentication: trusted LAN only; never expose to internet.
// ============================================================
void setupAquariumServer() {
  server.on("/", HTTP_GET, []() {
    server.send(200, "text/plain", "AQUACARE ESP32 BENCH PROTOTYPE ONLINE");
  });

  server.on("/api/status", HTTP_GET, []() {
    String json;
    json.reserve(360);
    json = "{";
    json += "\"temperature\":" + jsonFloat(temperature, 2);
    json += ",\"waterDepth\":" + jsonFloat(waterDepth, 2);
    json += ",\"tds\":" + jsonFloat(tds, 2);
    json += ",\"ph\":" + jsonFloat(ph, 2);
    json += ",\"phVoltage\":" + jsonFloat(phVoltage, 3);
    json += ",\"turbidityVoltage\":" + jsonFloat(turbidityVoltage, 3);
    json += ",\"pumpOn\":" + String(pumpOn ? "true" : "false");
    json += ",\"pumpEnabled\":" + String(ENABLE_PUMP ? "true" : "false");
    json += ",\"pumpFault\":" + String(pumpFault ? "true" : "false");
    json += ",\"feeding\":" + String(feeding ? "true" : "false");
    json += ",\"wifiConnected\":true}";
    server.send(200, "application/json", json);
  });

  server.on("/api/feed", HTTP_POST, []() {
    if (!feederReady) {
      server.send(503, "text/plain", "Servo unavailable");
      return;
    }
    if (feeding) {
      server.send(409, "text/plain", "Feeder is busy");
      return;
    }
    if (millis() - lastFeed < FEED_COOLDOWN) {
      server.send(429, "text/plain", "Please wait before feeding again");
      return;
    }
    startFeeding();
    server.send(200, "application/json", "{\"success\":true}");
  });

  server.on("/api/pump/on", HTTP_POST, []() {
    if (!ENABLE_PUMP) {
      server.send(403, "text/plain", "Pump disabled in firmware");
      return;
    }
    if (!isfinite(waterDepth) || pumpFault) {
      server.send(409, "text/plain", "Invalid water level or pump fault");
      return;
    }
    bool unsafe = PUMP_IS_REFILL ? (waterDepth >= TARGET_LEVEL_CM) : (waterDepth <= LOW_LEVEL_CM);
    if (unsafe) {
      server.send(409, "text/plain", "Water-level safety limit reached");
      return;
    }
    pumpManualOverride = true;
    pumpManualOn = true;
    setPump(true);
    server.send(200, "application/json", "{\"pump\":\"ON\"}");
  });

  server.on("/api/pump/off", HTTP_POST, []() {
    pumpManualOverride = true;
    pumpManualOn = false;
    setPump(false);
    server.send(200, "application/json", "{\"pump\":\"OFF\"}");
  });

  server.on("/api/pump/auto", HTTP_POST, []() {
    pumpManualOverride = false;
    pumpManualOn = false;
    server.send(200, "application/json", "{\"pumpMode\":\"AUTO\"}");
  });

  server.on("/api/pump/reset", HTTP_POST, []() {
    if (pumpOn) {
      server.send(409, "text/plain", "Turn pump off before resetting");
      return;
    }
    pumpFault = false;
    server.send(200, "application/json", "{\"pumpFault\":false}");
  });
}

// ============================================================
// WIFI MANAGEMENT
// ============================================================
void setupWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  lastWiFiAttempt = millis();
  Serial.println("Connecting to Wi-Fi...");
}

void serviceWiFi() {
  uint32_t now = millis();

  if (WiFi.status() == WL_CONNECTED) {
    if (!serverStarted) {
      server.begin();
      serverStarted = true;
    }

    if (!wifiWasConnected) {
      Serial.println("WIFI CONNECTED");
      Serial.print("ESP32 IP ADDRESS: ");
      Serial.println(WiFi.localIP());
      Serial.println("Bench-test API ready.");
      wifiWasConnected = true;
    }

    server.handleClient();
  } else {
    wifiWasConnected = false;

    if (now - lastWiFiAttempt >= 15000UL) {
      Serial.println("Retrying Wi-Fi connection...");
      WiFi.disconnect();
      WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
      lastWiFiAttempt = now;
    }
  }
}

// ============================================================
// SETUP
// ============================================================
void setup() {
  Serial.begin(115200);
  delay(300);

  pinMode(PUMP_PIN, OUTPUT);
  digitalWrite(PUMP_PIN, LOW);

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  digitalWrite(TRIG_PIN, LOW);

  analogReadResolution(12);
  analogSetPinAttenuation(TDS_PIN, ADC_11db);
  analogSetPinAttenuation(PH_PIN, ADC_11db);
  analogSetPinAttenuation(TURBIDITY_PIN, ADC_11db);

  // LCD: hd44780 library was confirmed working in the user's test.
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
    Serial.print("LCD INITIALIZATION ERROR: ");
    Serial.println(lcdStatus);
  }

  // DS18B20 non-blocking conversion.
  temperatureSensor.begin();
  temperatureSensor.setResolution(12);
  temperatureSensor.setWaitForConversion(false);
  Serial.print("DS18B20 DETECTED: ");
  Serial.println(temperatureSensor.getDeviceCount());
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
  lastFeed = now;

  setupAquariumServer();
  setupWiFi();

  Serial.println("--------------------------------");
  Serial.println("AQUACARE ARDUINO BENCH PROTOTYPE");
  Serial.println("LCD: hd44780");
  Serial.println("Temperature: asynchronous DS18B20");
  Serial.println("Servo: non-blocking feeder");
  Serial.println("LCD: changed-character updates");
  Serial.println("Automatic feeding: every 12 hours");
  Serial.println(ENABLE_PUMP ? "Pump: ENABLED" : "Pump: DISABLED");
  Serial.println("Send F in Serial Monitor to feed");
  Serial.println("Send R to reset pump fault");
  Serial.println("--------------------------------");
}

// ============================================================
// MAIN LOOP
// ============================================================
void loop() {
  uint32_t now = millis();

  // Keep local Wi-Fi server responsive.
  serviceWiFi();

  // Process completed temperature conversions.
  serviceTemperatureSensor();

  // Serial commands.
  bool manualFeedRequest = false;
  while (Serial.available()) {
    char command = Serial.read();
    if (command == 'f' || command == 'F') manualFeedRequest = true;
    if ((command == 'r' || command == 'R') && !pumpOn) {
      pumpFault = false;
      Serial.println("PUMP FAULT RESET");
    }
  }

  // Non-blocking feeder control.
  updateFeeder(manualFeedRequest);

  // Sensor sampling once per second.
  if (now - lastSample >= 1000UL) {
    lastSample = now;

    waterDepth = readWaterLevel();

    float tdsVoltage = readVoltage(TDS_PIN, TDS_DIVIDER_RATIO);
    tds = calculateTDS(tdsVoltage, temperature);

    phVoltage = readVoltage(PH_PIN, PH_DIVIDER_RATIO);
    ph = calculatePH(phVoltage);

    turbidityVoltage = readVoltage(TURBIDITY_PIN, TURBIDITY_DIVIDER_RATIO);

    updatePump(waterDepth);

    uint8_t page = (millis() / 4000UL) % 3;
    showReadings(page);

    Serial.printf(
      "Water: %.1f cm | Temp: %.2f C | TDS: %.0f ppm | pH: %.2f | Turbidity: %.3f V | Pump: %s | Feeder: %s\n",
      waterDepth,
      temperature,
      tds,
      ph,
      turbidityVoltage,
      !ENABLE_PUMP ? "DISABLED" : (pumpFault ? "FAULT" : (pumpOn ? "ON" : "OFF")),
      feeding ? "OPEN" : "CLOSED"
    );
  }
}
