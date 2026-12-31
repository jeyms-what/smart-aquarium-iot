import 'dart:async';
import 'dart:convert';
import 'dart:io';

import '../models/telemetry_reading.dart';

/// Read-only adapter for the Blynk Cloud External API.
///
/// The device token must be supplied at build time and must never be committed.
/// This direct mobile integration is for private development/demo builds only:
/// a token embedded in an APK can be extracted. Production should proxy Blynk
/// through an authenticated backend.
class BlynkApiClient {
  BlynkApiClient({
    required String authToken,
    HttpClient? httpClient,
    String server = 'blynk.cloud',
  })  : _authToken = authToken.trim(),
        _httpClient = httpClient ?? HttpClient(),
        _server = server;

  final String _authToken;
  final HttpClient _httpClient;
  final String _server;

  bool get isConfigured => _authToken.length >= 32;

  Future<List<TelemetryReading>> fetchLatest({
    required String deviceId,
  }) async {
    if (!isConfigured) {
      throw const BlynkApiException('Blynk token is not configured.');
    }

    final uri = Uri.https(
      _server,
      '/external/api/get',
      <String, String>{
        'token': _authToken,
      },
    );
    final requestUri = Uri.parse(
      '${uri.toString()}&V0&V1&V2&V3',
    );

    final request = await _httpClient
        .getUrl(requestUri)
        .timeout(const Duration(seconds: 8));
    request.headers.set(HttpHeaders.acceptHeader, 'application/json');

    final response = await request.close().timeout(
          const Duration(seconds: 8),
        );
    final body = await utf8.decoder
        .bind(response)
        .join()
        .timeout(const Duration(seconds: 8));

    if (response.statusCode != HttpStatus.ok) {
      throw BlynkApiException(
        _extractError(body) ?? 'Blynk returned HTTP ${response.statusCode}.',
      );
    }

    final dynamic decoded;
    try {
      decoded = jsonDecode(body);
    } on FormatException {
      throw const BlynkApiException(
        'Blynk returned an unexpected response. Check the API server and device token.',
      );
    }

    if (decoded is! Map<String, dynamic>) {
      throw const BlynkApiException('Blynk response is not a JSON object.');
    }
    if (decoded.containsKey('error')) {
      throw BlynkApiException(_extractError(body) ?? 'Blynk API request failed.');
    }

    final now = DateTime.now().toUtc();
    final sequence = now.millisecondsSinceEpoch;

    return <TelemetryReading>[
      _reading(
        decoded: decoded,
        pin: 'v0',
        sensorCode: 'water_temperature',
        unit: 'degC',
        deviceId: deviceId,
        now: now,
        sequence: sequence,
      ),
      _reading(
        decoded: decoded,
        pin: 'v1',
        sensorCode: 'tds',
        unit: 'ppm',
        deviceId: deviceId,
        now: now,
        sequence: sequence,
      ),
      _reading(
        decoded: decoded,
        pin: 'v2',
        sensorCode: 'turbidity_voltage',
        unit: 'V',
        deviceId: deviceId,
        now: now,
        sequence: sequence,
      ),
      _reading(
        decoded: decoded,
        pin: 'v3',
        sensorCode: 'water_distance',
        unit: 'cm',
        deviceId: deviceId,
        now: now,
        sequence: sequence,
      ),
    ];
  }

  TelemetryReading _reading({
    required Map<String, dynamic> decoded,
    required String pin,
    required String sensorCode,
    required String unit,
    required String deviceId,
    required DateTime now,
    required int sequence,
  }) {
    final raw = decoded[pin] ?? decoded[pin.toUpperCase()];
    final value = raw is num ? raw.toDouble() : double.tryParse('$raw');
    final valid = value != null && value.isFinite;

    return TelemetryReading(
      eventId: 'blynk-$pin-$sequence',
      deviceId: deviceId,
      sensorCode: sensorCode,
      value: valid ? value : null,
      unit: unit,
      isValid: valid,
      measuredAt: now,
      receivedAt: now,
      // Blynk's multi-pin GET response provides values, not measurement
      // timestamps. Do not claim that phone receipt time is sensor time.
      timeQuality: 'uptime_only',
      sequenceNumber: sequence,
    );
  }

  String? _extractError(String body) {
    try {
      final decoded = jsonDecode(body);
      if (decoded is Map) {
        final error = decoded['error'];
        if (error is Map && error['message'] is String) {
          return error['message'] as String;
        }
        if (error is String) return error;
      }
    } catch (_) {
      // Return the HTTP status if the server did not return JSON.
    }
    return null;
  }

  void close() => _httpClient.close(force: true);
}

class BlynkApiException implements Exception {
  const BlynkApiException(this.message);

  final String message;

  @override
  String toString() => message;
}
