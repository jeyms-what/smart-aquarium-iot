# AquaCare

[![AquaCare CI](https://github.com/jeyms-what/smart-aquarium-iot/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/jeyms-what/smart-aquarium-iot/actions/workflows/ci.yml)

AquaCare is an IoT aquarium monitoring, care, and control capstone project built around an ESP32, a Flutter Android application, a Node.js API, MQTT, and PostgreSQL.

> **Project status: In development.** The original MVP target date was **1 December 2026**; as of **19 December 2026**, hardware integration and acceptance testing remain in progress. The repository does not yet represent a fully hardware-verified aquarium system.

## Table of contents

- [Project overview](#project-overview)
- [Current implementation status](#current-implementation-status)
- [System architecture](#system-architecture)
- [Repository structure](#repository-structure)
- [Technology stack](#technology-stack)
- [Development prerequisites](#development-prerequisites)
- [Clone the repository](#clone-the-repository)
- [Open the Flutter app in Android Studio](#open-the-flutter-app-in-android-studio)
- [Run the Flutter application](#run-the-flutter-application)
- [Run the local backend and infrastructure](#run-the-local-backend-and-infrastructure)
- [Connect the Android app to the local backend](#connect-the-android-app-to-the-local-backend)
- [Build the ESP32 firmware](#build-the-esp32-firmware)
- [Testing and continuous integration](#testing-and-continuous-integration)
- [Team collaboration workflow](#team-collaboration-workflow)
- [Security and hardware safety](#security-and-hardware-safety)
- [Documentation](#documentation)
- [Roadmap](#roadmap)

## Project overview

AquaCare is intended to monitor aquarium conditions, provide useful care information, and support safe equipment control. The official capstone title is **AquaCare**; **Aqua Life** is the name of the underwater-inspired visual theme used by the mobile app.

Planned hardware includes:

- Water-temperature sensor.
- Water-level sensor.
- Turbidity sensor.
- Automatic feeder.
- Water pump and its driver circuit.
- ESP32 controller.
- Optional LTE modem for cellular data and direct SMS notifications.

The software is divided into a Flutter mobile app, a Node.js backend, ESP32 firmware, local infrastructure, and shared documentation.

The system must distinguish actual readings from missing, invalid, stale, cached, or test data. It must never claim that an actuator operated merely because a command was sent.

## Current implementation status

The following describes this feature branch. Changes remain subject to review and merge before they become part of `main`.

| Area | Current state |
|---|---|
| Flutter application shell | Implemented: dashboard, control, fish care, history, and settings sections |
| Dashboard | Displays explicit not-configured, backend, cached, and offline states |
| Telemetry model | Implemented: measurement value, unit, validity, timestamps, event/device IDs, sequence, and time quality |
| Local mobile storage | SQLite telemetry cache and synchronization timestamp storage implemented |
| Backend telemetry API client | Read-only latest-telemetry retrieval implemented |
| History | Reads locally stored telemetry records |
| Node.js API | Express server, health endpoint, bearer-token middleware, telemetry endpoint, and command API foundation |
| MQTT | Backend subscriptions, telemetry validation/ingestion, event handling, command publishing, and command acknowledgments |
| PostgreSQL | Initial schema for devices, telemetry samples, device events, and commands |
| Official ESP-IDF firmware | Safe bootstrap only; initializes NVS and reports that hardware integration is pending |
| Arduino IDE bench prototype | Experimental 30-pin DevKit sketch publishes repository-schema telemetry and handles expiring MQTT commands; physical integration and board compilation remain unverified |
| Physical sensors and actuators | Standalone LCD, DS18B20, and SG90 tests reported by the user; combined operation and MQTT/backend/app path still require verification |
| Mobile pump/feeder control | Kept locked in `main` until firmware execution and physical feedback are ready |
| LTE, FCM, and direct SMS | Not integrated |
| Offline event queue and bidirectional synchronization | Not complete |
| Species-specific fish care | Implemented in this feature branch: four offline starter profiles, persistent species selection, conservative temperature/pH comparison, and husbandry guidance; CI and phone verification pending |
| Production authentication and public deployment | Not implemented |

**Important:** A successful backend health check means the backend can reach its configured database and MQTT broker. It does not prove that an ESP32 is online. Likewise, an MQTT publish is not proof of physical pump or feeder operation.

## System architecture

The intended end-to-end data path is:

```text
Aquarium sensors
      |
      v
    ESP32  <----> Local safety logic and event storage
      |
      | Wi-Fi primary / LTE fallback (planned)
      v
   MQTT broker
      |
      v
 Node.js backend
      |
      +----> PostgreSQL
      |
      +----> REST API
                |
                v
         Flutter Android app
                |
                v
          Local SQLite cache
```

The ESP32 must remain responsible for time-critical sensing and local safety behavior. The phone and remote backend must not be the only safety controller.

See [docs/architecture.md](docs/architecture.md) and [docs/mqtt-contract.md](docs/mqtt-contract.md) for the architecture and draft message contract.

## Repository structure

```text
smart-aquarium-iot/
├── .github/
│   └── workflows/
│       └── ci.yml                 # Flutter and backend CI
├── backend/
│   ├── migrations/                # PostgreSQL schema
│   ├── src/                       # Express API, MQTT, DB, auth, validation
│   ├── test/                      # Node.js tests
│   ├── .env.example               # Safe configuration template
│   └── package.json
├── docs/
│   ├── architecture.md
│   ├── acceptance-tests.md
│   ├── development-plan.md
│   ├── development-status.md
│   ├── mobile-data-layer.md
│   ├── mqtt-contract.md
│   ├── team-responsibilities.md
│   └── templates/
├── firmware/
│   ├── arduino_prototype/
│   │   └── smart_aquarium_devkit/
│   │       ├── Smart_Aquarium_ESP32.ino # Experimental MQTT bench firmware
│   │       └── secrets.example.h       # Copy locally to ignored secrets.h
│   ├── main/
│   │   └── main.c                 # Safe ESP-IDF bootstrap
│   └── README.md
├── infra/
│   ├── docker-compose.yml         # Local PostgreSQL and Mosquitto
│   └── mosquitto/                 # Local broker config and ACL
├── mobile/
│   ├── android/                   # Android platform project
│   ├── lib/
│   │   ├── core/
│   │   ├── data/
│   │   ├── features/
│   │   │   └── care/                # Fish profiles, assessment, and Care screen
│   │   ├── theme/
│   │   └── widgets/                # Shared UI components (including glass surfaces)
│   ├── test/
│   └── pubspec.yaml
├── scripts/
│   ├── setup-local-mqtt.ps1
│   ├── start-local-stack.ps1
│   └── stop-local-stack.ps1
├── CHANGELOG.md
├── README.md
└── .gitignore
```

## Technology stack

| Component | Technology |
|---|---|
| Mobile application | Flutter and Dart |
| Primary IDE | Android Studio with the Flutter and Dart plugins |
| Android development | Android SDK, ADB, Android Emulator or physical Android phone |
| Backend API | Node.js 22+ and Express |
| Request validation | Zod |
| Device messaging | MQTT with Mosquitto |
| Server database | PostgreSQL |
| Mobile local database | SQLite through `sqflite` |
| Embedded firmware | ESP-IDF and FreeRTOS |
| Local development infrastructure | Docker Compose |
| Source control and CI | Git, GitHub, GitHub Actions |

## Development prerequisites

Install the following tools on your development computer:

1. **Git** — for cloning, branching, committing, and pulling changes.
2. **Android Studio (stable release)** — the primary IDE for the Flutter Android application and Android Virtual Device management.
3. **Flutter SDK (stable channel)** — required separately from the Android Studio plugins. The CI workflow currently uses Flutter 3.47.9. The app's Dart SDK constraint is `>=3.12.0 <4.0.0`.
4. **Flutter and Dart plugins for Android Studio** — install the Flutter plugin from the IDE Marketplace; approve the Dart plugin when prompted.
5. **Android SDK and Platform Tools** — for building and deploying the Android app. Keep the installed SDK version compatible with the Flutter SDK.
6. **Node.js 22 or newer** — required by the backend.
7. **Docker Desktop with Docker Compose** — required for the local PostgreSQL and Mosquitto services.
8. **ESP-IDF** — required to build and flash the ESP32 firmware after the exact board model has been confirmed.

Verify the Flutter and Android environment:

```powershell
flutter doctor -v
flutter --version
adb version
```

Verify Node.js and Docker:

```powershell
node --version
npm --version
docker --version
docker compose version
```

## Clone the repository

Open PowerShell or the Android Studio terminal:

```powershell
git clone https://github.com/jeyms-what/smart-aquarium-iot.git
cd smart-aquarium-iot
```

To update an existing checkout:

```powershell
git switch main
git pull origin main
```

Before switching branches, commit or safely back up any uncommitted work.

## Open the Flutter app in Android Studio

This repository already contains a Flutter project and its Android platform folder at `mobile/android`. **Do not create a new Android/Kotlin project and do not replace the existing `mobile` folder.** To use Android Studio as the primary IDE:

1. Install and launch the stable Android Studio release.
2. Open **File > Settings > Plugins > Marketplace**, search for **Flutter**, and install it. Accept the prompt to install the **Dart** plugin, then restart Android Studio.
3. Confirm that the Flutter SDK is installed separately. In Android Studio, open **File > Settings > Languages & Frameworks > Flutter** and set the Flutter SDK path to the existing SDK directory. The Flutter plugin alone is not the Flutter SDK.
4. From the Android Studio Welcome screen, choose **Open**. Browse to the cloned repository and select the **`mobile`** folder—the folder that contains `pubspec.yaml`—then open it. Do not choose **New > Project from Existing Sources**.
5. Wait for Android Studio to finish indexing, then use the Flutter Pub get action or the embedded Terminal to run `flutter pub get` from `mobile/`.
6. Open **Tools > Device Manager** to create or start an Android Virtual Device, or connect a physical Android phone with USB debugging enabled.
7. Select the target device in the Android Studio device selector and click **Run**. You can also run Flutter commands in the embedded Terminal.

The `mobile` folder is the Flutter app root. The sibling `backend`, `firmware`, `infra`, `docs`, and `scripts` folders remain part of the same Git repository. Use the Android Studio Terminal to access them with relative paths, or open the repository root in a separate window when you need to browse the full repository.

Official setup reference: [Flutter development in Android Studio](https://docs.flutter.dev/tools/android-studio).

## Run the Flutter application

The Android platform directory is already included in this repository. Open the `mobile` folder in Android Studio as described above, then run these commands in its embedded Terminal:

```powershell
flutter pub get
flutter analyze
flutter test
```

Connect a physical Android phone with USB debugging enabled, or start an Android Virtual Device from **Tools > Device Manager**.

Check available targets:

```powershell
flutter emulators
flutter devices
```

Run the app from Android Studio's **Run** action or from the embedded Terminal:

```powershell
flutter run
```

When both an emulator and a physical phone are connected, select the intended device in Android Studio's device selector or use:

```powershell
flutter run -d YOUR_DEVICE_ID
```

The app can be opened without a configured backend. In that state it should show that the API is not configured and should not invent sensor measurements.

### Aqua Life visual design

The AquaCare mobile app uses an **Aqua Life** visual identity inspired by underwater environments. AquaCare remains the official project and application name; Aqua Life refers only to the visual theme:

- Deep-ocean navy, reef-blue, aqua, turquoise, and seafoam colors in the light and dark themes.
- Frosted-glass surfaces built with Flutter `BackdropFilter`, translucent gradients, subtle aqua borders, and soft shadows.
- A reusable `GlassPanel` / `GlassCard` component in `mobile/lib/widgets/glass_panel.dart`.
- A layered ocean-gradient app background and translucent bottom navigation.
- Consistent glass styling across Dashboard, Control, Care, History, and Settings.

The Care tab provides offline Betta, Neon Tetra, Goldfish, and Guppy starter guidance. It compares valid and sufficiently fresh temperature and pH telemetry only; missing or unverified readings are not presented as safe. See [docs/fish-care-guidance.md](docs/fish-care-guidance.md) for source ranges and limitations. The design layer does not change telemetry or actuator safety semantics. Unavailable measurements remain unavailable; cached and stale readings retain their status; pump and feeder commands continue to require the existing development configuration and device-side acknowledgment/physical-state verification. Automated Flutter analysis and all 9 widget tests passed in [GitHub Actions run #35](https://github.com/jeyms-what/smart-aquarium-iot/actions/runs/43346468183). A visual check on a physical Android device is still recommended.

## Run the local backend and infrastructure

The local development stack consists of PostgreSQL and Mosquitto. Docker Desktop must be running.

### 1. Create local MQTT credentials

From the repository root, run:

```powershell
.\scripts\setup-local-mqtt.ps1
```

The script creates local MQTT accounts for the backend and the development device `aquarium_001`. Record the backend password temporarily for `backend/.env` and the device password for the local Arduino `secrets.h` file.

The generated password file is ignored by Git and must not be committed. Save the `aquarium_001` device password locally; it is entered in the Arduino sketch's untracked `secrets.h` file.

### 2. Create the backend environment file

Copy the example:

```powershell
Copy-Item backend/.env.example backend/.env
```

Edit `backend/.env` and replace the placeholders:

- `MQTT_PASSWORD`: password created for the `aquarium_backend` MQTT account.
- `API_BEARER_TOKEN`: a random token of at least 32 characters.

Generate a local development API token with Node.js:

```powershell
node -e "console.log(require('crypto').randomBytes(32).toString('hex'))"
```

The database remains bound to localhost. Mosquitto also defaults to localhost, but the ESP32 needs LAN access to the broker. For a controlled bench test only, opt in to a private-LAN broker bind before starting Compose:

```powershell
$env:MQTT_BIND_ADDRESS = "0.0.0.0"
# Keep this PowerShell window open; start the containers in step 3.
```

Then create a Windows Defender Firewall inbound rule for TCP 1883 on the **Private** profile and local subnet only (run PowerShell as Administrator):

```powershell
New-NetFirewallRule -DisplayName "AquaCare MQTT private LAN" -Direction Inbound -Action Allow -Protocol TCP -LocalPort 1883 -Profile Private -RemoteAddress LocalSubnet
```

Do not add a router port-forward or expose port 1883 to the public internet. To return the broker to loopback-only, remove the firewall rule and restart Compose without `MQTT_BIND_ADDRESS`. If you change the PostgreSQL password, update the Compose configuration and `DATABASE_URL` consistently.

### 3. Start PostgreSQL and Mosquitto

```powershell
.\scripts\start-local-stack.ps1
```

Check the containers:

```powershell
docker ps
```

On a fresh PostgreSQL volume, the initial schema is loaded from `backend/migrations/001_init.sql`. The backend also provides a migration command for an existing local database:

```powershell
cd backend
npm install
npm run db:migrate
```

### 4. Test and start the backend

From the `backend` folder:

```powershell
npm install
npm test
npm run dev
```

The API listens on `127.0.0.1:8080` by default. In another terminal, check the health endpoint:

```powershell
Invoke-RestMethod http://127.0.0.1:8080/health
```

The health endpoint reports database and MQTT connectivity. A healthy response does not confirm that the physical ESP32 is connected.

To stop the local containers later:

```powershell
.\scripts\stop-local-stack.ps1
```

## Connect the Android app to the local backend

The local development token is accepted only by debug builds and is not suitable for public or production deployment.

### Physical Android phone over USB

With USB debugging authorized, run:

```powershell
adb reverse tcp:8080 tcp:8080
```

Then, from the `mobile` directory, launch the app with local development values:

```powershell
flutter run `
  --dart-define=AQUARIUM_API_BASE_URL=http://127.0.0.1:8080 `
  --dart-define=AQUARIUM_API_DEV_TOKEN=YOUR_LOCAL_DEV_TOKEN `
  --dart-define=AQUARIUM_DEVICE_ID=aquarium_001
  --dart-define=AQUARIUM_ENABLE_DEVICE_COMMANDS=true
```

### Android Emulator

For the standard Android Emulator, use `10.0.2.2` to reach the development computer:

```powershell
flutter run `
  --dart-define=AQUARIUM_API_BASE_URL=http://10.0.2.2:8080 `
  --dart-define=AQUARIUM_API_DEV_TOKEN=YOUR_LOCAL_DEV_TOKEN `
  --dart-define=AQUARIUM_DEVICE_ID=aquarium_001
  --dart-define=AQUARIUM_ENABLE_DEVICE_COMMANDS=true
```

Replace the token placeholder locally. Never paste the token into GitHub, chat, screenshots, issue reports, or documentation.

The development command flag enables the feeder and pump buttons. The ESP32 remains authoritative: the current prototype rejects pump-ON while `ENABLE_PUMP=false`. Device command acknowledgements are not physical feedback; the app must show that state verification is unavailable.

The Android debug manifest permits cleartext HTTP for this localhost development workflow. Do not copy that permission into a release manifest or expose this development API to the internet.

## Build the ESP32 firmware

### Official ESP-IDF baseline

The official firmware in `firmware/main/main.c` remains a safe ESP-IDF bootstrap. It initializes NVS and logs that hardware integration is pending. It does **not** yet read sensors, connect to MQTT, control a pump or feeder, or operate an LTE modem.

Before building or flashing:

1. Confirm the exact ESP32 board/module model and chip family.
2. Check the board's official schematic and datasheet.
3. Select the matching ESP-IDF target; use `esp32s3` only if the physical chip is confirmed as ESP32-S3.
4. Confirm the actual COM port and use a data-capable USB cable.

Open the ESP-IDF terminal, navigate to `firmware/`, then run (replace the example target with the confirmed target):

```powershell
idf.py set-target <confirmed-target>
idf.py build
idf.py -p COMx flash monitor
```

### Experimental Arduino IDE bench prototype

A separate Arduino sketch is provided for the reported 30-pin ESP32 DevKit / CP2102 breadboard setup:

`firmware/arduino_prototype/smart_aquarium_devkit/Smart_Aquarium_ESP32.ino`

Install **hd44780 by Bill Perry**, **OneWire**, **DallasTemperature**, **ESP32Servo**, **MQTT by 256dpi**, and **ArduinoJson** from Arduino IDE Library Manager. Copy `secrets.example.h` to an untracked `secrets.h` and enter your Wi-Fi, MQTT device credentials, and the PC's private IPv4 address. Select the actual board and COM port, then follow the adjacent [MQTT prototype setup guide](firmware/arduino_prototype/smart_aquarium_devkit/README.md).

The sketch publishes the repository's telemetry schema to Mosquitto and consumes expiring commands from the existing backend. The end-to-end path is ESP32 → MQTT → Node.js/PostgreSQL → REST API → Flutter. This remains an experimental bench target; the official ESP-IDF bootstrap is unchanged. The Mosquitto port defaults to loopback and must be explicitly bound to the private LAN with a restrictive host firewall rule for ESP32 testing.

The sketch keeps the pump disabled by default. Do not enable it until the pump driver, supply, protection, plumbing, and safe behavior are verified. Analog sensor outputs must be measured and kept within the ESP32 ADC input range. pH and TDS require calibration; turbidity is reported as voltage until calibrated. Device acknowledgements do not verify physical food delivery or pump flow.

See [firmware/README.md](firmware/README.md) for the separation between the two firmware tracks and [firmware/arduino_prototype/smart_aquarium_devkit/README.md](firmware/arduino_prototype/smart_aquarium_devkit/README.md) for prototype-specific details.

## Testing and continuous integration

GitHub Actions runs the following checks for pull requests and configured development-branch pushes:

**Flutter** (from `mobile/`):

```powershell
flutter pub get
flutter analyze --fatal-infos
flutter test
```

**Backend** (from `backend/`):

```powershell
npm install
npm test
```

Run these checks locally before submitting a pull request. The CI workflow is defined in [.github/workflows/ci.yml](.github/workflows/ci.yml).

If Windows Application Control blocks Flutter's `flutter_tester.exe`, inspect the related Code Integrity or AppLocker event with your administrator or IT support. Do not disable Windows security controls just to run tests. GitHub Actions provides a separate CI test environment.

Manual integration testing is still required. A passing unit test or CI run does not prove that the app works with the real ESP32, sensors, pump, feeder, LTE modem, or phone notifications.

## Team collaboration workflow

The project has one software developer responsible for source-code implementation and integration. Other team members support hardware verification, test execution, evidence collection, and documentation.

### Clone and update

Each collaborator can clone the public repository:

```powershell
git clone https://github.com/jeyms-what/smart-aquarium-iot.git
cd smart-aquarium-iot
```

Before starting assigned work:

```powershell
git switch main
git pull origin main
```

### Use a feature or documentation branch

Do not commit directly to `main`.

```powershell
git switch -c docs/update-hardware-record
```

After making assigned changes:

```powershell
git status
git add .
git commit -m "docs: update hardware verification record"
git push -u origin docs/update-hardware-record
```

Open a pull request on GitHub with `main` as the base branch. Include a summary, evidence, test results, and known limitations. Review the diff and CI results before merging.

## Security and hardware safety

- This repository is public. Never commit `.env`, API tokens, passwords, Wi-Fi credentials, private keys, certificates, or generated MQTT password files.
- If a credential is accidentally published, revoke or rotate it immediately. Removing it from the latest commit does not make an exposed credential safe again.
- The current bearer-token setup is for local development only. Do not use it for a public deployment or release APK.
- Do not expose the development API or MQTT broker directly to the public internet.
- The experimental Arduino bench prototype uses authenticated but unencrypted MQTT on a trusted private LAN; the development broker must not be port-forwarded or exposed to the public internet.
- Use TLS and unique device credentials before production deployment.
- Do not energize a pump, motor, feeder, or relay until its voltage/current ratings, driver circuit, isolation, protection, wiring, and safe boot behavior have been verified.
- Do not power an LTE modem from the ESP32 3.3 V pin unless the exact module's power requirements and supply design explicitly support it.
- Do not treat raw turbidity ADC values as NTU without a documented calibration method.
- Do not represent test fixtures or simulated values as actual aquarium measurements.
- A command published to MQTT is not confirmed actuation. The device must acknowledge it, and physical state should only be marked verified when actual feedback supports that result.

## Documentation

| Document | Purpose |
|---|---|
| [Architecture](docs/architecture.md) | System boundaries, components, and engineering rules |
| [Development plan](docs/development-plan.md) | Milestones, dates, work ownership, and acceptance gates |
| [Development status](docs/development-status.md) | Implemented, pending, and not-yet-verified work |
| [MQTT and API contract](docs/mqtt-contract.md) | Topic names, payloads, and endpoint expectations |
| [Mobile data layer](docs/mobile-data-layer.md) | Flutter repository, API, and SQLite design |
| [Fish care guidance](docs/fish-care-guidance.md) | Species care ranges, source references, and assessment limitations |
| [Fish care guidance](docs/fish-care-guidance.md) | Species ranges, source references, care notes, and assessment limitations |
| [Acceptance tests](docs/acceptance-tests.md) | Test procedures and evidence requirements |
| [Team responsibilities](docs/team-responsibilities.md) | Team roles and collaboration expectations |
| [Arduino bench prototype](firmware/arduino_prototype/smart_aquarium_devkit/README.md) | Experimental DevKit wiring, calibration, local test API, and limitations |\n| [Arduino MQTT bench guide](firmware/arduino_prototype/smart_aquarium_devkit/README.md) | ESP32 setup, MQTT, device credentials, and end-to-end test steps |
| [Changelog](CHANGELOG.md) | Version history |

## Roadmap

The planned implementation sequence is:

1. Verify all development toolchains and local infrastructure.
2. Integrate one real sensor from ESP32 through MQTT, backend, PostgreSQL, API, and Flutter.
3. Add safe actuator control with command expiry, device acknowledgment, and physical feedback.
4. Add resilient local event storage and synchronization after connectivity returns.
5. Expand explainable offline recommendations using validated readings, more species profiles, and a multi-species stocking/compatibility model.
6. Integrate FCM, direct SMS, LTE data, and Wi-Fi/LTE failover after the exact modem and network requirements are confirmed.
7. Complete hardware/software integration testing, documentation, and demonstration preparation.

A feature is complete only after the relevant code, tests, target-device or hardware verification, and evidence are available. See [docs/development-plan.md](docs/development-plan.md) for the detailed schedule and acceptance gates.
