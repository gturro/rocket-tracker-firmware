#include "MqttClient.h"

#include <cstdint>
#include <cstring>
#include <cstdio>
#include <esp_idf_version.h>

#include "config.h"
#include "utils/Logger.h"
#include "utils/config_utils.h"
#include "utils/RetryBackoff.h"
#include "cert.h"

namespace {
constexpr const char* kTag = "MQTT";
constexpr uint32_t kConnectTimeoutMs = 15000;

bool elapsed(uint32_t now, uint32_t then, uint32_t interval) {
    const uint32_t difference = now - then;
    // A callback can record a timestamp just after the loop sampled now.
    return difference <= UINT32_MAX / 2 && difference >= interval;
}

bool validFixedCredentials(const ActiveCredentials& credentials) {
    return validDeviceId(credentials.deviceId) &&
           validBase64Url(credentials.apiToken, 43) &&
           credentials.mqttUsername[0] != '\0' &&
           strnlen(credentials.mqttUsername, 65) < 65 &&
           credentials.mqttPassword[0] != '\0' &&
           strnlen(credentials.mqttPassword, 65) < 65 &&
           validMqttTopic(credentials.mqttSubscribeTopic);
}
}  // namespace

MqttClient::MqttClient(const Logger& logger) : logger_(logger) {}

MqttClient::~MqttClient() {
    stop();
}

bool MqttClient::begin() {
    ActiveCredentials credentials;
    std::snprintf(credentials.deviceId, sizeof(credentials.deviceId), "compiled");
    std::memset(credentials.apiToken, 'a', 43);
    credentials.apiToken[43] = '\0';
    if (MQTT_USER != nullptr) std::snprintf(credentials.mqttUsername, sizeof(credentials.mqttUsername), "%s", MQTT_USER);
    if (MQTT_PASSWORD != nullptr) std::snprintf(credentials.mqttPassword, sizeof(credentials.mqttPassword), "%s", MQTT_PASSWORD);
    if (MQTT_SUBSCRIBE_TOPIC != nullptr) std::snprintf(credentials.mqttSubscribeTopic, sizeof(credentials.mqttSubscribeTopic), "%s", MQTT_SUBSCRIBE_TOPIC);
    return begin(credentials);
}

bool MqttClient::begin(const ActiveCredentials& credentials) {
    if (client_ != nullptr) {
        logger_.log(Logger::Level::Warning, kTag, "begin() called twice");
        return false;
    }

    const char* caCertificate = CA_CERT;
    if (MQTT_URI == nullptr || std::strncmp(MQTT_URI, "wss://", 6) != 0 ||
        caCertificate == nullptr || caCertificate[0] == '\0' ||
        !validFixedCredentials(credentials) ||
        credentials.mqttSubscribeTopic[0] == '\0') {
        logger_.log(Logger::Level::Warning, kTag, "MQTT requires WSS, a CA certificate, and credentials");
        return false;
    }
    const char* brokerUri = MQTT_URI;
    const char* username = credentials.mqttUsername;
    const char* password = credentials.mqttPassword;
    const char* subscribeTopic = credentials.mqttSubscribeTopic;

    // Calculate source string lengths.
    const size_t uriLength = strlen(brokerUri);
    const size_t topicLength = strlen(subscribeTopic);
    const size_t usernameLength =
        username == nullptr ? 0 : strlen(username);
    const size_t passwordLength =
        password == nullptr ? 0 : strlen(password);

    // Validate destination buffer capacities.
    if (uriLength == 0 || uriLength >= sizeof(brokerUri_) ||
        topicLength == 0 || topicLength >= sizeof(subscribeTopic_) ||
        usernameLength >= sizeof(username_) ||
        passwordLength >= sizeof(password_)) {
        logger_.log(Logger::Level::Error, kTag, "MQTT config value empty or too long");
        return false;
    }

    // Copy validated strings, including null terminators.
    memcpy(brokerUri_, brokerUri, uriLength + 1);
    memcpy(subscribeTopic_, subscribeTopic, topicLength + 1);

    if (username != nullptr) {
        memcpy(username_, username, usernameLength + 1);
    }

    if (password != nullptr) {
        memcpy(password_, password, passwordLength + 1);
    }

    messageQueue_ = xQueueCreate(kMessageQueueLength, sizeof(Message));
    if (messageQueue_ == nullptr) {
        logger_.log(Logger::Level::Error, kTag, "Failed to create message queue");
        return false;
    }

    esp_mqtt_client_config_t config = {};
#if ESP_IDF_VERSION_MAJOR >= 5
    config.network.disable_auto_reconnect = true;
    config.broker.address.uri = brokerUri_;
    config.broker.verification.certificate = caCertificate;
    config.credentials.username = username_[0] == '\0' ? nullptr : username_;
    config.credentials.authentication.password =
        password_[0] == '\0' ? nullptr : password_;
#else
    config.disable_auto_reconnect = true;
    config.uri = brokerUri_;
    config.cert_pem = caCertificate;
    config.username = username_[0] == '\0' ? nullptr : username_;
    config.password = password_[0] == '\0' ? nullptr : password_;
#endif

    client_ = esp_mqtt_client_init(&config);
    if (client_ == nullptr) {
        logger_.log(Logger::Level::Error, kTag, "esp_mqtt_client_init failed");
        vQueueDelete(messageQueue_);
        messageQueue_ = nullptr;
        return false;
    }

    if (esp_mqtt_client_register_event(client_, MQTT_EVENT_ANY,
                                       onEvent, this) != ESP_OK) {
        logger_.log(Logger::Level::Error, kTag, "Failed to register MQTT event handler");
        esp_mqtt_client_destroy(client_);
        client_ = nullptr;
        vQueueDelete(messageQueue_);
        messageQueue_ = nullptr;
        return false;
    }

    connectionFailure_.store(false);
    attempts_ = 0;
    logger_.log(Logger::Level::Info, kTag, "Initialized");
    return true;
}

