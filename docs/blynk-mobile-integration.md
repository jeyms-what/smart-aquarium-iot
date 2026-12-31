# Blynk mobile dashboard integration

The Flutter dashboard can read the four AquaCare values published by the ESP32
to Blynk Cloud using the Blynk External API.

## Datastream contract

| Virtual pin | App measurement | Unit |
|---|---|---|
| V0 | Water temperature | °C |
| V1 | TDS | ppm |
| V2 | Turbidity sensor voltage | V |
| V3 | HC-SR04 water distance | cm |

Create all four datastreams as **Double** virtual-pin datastreams in the Blynk
template. The firmware and mobile app must use the same virtual-pin mapping.

## Configure a private debug build

1. Install the Blynk library in Arduino IDE and configure the ESP32 firmware
   with the device's Blynk token.
2. In Blynk Console, create the four datastreams above and create a device from
   the template.
3. From `mobile/`, run:

   ```powershell
   flutter pub get
   flutter run --dart-define=BLYNK_AUTH_TOKEN=YOUR_DEVICE_AUTH_TOKEN
   ```

4. Open the AquaCare Home dashboard. It polls Blynk Cloud every five seconds;
   pull down to refresh manually.

The token is deliberately not stored in source control. A token supplied with
`--dart-define` is still embedded in the built application and can be extracted
from an APK. This direct mobile-to-Blynk connection is therefore for private
development/demo use only. For a public release, move Blynk API calls to an
authenticated backend and let the app authenticate to that backend instead.

## Data quality and limitations

- Blynk's multi-datastream GET response provides values, not the original
  sensor measurement timestamps. The app marks the timestamp quality as
  unverified rather than presenting the phone's receipt time as sensor time.
- Missing pins are displayed as unavailable; invalid numeric values are not
  shown as valid measurements.
- The app stores the latest returned values in its existing SQLite telemetry
  cache. If Blynk cannot be reached, it can show cached values with a cached
  status; it does not label them live.
- V2 is the turbidity sensor voltage from the current firmware, not NTU.
  Convert it to NTU only after sensor-specific calibration.
- V3 is the HC-SR04 distance from the sensor to the water surface, not a
  calculated water depth. Tank geometry/reference distance is needed to
  calculate depth.
- Blynk integration is read-only. Pump and feeder controls remain locked until
  the ESP32 command handler, safety behavior, and physical feedback are
  implemented and verified.
- The existing backend telemetry path remains available when no Blynk token
  is configured.
