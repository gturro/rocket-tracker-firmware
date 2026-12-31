#include "config/enrollment/EnrollmentStore.h"
#include <Preferences.h>
#include <cassert>
#include <cstring>

int main() {
    EnrollmentRecord pending;
    pending.state = EnrollmentState::Pending;
    for (size_t i = 0; i < sizeof(pending.verifier); ++i) {
        pending.verifier[i] = static_cast<uint8_t>(i + 1);
    }
    assert(saveEnrollmentRecord(pending));
    EnrollmentRecord loaded;
    assert(loadEnrollmentRecord(loaded));
    assert(loaded.state == EnrollmentState::Pending);
    assert(loaded.enrollmentId[0] == '\0');
    assert(std::memcmp(loaded.verifier, pending.verifier, sizeof(pending.verifier)) == 0);

    std::strcpy(loaded.enrollmentId, "enrollment-id");
    std::strcpy(loaded.code, "ABC-234");
    loaded.expiresAt = 123456;
    assert(saveEnrollmentRecord(loaded));
    assert(loadEnrollmentRecord(pending));
    assert(std::strcmp(pending.enrollmentId, "enrollment-id") == 0);
    assert(std::strcmp(pending.code, "ABC-234") == 0);
    assert(pending.expiresAt == 123456);

    pending.state = EnrollmentState::AwaitingAcknowledgment;
    std::strcpy(pending.credentials.deviceId, "device-id");
    std::memset(pending.credentials.apiToken, 'A', 43);
    pending.credentials.apiToken[43] = '\0';
    std::strcpy(pending.credentials.mqttUsername, "device-user");
    std::strcpy(pending.credentials.mqttPassword, "device-password");
    std::strcpy(pending.credentials.mqttSubscribeTopic, "launches");
    assert(saveEnrollmentRecord(pending));
    assert(loadEnrollmentRecord(loaded));
    assert(loaded.state == EnrollmentState::AwaitingAcknowledgment);
    assert(std::strcmp(loaded.credentials.apiToken, pending.credentials.apiToken) == 0);
    assert(std::strcmp(loaded.credentials.mqttSubscribeTopic, "launches") == 0);
    loaded.state = EnrollmentState::Active;
    assert(saveEnrollmentRecord(loaded));
    assert(loadEnrollmentRecord(pending));
    assert(pending.state == EnrollmentState::Active);

    EnrollmentRecord release;
    release.state = EnrollmentState::ReleasePending;
    std::strcpy(release.enrollmentId, "12345678-1234-1234-1234-123456789abc");
    Preferences::failWrite = true;
    assert(!saveEnrollmentRecord(release));
    Preferences::failWrite = false;
    assert(loadEnrollmentRecord(loaded));
    assert(loaded.state == EnrollmentState::Active);
    assert(std::strcmp(loaded.credentials.apiToken, pending.credentials.apiToken) == 0);

    assert(saveEnrollmentRecord(release));
    assert(loadEnrollmentRecord(loaded));
    assert(loaded.state == EnrollmentState::ReleasePending);
    assert(std::strcmp(loaded.enrollmentId, release.enrollmentId) == 0);
    assert(loaded.credentials.apiToken[0] == '\0');
    assert(loaded.credentials.mqttPassword[0] == '\0');
    for (const auto byte : loaded.verifier) assert(byte == 0);
    assert(!validReleaseId("12345678-1234-1234-1234-123456789ab"));
    assert(!validReleaseId("12345678-1234-1234-1234-123456789abG"));
    loaded.credentials.apiToken[0] = 'x';
    assert(!saveEnrollmentRecord(loaded));
    assert(loadEnrollmentRecord(loaded));
    assert(loaded.credentials.apiToken[0] == '\0');

    Preferences::record[5] ^= 1;
    assert(!loadEnrollmentRecord(loaded));
    assert(loaded.state == EnrollmentState::StorageError);
    assert(clearEnrollmentRecord());
    assert(!loadEnrollmentRecord(loaded));
    assert(loaded.state == EnrollmentState::None);
    Preferences::failOpen = true;
    assert(!loadEnrollmentRecord(loaded));
    assert(loaded.state == EnrollmentState::StorageError);
    Preferences::failOpen = false;
}
