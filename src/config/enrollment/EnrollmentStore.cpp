#include "EnrollmentStore.h"

#include <Preferences.h>
#include <cstring>

namespace {
constexpr char kNamespace[] = "enrollment";
constexpr char kRecordKey[] = "record";
constexpr uint8_t kMagic = 0xE1;
constexpr uint8_t kVersion = 1;
constexpr size_t kRecordSize =
    2 + 1 + sizeof(EnrollmentRecord::verifier) + sizeof(EnrollmentRecord::enrollmentId) +
    sizeof(EnrollmentRecord::code) + 4 + sizeof(ActiveCredentials) + 2;

uint8_t checksum(const uint8_t* record, size_t length) {
    uint8_t result = 0xA5;
    for (size_t i = 0; i < length - 1; ++i) result ^= record[i];
    return result;
}

namespace {
void encodeString(uint8_t* output, size_t& offset, const char* value, size_t capacity) {
    const size_t length = strnlen(value, capacity);
    std::memcpy(output + offset, value, length);
    output[offset + length] = '\0';
    offset += capacity;
}

void decodeString(const uint8_t* input, size_t& offset, char* value, size_t capacity) {
    std::memcpy(value, input + offset, capacity);
    value[capacity - 1] = '\0';
    offset += capacity;
}

bool encode(const EnrollmentRecord& record, uint8_t* output) {
    if (record.state == EnrollmentState::None) return false;
    if (record.state != EnrollmentState::Pending &&
        (!validDeviceId(record.credentials.deviceId) ||
         !validBase64Url(record.credentials.apiToken, 43) ||
         record.credentials.mqttUsername[0] == '\0' ||
         strnlen(record.credentials.mqttUsername, 65) > 64 ||
         record.credentials.mqttPassword[0] == '\0' ||
         strnlen(record.credentials.mqttPassword, 65) > 64 ||
         !validMqttTopic(record.credentials.mqttSubscribeTopic))) {
        return false;
    }
    if (strnlen(record.enrollmentId, sizeof(record.enrollmentId)) >= sizeof(record.enrollmentId) ||
        (record.state != EnrollmentState::Pending && record.enrollmentId[0] == '\0')) {
        return false;
    }

    size_t offset = 0;
    output[offset++] = kMagic;
    output[offset++] = kVersion;
    output[offset++] = static_cast<uint8_t>(record.state);
    std::memcpy(output + offset, record.verifier, sizeof(record.verifier));
    offset += sizeof(record.verifier);
    encodeString(output, offset, record.enrollmentId, sizeof(record.enrollmentId));
    encodeString(output, offset, record.code, sizeof(record.code));
    std::memcpy(output + offset, &record.expiresAt, sizeof(record.expiresAt));
    offset += sizeof(record.expiresAt);
    encodeString(output, offset, record.credentials.deviceId, sizeof(record.credentials.deviceId));
    encodeString(output, offset, record.credentials.apiToken, sizeof(record.credentials.apiToken));
    encodeString(output, offset, record.credentials.mqttUsername, sizeof(record.credentials.mqttUsername));
    encodeString(output, offset, record.credentials.mqttPassword, sizeof(record.credentials.mqttPassword));
    encodeString(output, offset, record.credentials.mqttSubscribeTopic, sizeof(record.credentials.mqttSubscribeTopic));
    ++offset;  // Reserved byte in the version 1 record.
    output[kRecordSize - 1] = checksum(output, kRecordSize);
    return offset == kRecordSize - 1;
}

bool decode(const uint8_t* input, EnrollmentRecord& record) {
    record = EnrollmentRecord{};
    if (input[0] != kMagic || input[1] != kVersion ||
        input[kRecordSize - 1] != checksum(input, kRecordSize)) return false;
    const EnrollmentState state = static_cast<EnrollmentState>(input[2]);
    if (state != EnrollmentState::Pending &&
        state != EnrollmentState::AwaitingAcknowledgment &&
        state != EnrollmentState::Active) return false;

    size_t offset = 3;
    std::memcpy(record.verifier, input + offset, sizeof(record.verifier));
    offset += sizeof(record.verifier);
    decodeString(input, offset, record.enrollmentId, sizeof(record.enrollmentId));
    decodeString(input, offset, record.code, sizeof(record.code));
    std::memcpy(&record.expiresAt, input + offset, sizeof(record.expiresAt));
    offset += sizeof(record.expiresAt);
    decodeString(input, offset, record.credentials.deviceId, sizeof(record.credentials.deviceId));
    decodeString(input, offset, record.credentials.apiToken, sizeof(record.credentials.apiToken));
    decodeString(input, offset, record.credentials.mqttUsername, sizeof(record.credentials.mqttUsername));
    decodeString(input, offset, record.credentials.mqttPassword, sizeof(record.credentials.mqttPassword));
    decodeString(input, offset, record.credentials.mqttSubscribeTopic, sizeof(record.credentials.mqttSubscribeTopic));
    ++offset;
    record.state = state;

    if (offset != kRecordSize - 1) return false;
    if (record.state == EnrollmentState::Pending) return true;
    return validDeviceId(record.credentials.deviceId) &&
           validBase64Url(record.credentials.apiToken, 43) &&
           record.credentials.mqttUsername[0] != '\0' &&
           strnlen(record.credentials.mqttUsername, 65) <= 64 &&
           record.credentials.mqttPassword[0] != '\0' &&
           strnlen(record.credentials.mqttPassword, 65) <= 64 &&
           validMqttTopic(record.credentials.mqttSubscribeTopic);
}
}

bool validFixedString(const char* value, size_t maximumLength) {
    if (value == nullptr || value[0] == '\0') return false;
    const size_t length = strnlen(value, maximumLength + 1);
    return length > 0 && length <= maximumLength;
}
}

bool validBase64Url(const char* value, size_t exactLength) {
    if (value == nullptr || strnlen(value, exactLength + 1) != exactLength) return false;
    for (size_t i = 0; i < exactLength; ++i) {
        const char c = value[i];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
              (c >= '0' && c <= '9') || c == '-' || c == '_')) return false;
    }
    return true;
}

bool validDeviceId(const char* value) {
    return validFixedString(value, 96);
}

bool validMqttTopic(const char* topic) {
    if (!validFixedString(topic, 128)) return false;
    for (const char* p = topic; *p != '\0'; ++p) {
        if (*p == '#' || *p == '+' || static_cast<unsigned char>(*p) < 32) return false;
    }
    return true;
}

bool loadEnrollmentRecord(EnrollmentRecord& record) {
    record = EnrollmentRecord{};
    Preferences preferences;
    if (!preferences.begin(kNamespace, false) ||
        !preferences.isKey(kRecordKey) ||
        preferences.getBytesLength(kRecordKey) != kRecordSize) {
        preferences.end();
        return false;
    }
    uint8_t data[kRecordSize] = {};
    const bool read = preferences.getBytes(kRecordKey, data, sizeof(data)) == sizeof(data);
    preferences.end();
    return read && decode(data, record);
}

bool saveEnrollmentRecord(const EnrollmentRecord& record) {
    uint8_t data[kRecordSize] = {};
    if (!encode(record, data)) return false;
    Preferences preferences;
    if (!preferences.begin(kNamespace, false)) return false;
    const bool saved = preferences.putBytes(kRecordKey, data, sizeof(data)) == sizeof(data);
    preferences.end();
    return saved;
}

bool clearEnrollmentRecord() {
    Preferences preferences;
    if (!preferences.begin(kNamespace, false)) return false;
    const bool erased = preferences.remove(kRecordKey);
    preferences.end();
    return erased;
}
