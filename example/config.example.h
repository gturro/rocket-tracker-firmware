#pragma once

inline constexpr const char* NTP_SERVER = "pool.ntp.org";
inline constexpr const char* API_VERSION = "v1";
inline constexpr const char* API_BASE_URL = "CHANGE_ME";
inline constexpr const char* API_DEVICE_ID = "ESP32-Q";
inline constexpr const char* API_DEVICE_TOKEN = "CHANGE_ME";
inline constexpr const char* API_HEARTBEAT_ENDPOINT = "CHANGE_ME";
inline constexpr const char* API_DEVICE_CONFIG_ENDPOINT = "CHANGE_ME";
inline constexpr const char* API_LAUNCH_ENDPOINT = "CHANGE_ME";

// MQTT WebSocket endpoint on the reverse proxy (unencrypted; use only on a trusted network)
inline constexpr const char* MQTT_URI = "CHANGE_ME";

// Optional MQTT credentials
inline constexpr const char* MQTT_USER = "CHANGE_ME";
inline constexpr const char* MQTT_PASSWORD = "CHANGE_ME";

inline constexpr const char* MQTT_PUBLISH_TOPIC = "topic/publish";
inline constexpr const char* MQTT_SUBSCRIBE_TOPIC = "topic/subscribe";

inline constexpr const char* OTA_MANIFEST_URL = "CHANGE_ME";
inline constexpr const int OTA_FIRMWARE_VERSION = 1;
#define OTA_AUTHENTICATED 1