void MqttClient::update(uint32_t now, bool networkConnected) {
    if (client_ == nullptr) {
        return;
    }

    if (!networkConnected) {
        if (enabled_.exchange(false) || started_) {
            if (stopConnection(now) && !connectionFailure_.load()) attempted_ = false;
        }
        return;
    }

    if (!enabled_.load()) {
        if (started_ && !stopConnection(now)) return;
        enabled_.store(true);
    }

    switch (state_.load()) {
        case MqttState::CONNECTED:
            return;
        case MqttState::CONNECTING:
            if (elapsed(now, lastAttemptAt_.load(), kConnectTimeoutMs)) {
                connectionFailure_.store(true);
                logger_.logf(Logger::Level::Warning, kTag, "Connect timed out after %u ms",
                             static_cast<unsigned>(now - lastAttemptAt_.load()));
                enabled_.store(false);
                stopConnection(now);
            }
            return;
        case MqttState::DISCONNECTED:
            if (!attempted_ || elapsed(now, lastAttemptAt_.load(), RetryBackoff::delay(attempts_.load()))) {
                startConnection(now);
            }
            return;
    }
}

bool MqttClient::startConnection(uint32_t now) {
    if (client_ == nullptr) {
        return false;
    }

    lastAttemptAt_.store(now);
    attempted_ = true;
    if (attempts_.load() < 32) ++attempts_;
    state_.store(MqttState::CONNECTING);
    esp_err_t err;
    if (!started_) {
        logger_.log(Logger::Level::Info, kTag, "Starting connection");
        err = esp_mqtt_client_start(client_);
    } else {
        logger_.log(Logger::Level::Info, kTag, "Reconnecting");
        err = esp_mqtt_client_reconnect(client_);
    }

    if (err != ESP_OK) {
        connectionFailure_.store(true);
        logger_.logf(Logger::Level::Error, kTag, "Connection attempt failed: %s", esp_err_to_name(err));
        state_.store(MqttState::DISCONNECTED);
        return false;
    }

    started_ = true;
    return true;
}

bool MqttClient::stopConnection(uint32_t now) {
    enabled_.store(false);
    if (started_) {
        const esp_err_t error = esp_mqtt_client_stop(client_);
        if (error != ESP_OK) {
            logger_.logf(Logger::Level::Error, kTag, "Stop failed: %s", esp_err_to_name(error));
            return false;
        }
        started_ = false;
        lastAttemptAt_.store(now);
    }
    state_.store(MqttState::DISCONNECTED);
    Message discarded;
    while (messageQueue_ != nullptr && xQueueReceive(messageQueue_, &discarded, 0) == pdTRUE) {}
    return true;
}

MqttState MqttClient::getState() const {
    return state_.load();
}

bool MqttClient::hasConnectionFailure() const {
    return connectionFailure_.load();
}

void MqttClient::setProbeMode(bool enabled) {
    probeMode_.store(enabled);
}

