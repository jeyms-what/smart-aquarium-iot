# Firmware tracks

This directory contains two deliberately separate firmware tracks.

## 1. Official ESP-IDF baseline

`main/main.c` is the repository's official ESP-IDF bootstrap. It initializes NVS and remains intentionally safe: no GPIO assignment, sensor driver, Wi-Fi/MQTT connection, LTE modem, pump output, or feeder output is enabled yet.

Build on Windows using the Espressif ESP-IDF terminal. Confirm the exact ESP32 chip family and select the matching target first:

```powershell
cd path\to\smart-aquarium-iot\firmware
idf.py set-target <confirmed-target>
idf.py build
idf.py -p COMx flash monitor
```

Do not select `esp32s3` unless the physical module is confirmed to contain an ESP32-S3.

## 2. Experimental Arduino IDE MQTT bench prototype

A separate Arduino sketch targets the reported 30-pin ESP32 DevKit / CP2102 breadboard setup:

`arduino_prototype/smart_aquarium_devkit/Smart_Aquarium_ESP32.ino`

It publishes the repository's version-1 MQTT telemetry schema, receives expiring commands from the existing backend command topic, and publishes command acknowledgements. The data path is ESP32 → Wi-Fi → Mosquitto → Node.js/PostgreSQL → REST API → Flutter.

Install **hd44780 by Bill Perry**, **OneWire**, **DallasTemperature**, **ESP32Servo**, **MQTT by 256dpi**, and **ArduinoJson** through Arduino IDE Library Manager. Wi-Fi, Preferences, and time functions come from the Espressif Arduino-ESP32 board package.

Copy `arduino_prototype/smart_aquarium_devkit/secrets.example.h` to `secrets.h` in the same sketch folder. Edit only the local copy. The repository ignores `secrets.h`; never commit Wi-Fi or device MQTT credentials.

See [the Arduino MQTT bench guide](arduino_prototype/smart_aquarium_devkit/README.md) for Mosquitto LAN binding, Windows Firewall, device credential setup, Flutter debug configuration, and end-to-end test steps.

This is still an experimental bench target, not production firmware. The local broker uses unencrypted MQTT and must stay on a trusted private LAN. The pump remains disabled by default. The prototype does not provide LTE fallback, durable offline telemetry buffering, TLS, physical actuator feedback, or production identity provisioning.

## Before production firmware integration

Confirm the exact controller/module and revision; manufacturer and model for each sensor; supply voltage and peak current; analog-output maximum voltage; interface; calibration method; and datasheet. Verify the GPIO map against the exact board schematic.

Never connect a 5 V logic output directly to an ESP32 GPIO. Use an appropriate divider or level shifter. Use a proper MOSFET/driver and protection for pumps and motors; never drive them directly from a GPIO. Keep motor current off signal breadboard rails. Common ground is required for referenced low-voltage signals, but separate supply positive outputs must not be tied together.

Do not enable a pump or feeder in integrated firmware until driver ratings, power path, flyback/transient protection, safe boot state, mechanical limits, timeout behavior, and test evidence have been reviewed.
