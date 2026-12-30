#include "EnrollmentClient.h"

#include "../ConfigManager.h"
#include "config.h"
#include "cert.h"
#include "utils/Logger.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <esp_random.h>
#include <mbedtls/base64.h>
#include <cstring>
#include <ctime>

namespace {
constexpr size_t kMaxResponseBytes = 4096;
constexpr uint16_t kTimeoutMs = 5000;

size_t base64UrlEncode(const uint8_t* input, size_t length,
                       char* output, size_t capacity) {
    size_t encoded = 0;
    if (capacity == 0 ||
        mbedtls_base64_encode(reinterpret_cast<unsigned char*>(output), capacity,
                              &encoded, input, length) != 0) return 0;
    char* end = output + encoded;
    while (end > output && end[-1] == '=') --end;
    *end = '\0';
    for (char* p = output; p < end; ++p) {
        if (*p == '+') *p = '-';
        else if (*p == '/') *p = '_';
    }

    return static_cast<size_t>(end - output);
}

void randomBytes(uint8_t* output, size_t length) {
    size_t emitted = 0;
    while (emitted < length) {
        uint32_t value = esp_random();
        size_t count = length - emitted;
        if (count > sizeof(value)) count = sizeof(value);
        memcpy(output + emitted, &value, count);
        emitted += count;
    }
}

bool expiresNow(uint32_t expiresAt) {
    if (expiresAt == 0) return false;
    const time_t now = time(nullptr);
    return now > 0 && static_cast<uint32_t>(now) >= expiresAt;
}
}

bool validFixedMqttCredentials(const ActiveCredentials& credentials);

EnrollmentClient::EnrollmentClient(ConfigManager& config, Logger& logger)
    : config_(config), logger_(logger) {}

void EnrollmentClient::begin(WiFiClientSecure& networkClient) {
    if (began_) return;
    began_ = true;
    networkClient_ = &networkClient;
    if (!identity_.load()) {
        logger_.log(Logger::Level::Error, "Enrollment: factory identity unavailable");
    } else {
        String identityString = String("Enrollment: factory identity loaded") +
                                String(identity_.factoryId());
        logger_.log(Logger::Level::Info, identityString.c_str());
    }
}

bool EnrollmentClient::postJson(const char* path, const char* body,
                                char* response, size_t responseCapacity,
                                int& httpStatus) {
    if (networkClient_ == nullptr || ENROLLMENT_BASE_URL[0] == '\0' ||
        CA_CERT[0] == '\0') return false;

    char url[192] = {};
    const size_t baseLength = strnlen(ENROLLMENT_BASE_URL, 160);
    const int length = snprintf(url, sizeof(url), "%.*s%s",
                                static_cast<int>(baseLength),
                                ENROLLMENT_BASE_URL,
                                path);
    if (length < 0 || length >= static_cast<int>(sizeof(url))) return false;

    HTTPClient http;
    http.setConnectTimeout(kTimeoutMs);
    http.setTimeout(kTimeoutMs);
    http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
    networkClient_->setCACert(CA_CERT);
    if (!http.begin(*networkClient_, url)) return false;
    http.addHeader("Content-Type", "application/json");
    http.addHeader("Cache-Control", "no-store");
    httpStatus = http.POST(body);
    if (httpStatus >= 200 && httpStatus < 300) {
        const int size = http.getSize();
        if (size < 0 || size > static_cast<int>(responseCapacity - 1) ||
            http.getStreamPtr() == nullptr) {
            http.end();
            return false;
        }
        const size_t received = networkClient_->readBytes(response,
                                                           static_cast<size_t>(size));
        response[received] = '\0';
        http.end();
        return received == static_cast<size_t>(size);
    }
    http.end();
    return false;
}

void EnrollmentClient::clearExpired() {
    EnrollmentRecord& record = const_cast<EnrollmentRecord&>(config_.enrollment());
    if (record.state == EnrollmentState::Pending &&
        expiresNow(record.expiresAt)) {
        if (config_.clearEnrollment()) {
            logger_.log(Logger::Level::Warning, "Enrollment: pending code expired");
        }
        nextAttemptMs_ = millis() + 1000;
    }
}

