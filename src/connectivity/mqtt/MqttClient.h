#pragma once

#include <Arduino.h>
#include <atomic>
#include <esp_event.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <mqtt_client.h>
#include "../../config/enrollment/EnrollmentStore.h"

class Logger;

enum class MqttState {
    DISCONNECTED,
    CONNECTING,
    CONNECTED
};

class MqttClient {
public:
    static constexpr size_t kMaxTopicBytes = 128;
    static constexpr size_t kMaxPayloadBytes = 512;

    struct Message {
        size_t topicLength;
        size_t payloadLength;
        char topic[kMaxTopicBytes + 1];
        uint8_t payload[kMaxPayloadBytes];
    };

    explicit MqttClient(const Logger& logger);
    MqttClient(const MqttClient&) = delete;
    MqttClient& operator=(const MqttClient&) = delete;
    ~MqttClient();

    bool begin();
    bool begin(const ActiveCredentials& credentials);
    void update(uint32_t now, bool networkConnected);
    MqttState getState() const;
    bool hasConnectionFailure() const;
    uint32_t retryCount() const {
        const uint32_t attempts = attempts_.load();
        return attempts > 1 ? attempts - 1 : 0;
    }
    void setProbeMode(bool enabled);
    bool pollMessage(Message& message);
    uint32_t droppedMessageCount() const;
    void stop();

private:
    static constexpr size_t kMaxUriBytes = 192;
    static constexpr size_t kMaxCredentialBytes = 64;
    static constexpr UBaseType_t kMessageQueueLength = 4;

    bool startConnection(uint32_t now);
    bool stopConnection(uint32_t now);
    bool hasCredentials() const;
    static void onEvent(void* handlerArgument,
                        esp_event_base_t eventBase,
                        int32_t eventId,
                        void* eventData);
    void handleEvent(int32_t eventId, const esp_mqtt_event_handle_t event);

    const Logger& logger_;
    std::atomic<MqttState> state_{MqttState::DISCONNECTED};
    std::atomic<bool> probeMode_{false};
    std::atomic<bool> connectionFailure_{false};
    char brokerUri_[kMaxUriBytes] = {};
    char subscribeTopic_[kMaxTopicBytes + 1] = {};
    char username_[kMaxCredentialBytes] = {};
    char password_[kMaxCredentialBytes] = {};
    std::atomic<uint32_t> lastAttemptAt_{0};
    std::atomic<bool> enabled_{false};
    bool started_ = false;
    bool attempted_ = false;
    std::atomic<uint32_t> attempts_{0};
    esp_mqtt_client_handle_t client_ = nullptr;
    QueueHandle_t messageQueue_ = nullptr;
    std::atomic<uint32_t> droppedMessages_{0};
};
