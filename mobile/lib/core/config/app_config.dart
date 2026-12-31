import 'package:flutter/foundation.dart';

/// Build-time configuration for the local development API.
///
/// The development bearer token is intentionally accepted only in debug mode.
/// It is a temporary local-development mechanism, not production authentication.
class AppConfig {
  AppConfig._();

  static const String apiBaseUrl = String.fromEnvironment(
    'AQUARIUM_API_BASE_URL',
    defaultValue: '',
  );

  static const String developmentBearerToken = String.fromEnvironment(
    'AQUARIUM_API_DEV_TOKEN',
    defaultValue: '',
  );

  /// Blynk device token is supplied only to private debug builds.
  /// Do not commit the token or ship it in a public/release APK.
  static const String blynkAuthToken = String.fromEnvironment(
    'BLYNK_AUTH_TOKEN',
    defaultValue: '',
  );

  static bool get blynkApiEnabled =>
      kDebugMode && blynkAuthToken.trim().length >= 32;

  static const String deviceId = String.fromEnvironment(
    'AQUARIUM_DEVICE_ID',
    defaultValue: 'aquarium_001',
  );

  /// Must remain false until the firmware command handler, expiry checks,
  /// safe boot states, and physical actuator feedback have been verified.
  static const bool deviceCommandsEnabled = bool.fromEnvironment(
    'AQUARIUM_ENABLE_DEVICE_COMMANDS',
    defaultValue: false,
  );

  static bool get remoteApiEnabled =>
      kDebugMode &&
      apiBaseUrl.trim().isNotEmpty &&
      developmentBearerToken.trim().length >= 32;

  static bool get remoteCommandControlEnabled =>
      remoteApiEnabled && deviceCommandsEnabled;

  static String get apiConfigurationLabel {
    if (!kDebugMode) {
      return 'Remote API disabled in release builds until user authentication is implemented.';
    }
    if (apiBaseUrl.trim().isEmpty) {
      return 'Not configured. Set AQUARIUM_API_BASE_URL for local development.';
    }
    if (developmentBearerToken.trim().length < 32) {
      return 'Not configured. A development API token of at least 32 characters is required.';
    }
    return 'Configured for local development only.';
  }
}