void EnrollmentClient::startEnrollment() {
    if (!identity_.isAvailable()) return;

    EnrollmentRecord record = config_.enrollment();
    if (record.state == EnrollmentState::None) {
        randomBytes(record.verifier, sizeof(record.verifier));
        bool allZero = true;
        for (uint8_t byte : record.verifier) allZero &= byte == 0;
        if (allZero) return;
        record.state = EnrollmentState::Pending;
        record.enrollmentId[0] = '\0';
        record.code[0] = '\0';
        record.expiresAt = 0;
        if (!config_.saveEnrollment(record)) {
            logger_.log(Logger::Level::Error, "Enrollment: could not persist verifier");
            return;
        }
    }

    char verifier[44] = {};
    if (base64UrlEncode(record.verifier, sizeof(record.verifier),
                        verifier, sizeof(verifier)) != 43) return;

    char challengeBody[384] = {};
    snprintf(challengeBody, sizeof(challengeBody),
             "{\"factory_id\":\"%s\"}", identity_.factoryId());
    char response[kMaxResponseBytes] = {};
    int status = 0;
    if (!postJson("/challenge", challengeBody, response, sizeof(response), status)) {
        logger_.logf(Logger::Level::Warning, "Enrollment",
                     "Challenge request failed (HTTP %d)", status);
        nextAttemptMs_ = millis() + 5000;
        return;
    }

    JsonDocument document;
    if (deserializeJson(document, response) ||
        !document["challenge_id"].is<const char*>()) {
        logger_.log(Logger::Level::Warning, "Enrollment: invalid challenge response");
        return;
    }
    const char* challengeId = document["challenge_id"];
    char canonical[512] = {};
    snprintf(canonical, sizeof(canonical), "enrollment-v1\n%s\n%s\n%s",
             identity_.factoryId(), challengeId, verifier);
    char proof[512] = {};
    if (!identity_.sign(reinterpret_cast<const uint8_t*>(canonical),
                        strlen(canonical), proof, sizeof(proof))) {
        logger_.log(Logger::Level::Error, "Enrollment: factory proof unavailable");
        return;
    }

    char startBody[1100] = {};
    snprintf(startBody, sizeof(startBody),
             "{\"factory_id\":\"%s\",\"challenge_id\":\"%s\",\"verifier\":\"%s\",\"proof\":\"%s\"}",
             identity_.factoryId(), challengeId, verifier, proof);
    response[0] = '\0';
    if (!postJson("/start", startBody, response, sizeof(response), status)) {
        logger_.logf(Logger::Level::Warning, "Enrollment",
                     "Start request failed (HTTP %d)", status);
        nextAttemptMs_ = millis() + 5000;
        return;
    }

    JsonDocument start;
    if (deserializeJson(start, response) ||
        !start["enrollment_id"].is<const char*>() ||
        !start["code"].is<const char*>()) {
        logger_.log(Logger::Level::Warning, "Enrollment: invalid start response");
        return;
    }
    const char* id = start["enrollment_id"];
    const char* code = start["code"];
    if (strnlen(id, 129) >= 129 || strnlen(code, 17) >= 17 ||
        strnlen(code, 17) == 0) return;

    const uint32_t lifetime = start["expires_in"].is<uint32_t>()
                                  ? start["expires_in"].as<uint32_t>() : 900;
    record = config_.enrollment();
    snprintf(record.enrollmentId, sizeof(record.enrollmentId), "%s", id);
    snprintf(record.code, sizeof(record.code), "%s", code);
    record.expiresAt = lifetime > 0 && lifetime <= 900
                           ? static_cast<uint32_t>(time(nullptr)) + lifetime
                           : static_cast<uint32_t>(time(nullptr)) + 900;
    if (!config_.saveEnrollment(record)) {
        logger_.log(Logger::Level::Error, "Enrollment: could not persist session");
        return;
    }
    pollIntervalMs_ = start["poll_interval_ms"].is<uint32_t>()
                          ? start["poll_interval_ms"].as<uint32_t>() : 5000;
    if (pollIntervalMs_ < 5000) pollIntervalMs_ = 5000;
    if (pollIntervalMs_ > 60000) pollIntervalMs_ = 60000;
    nextAttemptMs_ = millis() + pollIntervalMs_;
}

