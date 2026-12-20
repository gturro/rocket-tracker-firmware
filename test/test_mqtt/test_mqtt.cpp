#include "connectivity/mqtt/MqttClient.h"
#include "utils/Logger.h"

#include <cassert>
#include <cstring>
#include <deque>
#include <string>
#include <vector>

struct FakeQueue {
    std::deque<MqttClient::Message> messages;
    std::size_t capacity = 0;
};
struct FakeClient {};
const char* MQTT_URI = "wss://private-broker/mqtt";
const char* MQTT_USER = "private-user";
const char* MQTT_PASSWORD = "private-password";
const char* MQTT_SUBSCRIBE_TOPIC = "private-topic";
const char* mqttCaCert = "test-ca";
std::uint32_t clockMs = 0;
std::uint32_t millis() { return clockMs; }

namespace {
FakeClient client;
FakeQueue queue;
EventHandler callback = nullptr;
void* callbackContext = nullptr;
std::vector<std::string> messages;
int subscriptions = 0;
int queuedMessages = 0;
int starts = 0;
int stops = 0;
int reconnects = 0;

void sink(Logger::Level, const char* tag, const char* message) {
    assert(std::string(tag) == "MQTT");
    const std::string text(message);
    assert(text.find("private-") == std::string::npos);
    messages.push_back(text);
}
}

QueueHandle_t xQueueCreate(UBaseType_t length, std::size_t itemSize) {
    assert(itemSize == sizeof(MqttClient::Message));
    queue.capacity = length;
    queue.messages.clear();
    return &queue;
}
BaseType_t xQueueSend(QueueHandle_t target, const void* item, unsigned) {
    if (target->messages.size() == target->capacity) return 0;
    target->messages.push_back(*static_cast<const MqttClient::Message*>(item));
    ++queuedMessages;
    return pdTRUE;
}
BaseType_t xQueueReceive(QueueHandle_t target, void* item, unsigned) {
    if (target->messages.empty()) return 0;
    *static_cast<MqttClient::Message*>(item) = target->messages.front();
    target->messages.pop_front();
    return pdTRUE;
}
void vQueueDelete(QueueHandle_t target) { target->messages.clear(); }
const char* esp_err_to_name(esp_err_t) { return "ERROR"; }
esp_mqtt_client_handle_t esp_mqtt_client_init(const esp_mqtt_client_config_t* config) {
    assert(config->broker.verification.certificate == mqttCaCert);
    return &client;
}
esp_err_t esp_mqtt_client_register_event(esp_mqtt_client_handle_t, int,
                                        EventHandler handler, void* context) {
    callback = handler;
    callbackContext = context;
    return ESP_OK;
}
esp_err_t esp_mqtt_client_start(esp_mqtt_client_handle_t) { ++starts; return ESP_OK; }
esp_err_t esp_mqtt_client_reconnect(esp_mqtt_client_handle_t) { ++reconnects; return ESP_OK; }
esp_err_t esp_mqtt_client_disconnect(esp_mqtt_client_handle_t) { return ESP_OK; }
esp_err_t esp_mqtt_client_stop(esp_mqtt_client_handle_t) { ++stops; return ESP_OK; }
esp_err_t esp_mqtt_client_destroy(esp_mqtt_client_handle_t) { return ESP_OK; }
int esp_mqtt_client_subscribe(esp_mqtt_client_handle_t, const char*, int) { ++subscriptions; return 0; }

