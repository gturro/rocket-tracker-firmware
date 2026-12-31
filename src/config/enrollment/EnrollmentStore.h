#pragma once

#include <stddef.h>
#include <stdint.h>

struct ActiveCredentials {
    char deviceId[97] = {};
    char apiToken[44] = {};
    char mqttUsername[65] = {};
    char mqttPassword[65] = {};
    char mqttSubscribeTopic[129] = {};
};

enum class EnrollmentState : uint8_t {
    None = 0,
    Pending = 1,
    AwaitingAcknowledgment = 2,
    Active = 3,
    ReleasePending = 4,
    StorageError = 255
};

struct EnrollmentRecord {
    EnrollmentState state = EnrollmentState::None;
    uint8_t verifier[32] = {};
    char enrollmentId[129] = {};
    char code[17] = {};
    uint32_t expiresAt = 0;
    ActiveCredentials credentials;
};

bool validBase64Url(const char* value, size_t exactLength);
bool validDeviceId(const char* value);
bool validMqttTopic(const char* topic);
bool validReleaseId(const char* value);
bool loadEnrollmentRecord(EnrollmentRecord& record);
bool saveEnrollmentRecord(const EnrollmentRecord& record);
bool clearEnrollmentRecord();