void EnrollmentClient::pollEnrollment() {
    EnrollmentRecord record = config_.enrollment();
    if (record.enrollmentId[0] == '\0') return;
    char verifier[44] = {};
    if (base64UrlEncode(record.verifier, sizeof(record.verifier),
                        verifier, sizeof(verifier)) != 43) return;

    char body[384] = {};
    snprintf(body, sizeof(body),
             "{\"enrollment_id\":\"%s\",\"verifier\":\"%s\"}",
             record.enrollmentId, verifier);
    char response[kMaxResponseBytes] = {};
    int status = 0;
    if (!postJson("/status", body, response, sizeof(response), status)) {
        nextAttemptMs_ = millis() + pollIntervalMs_;
        return;
    }

    JsonDocument document;
    if (deserializeJson(document, response)) {
        logger_.log(Logger::Level::Warning, "Enrollment: invalid poll response");
        nextAttemptMs_ = millis() + pollIntervalMs_;
        return;
    }
    const char* enrollmentStatus = document["status"] | "";
    if (strcmp(enrollmentStatus, "expired") == 0 ||
        strcmp(enrollmentStatus, "revoked") == 0) {
        config_.clearEnrollment();
        nextAttemptMs_ = millis() + 1000;
        return;
    }
    if (strcmp(enrollmentStatus, "pending") != 0 &&
        strcmp(enrollmentStatus, "claimed") != 0) {
        nextAttemptMs_ = millis() + pollIntervalMs_;
        return;
    }

    JsonObjectConst credentials = document["credentials"];
    if (credentials.isNull()) {
        nextAttemptMs_ = millis() + pollIntervalMs_;
        return;
    }
    const char* deviceId = credentials["device_id"] | "";
    const char* apiToken = credentials["api_token"] | "";
    const char* mqttUser = credentials["mqtt_username"] | "";
    const char* mqttPassword = credentials["mqtt_password"] | "";
    const char* mqttTopic = credentials["mqtt_subscribe_topic"] | "";

    ActiveCredentials active = {};
    snprintf(active.deviceId, sizeof(active.deviceId), "%s", deviceId);
    snprintf(active.apiToken, sizeof(active.apiToken), "%s", apiToken);
    snprintf(active.mqttUsername, sizeof(active.mqttUsername), "%s", mqttUser);
    snprintf(active.mqttPassword, sizeof(active.mqttPassword), "%s", mqttPassword);
    snprintf(active.mqttSubscribeTopic, sizeof(active.mqttSubscribeTopic), "%s", mqttTopic);

    if (!validDeviceId(active.deviceId) ||
        !validBase64Url(active.apiToken, 43) ||
        !validFixedMqttCredentials(active)) {
        logger_.log(Logger::Level::Error, "Enrollment: invalid credential response");
        nextAttemptMs_ = millis() + pollIntervalMs_;
        return;
    }

    record.credentials = active;
    record.state = EnrollmentState::AwaitingAcknowledgment;
    if (!config_.saveEnrollment(record)) {
        logger_.log(Logger::Level::Error, "Enrollment: could not persist credentials");
        nextAttemptMs_ = millis() + pollIntervalMs_;
        return;
    }
    acknowledgeEnrollment();
}

bool validFixedMqttCredentials(const ActiveCredentials& credentials) {
    return credentials.mqttUsername[0] != '\0' &&
           strnlen(credentials.mqttUsername, sizeof(credentials.mqttUsername)) <
               sizeof(credentials.mqttUsername) &&
           credentials.mqttPassword[0] != '\0' &&
           strnlen(credentials.mqttPassword, sizeof(credentials.mqttPassword)) <
               sizeof(credentials.mqttPassword) &&
           validMqttTopic(credentials.mqttSubscribeTopic);
}

void EnrollmentClient::acknowledgeEnrollment() {
    EnrollmentRecord record = config_.enrollment();
    if (record.state != EnrollmentState::AwaitingAcknowledgment &&
        record.state != EnrollmentState::Active) return;
    char verifier[44] = {};
    if (base64UrlEncode(record.verifier, sizeof(record.verifier),
                        verifier, sizeof(verifier)) != 43) return;
    char body[384] = {};
    snprintf(body, sizeof(body),
             "{\"enrollment_id\":\"%s\",\"verifier\":\"%s\",\"api_token\":\"%s\"}",
             record.enrollmentId, verifier, record.credentials.apiToken);
    char response[kMaxResponseBytes] = {};
    int status = 0;
    if (!postJson("/ack", body, response, sizeof(response), status)) {
        nextAttemptMs_ = millis() + pollIntervalMs_;
        return;
    }
    JsonDocument document;
    if (deserializeJson(document, response) ||
        !document["active"].is<bool>() ||
        !document["active"].as<bool>()) {
        nextAttemptMs_ = millis() + pollIntervalMs_;
        return;
    }
    record.state = EnrollmentState::Active;
    if (!config_.saveEnrollment(record)) {
        logger_.log(Logger::Level::Error, "Enrollment: could not activate credentials");
        nextAttemptMs_ = millis() + pollIntervalMs_;
        return;
    }
    logger_.log(Logger::Level::Info, "Enrollment: active");
}

void EnrollmentClient::update(bool wifiConnected, bool clockSynchronized, uint32_t nowMs) {
    if (!began_ || !wifiConnected || !clockSynchronized ||
        !CA_CERT[0]) return;
    if (config_.enrollment().state == EnrollmentState::Active) return;
    clearExpired();

    EnrollmentRecord record = config_.enrollment();
    if (record.state == EnrollmentState::AwaitingAcknowledgment) {
        if (static_cast<uint32_t>(nowMs - nextAttemptMs_) < UINT32_MAX / 2) return;
        acknowledgeEnrollment();
        return;
    }
    if (static_cast<uint32_t>(nowMs - nextAttemptMs_) < UINT32_MAX / 2 &&
        nextAttemptMs_ != 0) return;
    if (record.state == EnrollmentState::Pending &&
        record.enrollmentId[0] != '\0') pollEnrollment();
    else startEnrollment();
}
