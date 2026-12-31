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
    if (config_.enrollment().state == EnrollmentState::StorageError) {
        logger_.log(Logger::Level::Error, "Enrollment: credential storage invalid or unavailable");
    }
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
    const size_t baseLength = strlen(ENROLLMENT_BASE_URL);
    if (baseLength > 160) {
        logger_.log(Logger::Level::Error, "Enrollment: base URL is too long");
        return false;
    }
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
    if (httpStatus == 204) {
        if (responseCapacity > 0) response[0] = '\0';
        http.end();
        return true;
    }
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

bool EnrollmentClient::requestChallenge(char* challengeId, size_t challengeCapacity,
                                        char* nonce, size_t nonceCapacity,
                                        char* response, size_t responseCapacity) {
    JsonDocument request;
    request["factory_id"] = identity_.factoryId();
    char body[384] = {};
    if (measureJson(request) >= sizeof(body) ||
        serializeJson(request, body, sizeof(body)) == 0) {
        logger_.log(Logger::Level::Error, "Enrollment: could not encode challenge request");
        return false;
    }
    int status = 0;
    if (!postJson("/challenge", body, response, responseCapacity, status)) {
        logger_.logf(Logger::Level::Warning, "Enrollment",
                     "Challenge request failed (HTTP %d)", status);
        return false;
    }
    JsonDocument document;
    if (deserializeJson(document, response) ||
        !document["challenge_id"].is<const char*>() ||
        !document["nonce"].is<const char*>() ||
        strcmp(document["protocol"] | "", "2") != 0) {
        logger_.log(Logger::Level::Warning, "Enrollment: invalid challenge response");
        return false;
    }
    const JsonString id = document["challenge_id"].as<JsonString>();
    const JsonString challengeNonce = document["nonce"].as<JsonString>();
    if (id.size() == 0 || id.size() >= challengeCapacity ||
        strlen(id.c_str()) != id.size() ||
        challengeNonce.size() >= nonceCapacity ||
        strlen(challengeNonce.c_str()) != challengeNonce.size() ||
        !validBase64Url(challengeNonce.c_str(), 43)) {
        logger_.log(Logger::Level::Warning, "Enrollment: invalid challenge values");
        return false;
    }
    memcpy(challengeId, id.c_str(), id.size() + 1);
    memcpy(nonce, challengeNonce.c_str(), challengeNonce.size() + 1);
    return true;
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
    nextAttemptMs_ = millis() + 5000;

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

    char verifier[48] = {};
    if (base64UrlEncode(record.verifier, sizeof(record.verifier),
                        verifier, sizeof(verifier)) != 43) return;

    char challengeId[129] = {};
    char nonce[44] = {};
    char response[kMaxResponseBytes] = {};
    if (!requestChallenge(challengeId, sizeof(challengeId), nonce, sizeof(nonce),
                          response, sizeof(response))) return;
    int status = 0;
    char canonical[512] = {};
    const int canonicalLength = snprintf(canonical, sizeof(canonical),
             "enrollment-v2\n%s\n%s\n%s\nenroll\n2\n%s",
             identity_.factoryId(), challengeId, nonce, verifier);
    if (canonicalLength < 0 || canonicalLength >= static_cast<int>(sizeof(canonical))) {
        logger_.log(Logger::Level::Error, "Enrollment: challenge proof is too long");
        return;
    }
    char proof[512] = {};
    if (!identity_.sign(reinterpret_cast<const uint8_t*>(canonical),
                        strlen(canonical), proof, sizeof(proof))) {
        logger_.log(Logger::Level::Error, "Enrollment: factory proof unavailable");
        return;
    }

    JsonDocument startRequest;
    startRequest["factory_id"] = identity_.factoryId();
    startRequest["challenge_id"] = challengeId;
    startRequest["nonce"] = nonce;
    startRequest["verifier"] = verifier;
    startRequest["action"] = "enroll";
    startRequest["protocol"] = "2";
    startRequest["signature"] = proof;
    char startBody[1100] = {};
    if (measureJson(startRequest) >= sizeof(startBody) ||
        serializeJson(startRequest, startBody, sizeof(startBody)) == 0) {
        logger_.log(Logger::Level::Error, "Enrollment: could not encode start request");
        return;
    }
    response[0] = '\0';
    if (!postJson("/start", startBody, response, sizeof(response), status)) {
        logger_.logf(Logger::Level::Warning, "Enrollment",
                     "Start request failed (HTTP %d)", status);
        if (status == 410 && !config_.clearEnrollment()) {
            logger_.log(Logger::Level::Error, "Enrollment: could not clear expired session");
        }
        nextAttemptMs_ = millis() + 5000;
        return;
    }

    JsonDocument start;
    if (deserializeJson(start, response) ||
        !start["enrollment_id"].is<const char*>() ||
        !start["code"].is<const char*>() ||
        !start["expires_in_seconds"].is<uint32_t>() ||
        !start["poll_interval_seconds"].is<uint32_t>()) {
        logger_.log(Logger::Level::Warning, "Enrollment: invalid start response");
        return;
    }
    const char* id = start["enrollment_id"];
    const char* code = start["code"];
    if (id[0] == '\0' || strnlen(id, 129) >= 129 || strnlen(code, 17) >= 17 ||
        strnlen(code, 17) == 0) {
        logger_.log(Logger::Level::Warning, "Enrollment: invalid start values");
        return;
    }

    const uint32_t lifetime = start["expires_in_seconds"].as<uint32_t>();
    if (lifetime == 0 || lifetime > 900) {
        logger_.log(Logger::Level::Warning, "Enrollment: invalid session lifetime");
        return;
    }
    record = config_.enrollment();
    snprintf(record.enrollmentId, sizeof(record.enrollmentId), "%s", id);
    snprintf(record.code, sizeof(record.code), "%s", code);
    record.expiresAt = static_cast<uint32_t>(time(nullptr)) + lifetime;
    if (!config_.saveEnrollment(record)) {
        logger_.log(Logger::Level::Error, "Enrollment: could not persist session");
        return;
    }
    const uint32_t pollSeconds = start["poll_interval_seconds"].as<uint32_t>();
    pollIntervalMs_ = pollSeconds > 60 ? 60000 : pollSeconds * 1000;
    if (pollIntervalMs_ < 5000) pollIntervalMs_ = 5000;
    if (pollIntervalMs_ > 60000) pollIntervalMs_ = 60000;
    nextAttemptMs_ = millis() + pollIntervalMs_;
}

