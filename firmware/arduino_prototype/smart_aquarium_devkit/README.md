# Arduino IDE bench prototype — 30-pin ESP32 DevKit

**Status: experimental bench prototype.** This sketch is stored separately from the repository's official ESP-IDF firmware baseline. It captures the user's current Arduino-based breadboard wiring and is intended for controlled local hardware testing.

The physical board was reported as a 30-pin ESP32 development board using a CP2102 USB-to-UART bridge. Confirm the module marking and exact ESP32 chip before relying on this pin map for another board.

## Files

- `Smart_Aquarium_ESP32.ino` — Arduino IDE sketch for sensor sampling, LCD display, servo feeding, and a local HTTP bench-test API.

## Pin map in this sketch

| Device | ESP32 GPIO | Notes |
|---|---:|---|
| HC-SR04 TRIG | 18 | Trigger output |
| HC-SR04 ECHO | 19 | **Use a voltage divider/level shifter; never feed 5 V directly to ESP32 GPIO** |
| DS18B20 DATA | 23 | 4.7 kΩ pull-up between DATA and 3V3 |
| TDS analog output | 33 | ADC1; verify module output range |
| pH analog output | 34 | ADC1 input-only; verify module output range |
| Turbidity analog output | 32 | ADC1; verify module output range |
| SG90 servo signal | 26 | Servo signal only; use separate regulated 5 V power |
| Pump MOSFET control | 27 | Driver input only; never drive a pump directly from GPIO |
| LCD SDA | 21 | Use a bidirectional I2C level shifter if the 5 V LCD backpack pulls SDA to 5 V |
| LCD SCL | 22 | Use a bidirectional I2C level shifter if the 5 V LCD backpack pulls SCL to 5 V |

All low-voltage supply grounds must share a common reference. Keep motor current off the ESP32 and signal breadboard paths. Do not tie separate 5 V supply outputs together.

## Arduino IDE dependencies

Install these libraries through Arduino IDE Library Manager:

- **hd44780** by Bill Perry
- **OneWire**
- **DallasTemperature**
- **ESP32Servo**

The Wi-Fi and WebServer headers are supplied by the Espressif Arduino-ESP32 board package. Select the board/port that matches the actual hardware.

## Configuration before upload

Edit the sketch:

1. Set `WIFI_SSID` and `WIFI_PASSWORD` to the trusted 2.4 GHz test network. Do not commit real credentials.
2. Measure `EMPTY_DISTANCE_CM` from the HC-SR04 face to the tank bottom with the tank empty.
3. Measure the pH module's sensor-side output in pH 7.00 and pH 4.00 buffers and set `PH7_V` and `PH4_V`.
4. Set each analog `*_DIVIDER_RATIO` to match its actual divider. A 10 kΩ upper / 20 kΩ lower divider has a ratio of 1.5. A ratio of 1.0 is only safe when the module output is already within the ESP32 ADC input range.
5. Calibrate TDS with a suitable standard. The turbidity field is voltage only, not calibrated NTU.

The pump is disabled by default with `ENABLE_PUMP = false`. Keep it disabled until the pump voltage/current, MOSFET driver, flyback protection, power path, plumbing, and safe behavior have been independently checked. The pump timeout is a secondary safeguard, not a substitute for hardware protection.

## Local HTTP bench-test API

After connecting to Wi-Fi, the sketch prints the ESP32's local IP address to Serial Monitor (115200 baud).

| Method | Path | Purpose |
|---|---|---|
| GET | `/` | Prototype server health text |
| GET | `/api/status` | Current sensor and actuator-state snapshot |
| POST | `/api/feed` | Request one feeder cycle |
| POST | `/api/pump/on` | Request pump ON; rejected while pump is disabled or safety checks fail |
| POST | `/api/pump/off` | Request pump OFF |
| POST | `/api/pump/auto` | Return to automatic water-level logic |
| POST | `/api/pump/reset` | Clear a pump timeout fault when pump is off |

**Security and architecture boundary:** this prototype's local HTTP server has no authentication or TLS. Use it only on a trusted isolated LAN for bench testing; do not forward its port or expose it to the public internet. Its routes and JSON fields are not the repository's versioned backend API contract. The current Flutter app uses the Node.js API and MQTT architecture documented in `docs/mqtt-contract.md`; the Flutter app is **not integrated directly with these prototype routes**.

## Current verification boundary

The user has reported successful individual tests of the LCD using `hd44780`, DS18B20 readings, and SG90 movement. That does not establish that every sensor is calibrated, that all components operate together without power interference, or that the sketch has been compiled against the user's exact Arduino-ESP32/core/library versions. Record actual serial logs, measured voltages, calibration standards, and hardware test results before marking integration complete.