bool MqttClient::pollMessage(Message& message) {
    return messageQueue_ != nullptr &&
           xQueueReceive(messageQueue_, &message, 0) == pdTRUE;
}

uint32_t MqttClient::droppedMessageCount() const {
    return droppedMessages_.load();
}

void MqttClient::stop() {
    if (client_ != nullptr) {
        enabled_.store(false);
        if (started_ && esp_mqtt_client_stop(client_) != ESP_OK) {
            logger_.log(Logger::Level::Error, kTag, "Failed to stop MQTT client");
        }
        esp_mqtt_client_destroy(client_);
        client_ = nullptr;
        logger_.log(Logger::Level::Info, kTag, "Stopped");
    }
    started_ = false;
    attempted_ = false;
    state_ = MqttState::DISCONNECTED;

    if (messageQueue_ != nullptr) {
        vQueueDelete(messageQueue_);
        messageQueue_ = nullptr;
    }
}

void MqttClient::onEvent(void* handlerArgument,
                         esp_event_base_t,
                         int32_t eventId,
                         void* eventData) {
    auto* self = static_cast<MqttClient*>(handlerArgument);
    if (self != nullptr && eventData != nullptr) {
        self->handleEvent(eventId,
                          static_cast<esp_mqtt_event_handle_t>(eventData));
    }
}

void MqttClient::handleEvent(int32_t eventId,
                             const esp_mqtt_event_handle_t event) {
    if (!enabled_.load()) return;
    switch (static_cast<esp_mqtt_event_id_t>(eventId)) {
        case MQTT_EVENT_CONNECTED: {
            MqttState expected = MqttState::CONNECTING;
            if (!state_.compare_exchange_strong(expected, MqttState::CONNECTED)) break;
            attempts_.store(0);
            connectionFailure_.store(false);
            if (probeMode_.load()) {
                logger_.log(Logger::Level::Info, kTag, "Broker test connected");
            } else {
                logger_.log(Logger::Level::Info, kTag, "Connected; subscribing");
                esp_mqtt_client_subscribe(client_, subscribeTopic_, 0);
            }
            break;
        }
        case MQTT_EVENT_DISCONNECTED:
            connectionFailure_.store(true);
            logger_.log(Logger::Level::Warning, kTag, "Disconnected");
            lastAttemptAt_.store(millis());
            if (state_.exchange(MqttState::DISCONNECTED) == MqttState::CONNECTED) {
                attempts_.store(1);
            }
            break;
        case MQTT_EVENT_SUBSCRIBED:
            logger_.logf(Logger::Level::Info, kTag, "Subscribed, msg_id=%d", event->msg_id);
            break;
        case MQTT_EVENT_ERROR:
            connectionFailure_.store(true);
            if (event->error_handle != nullptr) {
                logger_.logf(Logger::Level::Error, kTag, "Error event, type=%d", event->error_handle->error_type);
            } else {
                logger_.log(Logger::Level::Error, kTag, "Error event without details");
            }
            break;
        case MQTT_EVENT_DATA: {
            if (probeMode_.load()) break;
            if (event->topic_len < 0 || event->data_len < 0 ||
                event->current_data_offset != 0 ||
                event->total_data_len != event->data_len ||
                static_cast<size_t>(event->topic_len) > kMaxTopicBytes ||
                static_cast<size_t>(event->data_len) > kMaxPayloadBytes) {
                droppedMessages_.fetch_add(1);
                logger_.log(Logger::Level::Warning, kTag, "Dropped invalid/oversized message");
                break;
            }

            Message message = {};
            message.topicLength = static_cast<size_t>(event->topic_len);
            message.payloadLength = static_cast<size_t>(event->data_len);
            if (message.topicLength > 0) {
                memcpy(message.topic, event->topic, message.topicLength);
            }
            message.topic[message.topicLength] = '\0';
            if (message.payloadLength > 0) {
                memcpy(message.payload, event->data, message.payloadLength);
            }
            if (messageQueue_ == nullptr ||
                xQueueSend(messageQueue_, &message, 0) != pdTRUE) {
                droppedMessages_.fetch_add(1);
                logger_.log(Logger::Level::Warning, kTag, "Message queue full; dropped message");
            } else {
                logger_.logf(Logger::Level::Debug, kTag, "Message received (%u bytes)",
                             static_cast<unsigned>(message.payloadLength));
            }
            break;
        }
        default:
            break;
    }
}

bool MqttClient::hasCredentials() const {
    return isConfiguredValue(MQTT_USER) && isConfiguredValue(MQTT_PASSWORD);
}