void EnrollmentClient::acknowledgeRelease() {
    nextAttemptMs_ = millis() + 5000;
    if (!identity_.isAvailable()) return;
    const EnrollmentRecord& record = config_.enrollment();
    char challengeId[129] = {};
    char nonce[44] = {};
    char response[kMaxResponseBytes] = {};
    if (!requestChallenge(challengeId, sizeof(challengeId), nonce, sizeof(nonce),
                          response, sizeof(response))) return;

    char canonical[512] = {};
    const int length = snprintf(canonical, sizeof(canonical), "release-v1\n%s\n%s\n%s\n%s",
                                identity_.factoryId(), record.enrollmentId, challengeId, nonce);
    if (length < 0 || length >= static_cast<int>(sizeof(canonical))) {
        logger_.log(Logger::Level::Error, "Enrollment: release proof is too long");
        return;
    }
    char proof[128] = {};
    if (!identity_.sign(reinterpret_cast<const uint8_t*>(canonical),
                        static_cast<size_t>(length), proof, sizeof(proof))) {
        logger_.log(Logger::Level::Error, "Enrollment: release proof unavailable");
        return;
    }
    JsonDocument request;
    request["factory_id"] = identity_.factoryId();
    request["release_id"] = record.enrollmentId;
    request["challenge_id"] = challengeId;
    request["nonce"] = nonce;
    request["signature"] = proof;
    char body[1100] = {};
    if (measureJson(request) >= sizeof(body) ||
        serializeJson(request, body, sizeof(body)) == 0) {
        logger_.log(Logger::Level::Error, "Enrollment: could not encode release acknowledgment");
        return;
    }
    int status = 0;
    if (!postJson("/release/ack", body, response, sizeof(response), status) || status != 204) {
        logger_.logf(Logger::Level::Warning, "Enrollment",
                     "Release acknowledgment failed (HTTP %d)", status);
        return;
    }
    if (!config_.clearEnrollment()) {
        logger_.log(Logger::Level::Error, "Enrollment: could not clear completed release");
        return;
    }
    logger_.log(Logger::Level::Info, "Enrollment: release acknowledged");
    nextAttemptMs_ = millis() + 1000;
}

