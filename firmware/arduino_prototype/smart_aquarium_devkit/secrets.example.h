// Copy this file to secrets.h and enter local values.
// secrets.h is ignored by Git. Never commit Wi-Fi or MQTT passwords.

#define WIFI_SSID "YOUR_2_4_GHZ_WIFI_NAME"
#define WIFI_PASSWORD "YOUR_WIFI_PASSWORD"

// IPv4 address of the Windows PC running Docker/Mosquitto.
// Example only: 192.168.1.100
#define MQTT_BROKER_HOST "192.168.1.100"
#define MQTT_BROKER_PORT 1883

// Must match the device account created by scripts/setup-local-mqtt.ps1.
#define MQTT_DEVICE_USERNAME "aquarium_001"
#define MQTT_DEVICE_PASSWORD "YOUR_AQUARIUM_001_PASSWORD"
