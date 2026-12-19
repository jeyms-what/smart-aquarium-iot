# Arduino IDE MQTT bench prototype — 30-pin ESP32 DevKit

**Status: experimental hardware bench target.** This Arduino sketch is separate from the official ESP-IDF bootstrap. It is designed to connect the user's reported 30-pin ESP32 DevKit / CP2102 board to the repository's local Mosquitto broker and existing Node.js API.

## Integration path

```text
ESP32 sensors / feeder / pump
          |
        Wi-Fi
          |
     Mosquitto MQTT broker (port 1883, private LAN only)
          |
   Node.js backend MQTT subscriber
          |
     PostgreSQL telemetry + command state
          |
       REST API
          |
      Flutter AquaCare app
```

This uses the repository's existing MQTT topics and telemetry/command schemas. It replaces the earlier prototype-only HTTP endpoints. The current Flutter app already reads telemetry and sends commands through the Node.js REST API; it does not connect directly to MQTT.

## Files

- `Smart_Aquarium_ESP32.ino` — Arduino sketch.
- `secrets.example.h` — template. Copy to `secrets.h`, edit locally, and never commit the real credentials.
- `secrets.h` is excluded by the repository's `.gitignore`.

## Arduino IDE libraries

Install using Library Manager:

- **hd44780** by Bill Perry
- **OneWire**
- **DallasTemperature**
- **ESP32Servo**
- **MQTT** by 256dpi
- **ArduinoJson**

Wi-Fi, WiFiClient, Preferences, and time functions are included with the Espressif Arduino-ESP32 board package.

## Pin map

| Device | ESP32 GPIO | Electrical requirement |
|---|---:|---|
| HC-SR04 TRIG | 18 | 3.3 V GPIO output |
| HC-SR04 ECHO | 19 | Divider/level shifter required for 5 V Echo |
| DS18B20 DATA | 23 | 4.7 kΩ pull-up to 3V3 |
| TDS analog | 33 | ADC1; verify output is within ADC range |
| pH analog | 34 | ADC1 input-only; verify output is within ADC range |
| Turbidity analog | 32 | ADC1; verify output is within ADC range |
| SG90 signal | 26 | Signal only; servo has its own regulated 5 V supply |
| Pump MOSFET input | 27 | Driver input only; never drive pump from GPIO |
| LCD SDA | 21 | 5 V backpack may require bidirectional I2C level shifter |
| LCD SCL | 22 | 5 V backpack may require bidirectional I2C level shifter |

All low-voltage signal grounds must share a common reference. Keep servo and pump current out of ESP32 and signal breadboard paths. Do not tie together the positive outputs of separate supplies. Use suitable motor drivers and protection. A capacitor across the servo supply can help reduce transients but does not replace an adequate supply.

## Configure the local services

From the repository root in PowerShell:

1. Run `.\scripts\setup-local-mqtt.ps1`. Create credentials for `aquarium_backend` and `aquarium_001`. Save each password in the appropriate local configuration. Do not commit them.
2. Copy `backend/.env.example` to `backend/.env`. Set `MQTT_PASSWORD` to the backend account password. Generate a random `API_BEARER_TOKEN` with the command in the root README.
3. Identify the Windows PC's private Wi-Fi/Ethernet IPv4 address using `ipconfig`.
4. Set the Compose bind address for this PowerShell session so the ESP32 can reach Mosquitto, while leaving the documented default loopback-only:

```powershell
$env:MQTT_BIND_ADDRESS = "0.0.0.0"
.\scripts\start-local-stack.ps1
```

5. In Windows Defender Firewall, allow inbound TCP 1883 only on the Private profile and only from the local subnet. Run PowerShell as Administrator:

```powershell
New-NetFirewallRule -DisplayName "AquaCare MQTT private LAN" -Direction Inbound -Action Allow -Protocol TCP -LocalPort 1883 -Profile Private -RemoteAddress LocalSubnet
```

6. In the Arduino sketch folder, copy `secrets.example.h` to `secrets.h`. Set:
   - `WIFI_SSID` / `WIFI_PASSWORD`: the same trusted 2.4 GHz Wi-Fi used by the ESP32.
   - `MQTT_BROKER_HOST`: the Windows PC's IPv4 address from `ipconfig`, not `127.0.0.1`.
   - `MQTT_DEVICE_PASSWORD`: the password created for `aquarium_001`.
7. Keep `backend/.env` set to `MQTT_URL=mqtt://127.0.0.1:1883`; the backend runs on the PC and connects through its local interface. Then start the backend from `backend/` with `npm install`, `npm test`, and `npm run dev`.

Docker Compose defaults to binding Mosquitto to 127.0.0.1. Setting `MQTT_BIND_ADDRESS=0.0.0.0` for this session makes the authenticated broker reachable on the PC's network interfaces. The firewall rule above is part of the test setup. Do not create a router port-forward or expose port 1883 to the internet. When finished, stop the containers and close/remove the firewall rule:

```powershell
Remove-NetFirewallRule -DisplayName "AquaCare MQTT private LAN"
.\scripts\stop-local-stack.ps1
```

## Configure the Arduino sketch

1. Install the libraries listed above.
2. Open `Smart_Aquarium_ESP32.ino` in Arduino IDE.
3. Confirm `DEVICE_ID` matches the backend/app device ID `aquarium_001`.
4. Keep `ENABLE_PUMP = false`. Pump-ON requests are rejected while disabled; do not enable until the pump driver, supply, protections, and plumbing are verified.
5. Measure the HC-SR04 empty-tank distance and update `EMPTY_DISTANCE_CM`.
6. Measure pH module output in pH 7.00 and pH 4.00 buffers and enter `PH7_V` / `PH4_V`.
7. Set analog divider ratios to match installed dividers. Never allow more than the ESP32 ADC's supported input voltage.
8. Select the board and COM port, then upload.

The sketch waits for NTP time before connecting MQTT. On success, Serial Monitor (115200 baud) should show the Wi-Fi connection, MQTT connection, and telemetry publication messages.

## MQTT contract implemented

| Direction | Topic | Purpose |
|---|---|---|
| ESP32 → backend | `aquarium/aquarium_001/telemetry` | Actual sensor readings |
| ESP32 → backend | `aquarium/aquarium_001/availability` | Retained `online`; broker last-will `offline` |
| Backend → ESP32 | `aquarium/aquarium_001/cmd/request` | Expiring target-state commands |
| ESP32 → backend | `aquarium/aquarium_001/cmd/ack` | executed/rejected/failed acknowledgement |

Telemetry uses schema_version 1, UUID event IDs, a persisted sequence number, UTC NTP timestamps, and time_quality `ntp_synced`. Sensor codes and units are `water_temperature/degC`, `water_level/cm`, `tds/ppm`, `ph/pH`, and `turbidity/V`. Invalid readings are transmitted with `value: null` and `valid: false`. TDS remains an estimate until calibrated; the turbidity reading is voltage, not NTU; pH remains unavailable until two-point calibration.

The device subscribes to the repository's command topic, validates device ID and command ID, checks issued/expiry times, ignores duplicate command IDs retained in an eight-entry NVS cache, enforces the feeding cooldown, applies local water-level/pump interlocks, and publishes QoS 1 acknowledgements. Acknowledgements set `state_verified: false` because this prototype has no independent physical actuator feedback; a servo command does not prove food fell, and a GPIO/MOSFET command does not prove pump flow.

## Connect the Flutter app

The Flutter app talks to the Node.js API, not directly to the ESP32 or MQTT broker. Keep backend `HOST=127.0.0.1`. For a physical Android phone connected by USB with debugging authorized, run:

```powershell
adb reverse tcp:8080 tcp:8080
```

From `mobile/`, run the app with the debug API token and enable the development command UI only for this controlled test:

```powershell
flutter run `
  --dart-define=AQUARIUM_API_BASE_URL=http://127.0.0.1:8080 `
  --dart-define=AQUARIUM_API_DEV_TOKEN=YOUR_LOCAL_DEV_TOKEN `
  --dart-define=AQUARIUM_DEVICE_ID=aquarium_001 `
  --dart-define=AQUARIUM_ENABLE_DEVICE_COMMANDS=true
```

For the Android emulator, use `http://10.0.2.2:8080` as the API base URL. Do not commit the API token. The development command flag enables the app buttons, but the device remains authoritative and rejects unsafe commands. Pump-ON remains disabled by firmware configuration.

## Test the end-to-end path

1. Open Docker containers and the Node.js backend; `GET http://127.0.0.1:8080/health` must report database and MQTT connected.
2. Upload the sketch and confirm Serial Monitor reports MQTT connected and telemetry published.
3. Check the backend log for MQTT ingestion. Then query `GET /api/v1/devices/aquarium_001/telemetry/latest` with the development bearer token, or inspect the Dashboard after app sync.
4. In AquaCare Control, send **Feed now**. The backend publishes a command; the ESP32 checks expiry, operates the servo signal, and publishes an ACK. Refresh command status in the app. The app should say acknowledged but physical state not verified.
5. Pump-ON should be rejected while `ENABLE_PUMP=false`; Pump-OFF is safe to test. Do not enable the pump until its hardware path is reviewed.

## Limitations and safe test boundary

- This is unencrypted MQTT on a trusted private LAN with per-service/device username/password ACLs. It is not suitable for public Wi-Fi, untrusted networks, or internet exposure. Production needs TLS, per-device credential provisioning/rotation, and proper network security.
- The prototype publishes to the existing backend contract; it does not implement LTE fallback or offline event buffering.
- NTP must synchronize before MQTT connects so timestamps and command expiry checks are meaningful.
- Sensor calibration, exact module output voltages, full system power integrity, pump flow, food delivery, and independent actuator feedback remain to be validated.
- Never treat a published command or device ACK as proof of physical operation without appropriate feedback.