void EnrollmentClient::pollEnrollment() {
    nextAttemptMs_ = millis() + pollIntervalMs_;
    EnrollmentRecord record = config_.enrollment();
    if (record.enrollmentId[0] == '\0') return;
    char verifier[48] = {};
    if (base64UrlEncode(record.verifier, sizeof(record.verifier),
                        verifier, sizeof(verifier)) != 43) return;

    JsonDocument request;
    request["enrollment_id"] = record.enrollmentId;
    request["verifier"] = verifier;
    char body[384] = {};
    if (measureJson(request) >= sizeof(body) ||
        serializeJson(request, body, sizeof(body)) == 0) {
        logger_.log(Logger::Level::Error, "Enrollment: could not encode poll request");
        return;
    }
    char response[kMaxResponseBytes] = {};
    int status = 0;
    if (!postJson("/poll", body, response, sizeof(response), status)) {
        if (status == 410) {
            if (config_.clearEnrollment()) {
                nextAttemptMs_ = millis() + 1000;
                return;
            }
            logger_.log(Logger::Level::Error, "Enrollment: could not clear expired session");
        }
        nextAttemptMs_ = millis() + pollIntervalMs_;
        return;
    }

    JsonDocument document;
    if (deserializeJson(document, response)) {
        logger_.log(Logger::Level::Warning, "Enrollment: invalid poll response");
        nextAttemptMs_ = millis() + pollIntervalMs_;
        return;
    }
    const char* enrollmentStatus = document["state"] | "";
    if (strcmp(enrollmentStatus, "expired") == 0 ||
        strcmp(enrollmentStatus, "revoked") == 0) {
        if (!config_.clearEnrollment()) {
            logger_.log(Logger::Level::Error, "Enrollment: could not clear expired session");
        }
        nextAttemptMs_ = millis() + 1000;
        return;
    }
    if (strcmp(enrollmentStatus, "credentials_pending") != 0) {
        nextAttemptMs_ = millis() + pollIntervalMs_;
        return;
    }

    JsonObjectConst api = document["api"];
    JsonObjectConst mqtt = document["mqtt"];
    if (api.isNull() || mqtt.isNull()) {
        nextAttemptMs_ = millis() + pollIntervalMs_;
        return;
    }
    const char* deviceId = document["device_id"] | "";
    const char* apiToken = api["token"] | "";
    const char* mqttUser = mqtt["username"] | "";
    const char* mqttPassword = mqtt["password"] | "";
    const char* mqttTopic = mqtt["subscribe_topic"] | "";

    ActiveCredentials active = {};
    if (mqttTopic == nullptr ||
        strnlen(deviceId, sizeof(active.deviceId)) >= sizeof(active.deviceId) ||
        strnlen(apiToken, sizeof(active.apiToken)) >= sizeof(active.apiToken) ||
        strnlen(mqttUser, sizeof(active.mqttUsername)) >= sizeof(active.mqttUsername) ||
        strnlen(mqttPassword, sizeof(active.mqttPassword)) >= sizeof(active.mqttPassword) ||
        strlen(mqttTopic) >= sizeof(active.mqttSubscribeTopic)) {
        logger_.log(Logger::Level::Error, "Enrollment: oversized credential response");
        nextAttemptMs_ = millis() + pollIntervalMs_;
        return;
    }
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
    nextAttemptMs_ = millis() + pollIntervalMs_;
    EnrollmentRecord record = config_.enrollment();
    if (record.state != EnrollmentState::AwaitingAcknowledgment &&
        record.state != EnrollmentState::Active) return;
    char verifier[48] = {};
    if (base64UrlEncode(record.verifier, sizeof(record.verifier),
                        verifier, sizeof(verifier)) != 43) return;
    JsonDocument request;
    request["enrollment_id"] = record.enrollmentId;
    request["verifier"] = verifier;
    request["api"]["token"] = record.credentials.apiToken;
    char body[512] = {};
    if (measureJson(request) >= sizeof(body) ||
        serializeJson(request, body, sizeof(body)) == 0) {
        logger_.log(Logger::Level::Error, "Enrollment: could not encode acknowledgment");
        return;
    }
    char response[kMaxResponseBytes] = {};
    int status = 0;
    if (!postJson("/ack", body, response, sizeof(response), status)) {
        if (status == 410) {
            if (!config_.clearEnrollment()) {
                logger_.log(Logger::Level::Error, "Enrollment: could not clear expired session");
            }
        }
        nextAttemptMs_ = millis() + pollIntervalMs_;
        return;
    }
    JsonDocument document;
    if (deserializeJson(document, response) ||
        strcmp(document["state"] | "", "active") != 0) {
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
    if (config_.enrollment().state == EnrollmentState::Active ||
        config_.enrollment().state == EnrollmentState::StorageError) return;
    clearExpired();

    EnrollmentRecord record = config_.enrollment();
    if (record.state == EnrollmentState::ReleasePending) {
        if (nextAttemptMs_ != 0 && static_cast<int32_t>(nowMs - nextAttemptMs_) < 0) return;
        acknowledgeRelease();
        return;
    }
    if (record.state == EnrollmentState::AwaitingAcknowledgment) {
        if (nextAttemptMs_ != 0 && static_cast<int32_t>(nowMs - nextAttemptMs_) < 0) return;
        acknowledgeEnrollment();
        return;
    }
    if (nextAttemptMs_ != 0 && static_cast<int32_t>(nowMs - nextAttemptMs_) < 0) return;
    if (record.state == EnrollmentState::Pending &&
        record.enrollmentId[0] != '\0') pollEnrollment();
    else startEnrollment();
}
