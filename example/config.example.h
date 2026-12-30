#pragma once

inline constexpr const char* NTP_SERVER = "pool.ntp.org";
inline constexpr const char* API_VERSION = "v1";
inline constexpr const char* API_BASE_URL = "CHANGE_ME";
inline constexpr const char* API_HEARTBEAT_ENDPOINT = "CHANGE_ME";
inline constexpr const char* API_DEVICE_CONFIG_ENDPOINT = "CHANGE_ME";
inline constexpr const char* API_LAUNCH_ENDPOINT = "CHANGE_ME";
inline constexpr const char* API_DEVICE_ID = "";
inline constexpr const char* API_DEVICE_TOKEN = "";

inline constexpr const char* ENROLLMENT_BASE_URL = "";
inline constexpr const char* ENROLLMENT_SITE_URL = "";

// MQTT WebSocket endpoint on the reverse proxy (unencrypted; use only on a trusted network)
inline constexpr const char* MQTT_URI = "CHANGE_ME";

inline constexpr const char* MQTT_PUBLISH_TOPIC = "topic/publish";
inline constexpr const char* MQTT_SUBSCRIBE_TOPIC = "";
inline constexpr const char* MQTT_USER = "";
inline constexpr const char* MQTT_PASSWORD = "";

inline constexpr const char* OTA_MANIFEST_URL = "CHANGE_ME";
inline constexpr const int OTA_FIRMWARE_VERSION = 1;
#define OTA_AUTHENTICATED 1
