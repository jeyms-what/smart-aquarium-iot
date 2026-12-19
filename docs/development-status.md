# Development status — version 0.4.0 feature branch

Last updated: 19 December 2026.

## Completed in the repository

- Added a separate experimental Arduino IDE bench prototype for the reported 30-pin ESP32 DevKit; the official ESP-IDF bootstrap remains unchanged.
- Prototype sketch includes hd44780 LCD rendering with change-only line updates, asynchronous DS18B20 conversion, non-blocking SG90 feeder timing, HC-SR04 level sampling, analog TDS/pH/turbidity inputs, Wi-Fi/NTP, repository-schema MQTT telemetry, expiring command handling, and QoS 1 acknowledgements.
- Pump output is disabled by default; pH/TDS calibration and analog-output voltage verification remain required.

- Single-software-developer work model and supporting hardware/QA responsibilities documented.
- Flutter shell with dashboard, controls, fish care, history, and settings sections.
- Feature branch `feature/species-care-recommendations`: offline Betta, Neon Tetra, Goldfish, and Guppy care profiles; persistent species selection; temperature/pH range assessment; husbandry guidance with source notes.
- SQLite telemetry store schema and persistence implementation.
- Telemetry model preserving validity, event/device identity, measurement/receipt timestamps, time quality, and sequence number.
- Read-only API client for `GET /api/v1/devices/{deviceId}/telemetry/latest`.
- Dashboard refresh flow and backend/cached/offline/not-configured states.
- Per-reading age display; records older than two minutes are visibly labelled stale.
- History view backed by local SQLite records.
- Separate SQLite persistence for the selected fish-care species profile.
- Fish-care assessments distinguish within-range, outside-range, missing, invalid, stale, unsupported-unit, and unverified-time readings.
- Development bearer token accepted only by debug builds; production user authentication remains required.
- Backend latest-telemetry response extended with `event_id` and `device_id` and deterministic ordering.
- Controls remain disabled until secure user authorization, device acknowledgments, and physical feedback are available.

## Evidence reported from the user's PC

- User reports that the standalone hd44780 LCD test now displays correctly.
- User reports a standalone DS18B20 test returned a stable reading (32.19 °C in the supplied Serial Monitor screenshot); this is a single observed reading, not a calibration result.
- User reports that the SG90 standalone movement test works. The combined sensor/servo/LCD system still requires regression testing, especially for supply sag or LCD flicker during servo movement.
- These prototype observations are user-reported; they were not reproduced in this development environment.

- Flutter 3.47.9 stable and Dart 3.13.7 detected by `flutter doctor -v`.
- Windows 11 and Android SDK 36.0.0 detected.
- Android SDK licenses accepted.
- `flutter pub get` resolved the initial starter dependencies.
- `flutter analyze` reported two informational `prefer_const_constructors` suggestions, which were addressed in this source version.
- `flutter test` could not start because Windows reported that Application Control policy blocked execution of `flutter_tester.exe`. This is not a failed test assertion.
- The user's VS Code status bar showed `No Device`; no Android phone was confirmed connected at the time of the screenshot.

These are user-provided observations from screenshots, not tests executed in this development container.

## Not yet verified

- Arduino prototype compilation against the user's exact Arduino-ESP32 core and installed library versions.
- Combined all-sensor operation and LCD stability while the servo moves; power integrity under servo load.
- Arduino firmware compilation on the user's exact Arduino-ESP32 core and installed libraries; MQTT connection and telemetry ingestion on the physical prototype; command/ACK round-trip through backend and Flutter.
- Analog-output maximum voltages and divider ratios for the exact TDS, pH, and turbidity boards; pH/TDS calibration; turbidity NTU calibration.

- New fish-care feature branch: Flutter analyze/test and GitHub Actions CI result pending.
- Fish-care profile persistence on physical Android device pending.
- Real pH telemetry integration and sensor calibration pending; current generic TDS hardware does not provide pH.

- Version 0.3.0 Flutter dependency resolution on the user's PC.
- `flutter analyze` on version 0.3.0.
- Widget and model tests (Windows test runner previously blocked by policy).
- Android debug build and physical-phone launch.
- SQLite read/write on Android.
- Local API reachability from Android through ADB reverse.
- Backend database and MQTT runtime on the user's PC; broker LAN binding and Windows Firewall setup.
- Actual ESP32 telemetry or any physical sensor readings.
- Pump operation remains disabled; independent physical feedback for pump flow and food delivery is not installed.
- LTE, FCM, SMS, failover, offline synchronization, AI recommendations, or production authentication.

## Current next gate

### Arduino MQTT end-to-end verification

1. Create the backend and `aquarium_001` MQTT credentials with `.\\scripts\\setup-local-mqtt.ps1`; store each credential only in its local configuration.
2. Configure `backend/.env`, opt in to the private-LAN Mosquitto bind, restrict TCP/1883 with the host firewall, and start Docker plus the backend.
3. Copy `secrets.example.h` to ignored `secrets.h`, enter the 2.4 GHz Wi-Fi details, PC LAN IPv4 address, and device MQTT password, then upload the Arduino sketch.
4. Confirm NTP/MQTT connection and telemetry ingestion. Verify the API's latest readings and the Flutter dashboard.
5. Send `FEED_NOW` from AquaCare and confirm the backend receives the device ACK; keep pump ON disabled until the pump driver and plumbing are verified.
6. Record Arduino compiler output, serial logs, backend logs, API response, app screenshots, calibration results, and any failures. Do not mark physical actuation as verified without independent feedback.

The Arduino prototype has not been compiled against the user's exact installed core/libraries or tested through the full end-to-end path in this environment.

1. Review and merge the species-care pull request after its CI result and diff have been checked.
2. In the existing local checkout, fetch the merged changes and update the `mobile/` project.
3. Run `flutter pub get`, `flutter analyze --fatal-infos`, and `flutter test` from `mobile/`.
4. Run `flutter devices`, connect the Android phone, and launch the app.
5. Verify that a selected species survives an app restart and that the Care tab reports missing pH until a real pH reading exists.
6. Trace a real, calibrated temperature/pH reading through ESP32, backend, API, and the phone before using the comparison as aquarium guidance.
7. Separately investigate the prior Code Integrity/AppLocker event blocking `flutter_tester.exe`; do not disable Windows security.
