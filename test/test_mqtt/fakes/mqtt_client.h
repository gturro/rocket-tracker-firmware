#pragma once

#include <cstdint>
#include <esp_event.h>

using esp_err_t = int;
constexpr esp_err_t ESP_OK = 0;
const char* esp_err_to_name(esp_err_t error);

struct FakeClient;
using esp_mqtt_client_handle_t = FakeClient*;

struct esp_mqtt_client_config_t {
    struct { bool disable_auto_reconnect; } network;
    struct {
        struct { const char* uri; } address;
        struct { const char* certificate; } verification;
    } broker;
    struct {
        const char* username;
        struct { const char* password; } authentication;
    } credentials;
};

struct FakeError { int error_type; };
struct FakeEvent {
    int msg_id;
    FakeError* error_handle;
    int topic_len;
    int data_len;
    int current_data_offset;
    int total_data_len;
    const char* topic;
    const char* data;
};
using esp_mqtt_event_handle_t = FakeEvent*;
enum esp_mqtt_event_id_t {
    MQTT_EVENT_ANY,
    MQTT_EVENT_CONNECTED,
    MQTT_EVENT_DISCONNECTED,
    MQTT_EVENT_SUBSCRIBED,
    MQTT_EVENT_ERROR,
    MQTT_EVENT_DATA
};
using EventHandler = void (*)(void*, esp_event_base_t, int32_t, void*);

esp_mqtt_client_handle_t esp_mqtt_client_init(const esp_mqtt_client_config_t* config);
esp_err_t esp_mqtt_client_register_event(esp_mqtt_client_handle_t client, int event,
                                        EventHandler handler, void* context);
esp_err_t esp_mqtt_client_start(esp_mqtt_client_handle_t client);
esp_err_t esp_mqtt_client_reconnect(esp_mqtt_client_handle_t client);
esp_err_t esp_mqtt_client_disconnect(esp_mqtt_client_handle_t client);
esp_err_t esp_mqtt_client_stop(esp_mqtt_client_handle_t client);
esp_err_t esp_mqtt_client_destroy(esp_mqtt_client_handle_t client);
int esp_mqtt_client_subscribe(esp_mqtt_client_handle_t client, const char* topic, int qos);
