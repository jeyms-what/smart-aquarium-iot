# Firmware tracks

This directory contains two deliberately separate firmware tracks.

## 1. Official ESP-IDF baseline

`main/main.c` is the repository's official ESP-IDF bootstrap. It initializes NVS and remains intentionally safe: no GPIO assignment, sensor driver, Wi-Fi/MQTT connection, LTE modem, pump output, or feeder output is enabled yet.

Build on Windows using the Espressif ESP-IDF terminal. Confirm the exact ESP32 chip family and select the matching target first:

```powershell
cd path\to\smart-aquarium-iot\firmware
idf.py set-target <confirmed-target>
idf.py build
```

Flash only after confirming the actual COM port and using a data-capable USB cable:

```powershell
idf.py -p COMx flash monitor
```

Do not select `esp32s3` unless the physical module is confirmed to contain an ESP32-S3.

## 2. Experimental Arduino IDE bench prototype

A separate Arduino sketch is available for the reported 30-pin ESP32 DevKit / CP2102 breadboard prototype:

`firmware/arduino_prototype/smart_aquarium_devkit/Smart_Aquarium_ESP32.ino`

See the adjacent README for pin mapping, libraries, calibration, power precautions, and local test endpoints.

This sketch is a hardware bench prototype, not a replacement for the ESP-IDF baseline. It exposes an unauthenticated local HTTP API for controlled LAN tests. That API does not implement the MQTT telemetry, command expiry, device acknowledgments, backend authorization, or physical-feedback contract in `docs/mqtt-contract.md`, and it is not directly integrated with the current Flutter app. Do not expose it outside a trusted isolated LAN.

## Before production firmware integration

Confirm the exact controller/module and revision; manufacturer and model for each sensor; supply voltage and peak current; analog-output maximum voltage; interface; calibration method; and datasheet. Verify the GPIO map against the exact board schematic.

Never connect a 5 V logic output directly to an ESP32 GPIO. Use an appropriate divider or level shifter. Use a proper MOSFET/driver and protection for pumps and motors; never drive them directly from a GPIO. Keep motor current off signal breadboard rails. Common ground is required for referenced low-voltage signals, but separate supply positive outputs must not be tied together.

Do not enable a pump or feeder in integrated firmware until driver ratings, power path, flyback/transient protection, safe boot state, mechanical limits, timeout behavior, and test evidence have been reviewed.