int main() {
    Logger logger(sink);
    MqttClient mqtt(logger);
    MQTT_URI = "ws://private-broker/mqtt";
    assert(!mqtt.begin());
    MQTT_URI = "wss://private-broker/mqtt";
    mqttCaCert = "";
    assert(!mqtt.begin());
    mqttCaCert = nullptr;
    assert(!mqtt.begin());
    mqttCaCert = "test-ca";
    mqtt.setProbeMode(true);
    assert(mqtt.begin());
    assert(messages.back() == "Initialized");
    mqtt.update(0, true);
    assert(messages.back() == "Starting connection");
    assert(callback != nullptr);
    FakeEvent event = {};
    callback(callbackContext, nullptr, MQTT_EVENT_ERROR, &event);
    assert(mqtt.hasConnectionFailure());
    assert(messages.back() == "Error event without details");
    callback(callbackContext, nullptr, MQTT_EVENT_CONNECTED, &event);
    assert(mqtt.getState() == MqttState::CONNECTED);
    assert(!mqtt.hasConnectionFailure());
    assert(messages.back() == "Broker test connected" && subscriptions == 0);
    event.data = "stale";
    event.data_len = 5;
    event.total_data_len = 5;
    callback(callbackContext, nullptr, MQTT_EVENT_DATA, &event);
    assert(queuedMessages == 0);
    mqtt.stop();
    mqtt.setProbeMode(false);
    assert(mqtt.begin());
    mqtt.update(0, true);
    callback(callbackContext, nullptr, MQTT_EVENT_CONNECTED, &event);
    assert(messages.back() == "Connected; subscribing");
    assert(subscriptions == 1);
    event.msg_id = 42;
    callback(callbackContext, nullptr, MQTT_EVENT_SUBSCRIBED, &event);
    assert(messages.back() == "Subscribed, msg_id=42");
    event.topic = MQTT_SUBSCRIBE_TOPIC;
    event.topic_len = 13;
    event.data = "payload";
    event.data_len = 7;
    event.total_data_len = 7;
    callback(callbackContext, nullptr, MQTT_EVENT_DATA, &event);
    assert(messages.back() == "Message received (7 bytes)");
    assert(queuedMessages == 1);

    clockMs = 100;
    mqtt.update(clockMs, false);
    const int stopped = stops;
    mqtt.update(clockMs + 1, false);
    assert(stops == stopped);
    MqttClient::Message received = {};
    assert(!mqtt.pollMessage(received));
    callback(callbackContext, nullptr, MQTT_EVENT_CONNECTED, &event);
    callback(callbackContext, nullptr, MQTT_EVENT_DATA, &event);
    assert(mqtt.getState() == MqttState::DISCONNECTED && !mqtt.pollMessage(received));

    clockMs = 101;
    mqtt.update(clockMs, true);
    assert(starts == 3 && mqtt.getState() == MqttState::CONNECTING);
    callback(callbackContext, nullptr, MQTT_EVENT_CONNECTED, &event);
    callback(callbackContext, nullptr, MQTT_EVENT_DATA, &event);
    assert(mqtt.pollMessage(received));
    assert(received.payloadLength == 7 && std::memcmp(received.payload, "payload", 7) == 0);

    clockMs = 102;
    callback(callbackContext, nullptr, MQTT_EVENT_DISCONNECTED, &event);
    mqtt.update(101, true);
    assert(reconnects == 0);
    clockMs = 5101;
    mqtt.update(clockMs, true);
    assert(reconnects == 0);
    clockMs = 5102;
    mqtt.update(clockMs, true);
    assert(reconnects == 1 && mqtt.getState() == MqttState::CONNECTING);
    callback(callbackContext, nullptr, MQTT_EVENT_CONNECTED, &event);

    mqtt.stop();
    assert(mqtt.begin());
    clockMs = 0xffffff00u;
    mqtt.update(clockMs, true);
    assert(mqtt.getState() == MqttState::CONNECTING);
    clockMs += 15000;
    mqtt.update(clockMs, true);
    assert(mqtt.getState() == MqttState::DISCONNECTED && mqtt.hasConnectionFailure());
    const int startsAfterTimeout = starts;
    clockMs += 4999;
    mqtt.update(clockMs, true);
    assert(starts == startsAfterTimeout);
    ++clockMs;
    mqtt.update(clockMs, true);
    assert(starts == startsAfterTimeout + 1);
    for (std::uint32_t interval : {10000u, 20000u, 40000u, 80000u, 160000u,
                                   320000u, 640000u, 1280000u, 1800000u, 1800000u}) {
        clockMs += 15000;
        mqtt.update(clockMs, true);
        assert(mqtt.getState() == MqttState::DISCONNECTED);
        const int previousStarts = starts;
        clockMs += interval - 1;
        mqtt.update(clockMs, true);
        assert(starts == previousStarts);
        ++clockMs;
        mqtt.update(clockMs, true);
        assert(starts == previousStarts + 1);
    }
    callback(callbackContext, nullptr, MQTT_EVENT_CONNECTED, &event);
    clockMs += 1;
    callback(callbackContext, nullptr, MQTT_EVENT_DISCONNECTED, &event);
    const int previousReconnects = reconnects;
    clockMs += 4999;
    mqtt.update(clockMs, true);
    assert(reconnects == previousReconnects);
    ++clockMs;
    mqtt.update(clockMs, true);
    assert(reconnects == previousReconnects + 1);
}
