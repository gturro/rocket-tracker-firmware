#include "config/enrollment/EnrollmentClient.h"
#include "config/ConfigManager.h"
#include "utils/Logger.h"
#include <HTTPClient.h>
#include <cassert>
#include <cstring>
#include <string>

namespace {
uint32_t nowMs = 100;
bool failClear = false;
std::string signedMessage;
void sink(Logger::Level, const char*, const char*) {}

void challenge(const char* id) {
    HTTPClient::responses.push_back({201, std::string("{\"protocol\":\"2\",\"challenge_id\":\"") +
        id + "\",\"nonce\":\"AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA\"}"});
}
}

uint32_t millis() { return nowMs; }

bool FactoryIdentity::load() {
    available_ = true;
    std::strcpy(factoryId_, "factory-123");
    return true;
}
bool FactoryIdentity::sign(const uint8_t* message, size_t length, char* proof, size_t capacity) const {
    signedMessage.assign(reinterpret_cast<const char*>(message), length);
    if (capacity < 4) return false;
    std::strcpy(proof, "sig");
    return true;
}

const EnrollmentRecord& ConfigManager::enrollment() const { return enrollment_; }
bool ConfigManager::saveEnrollment(const EnrollmentRecord& record) {
    enrollment_ = record;
    return true;
}
bool ConfigManager::clearEnrollment() {
    if (failClear) return false;
    enrollment_ = EnrollmentRecord{};
    return true;
}
bool validBase64Url(const char* value, size_t length) {
    return value != nullptr && std::strlen(value) == length &&
        std::strspn(value, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_") == length;
}
bool validDeviceId(const char* value) { return value != nullptr && value[0] != '\0'; }
bool validMqttTopic(const char* value) { return value != nullptr && value[0] != '\0'; }

int main() {
    ConfigManager config;
    EnrollmentRecord release;
    release.state = EnrollmentState::ReleasePending;
    std::strcpy(release.enrollmentId, "12345678-1234-1234-1234-123456789abc");
    assert(config.saveEnrollment(release));
    Logger logger(sink);
    WiFiClientSecure network;
    EnrollmentClient client(config, logger);
    client.begin(network);

    client.update(false, true, nowMs);
    client.update(true, false, nowMs);
    assert(HTTPClient::requests.empty());
    challenge("challenge-1");
    HTTPClient::responses.push_back({503, ""});
    client.update(true, true, nowMs);
    assert(config.enrollment().state == EnrollmentState::ReleasePending);
    assert(signedMessage == "release-v1\nfactory-123\n12345678-1234-1234-1234-123456789abc\n"
                            "challenge-1\nAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA");
    assert(HTTPClient::requests[1].url == "https://example.test/api/v1/enrollment/release/ack");
    assert(HTTPClient::requests[1].body.find("\"release_id\":\"12345678-1234-1234-1234-123456789abc\"") != std::string::npos);
    client.update(true, true, nowMs + 4999);
    assert(HTTPClient::requests.size() == 2);

    nowMs += 5000;
    challenge("challenge-2");
    HTTPClient::responses.push_back({200, "{}"});
    client.update(true, true, nowMs);
    assert(config.enrollment().state == EnrollmentState::ReleasePending);

    nowMs += 5000;
    challenge("challenge-3");
    HTTPClient::responses.push_back({204, ""});
    failClear = true;
    client.update(true, true, nowMs);
    assert(config.enrollment().state == EnrollmentState::ReleasePending);
    assert(signedMessage.find("challenge-3") != std::string::npos);

    failClear = false;
    EnrollmentClient restarted(config, logger);
    restarted.begin(network);
    const size_t requestsBeforeReconnect = HTTPClient::requests.size();
    restarted.update(false, true, nowMs);
    assert(HTTPClient::requests.size() == requestsBeforeReconnect);
    assert(config.enrollment().state == EnrollmentState::ReleasePending);
    challenge("challenge-4");
    HTTPClient::responses.push_back({204, ""});
    restarted.update(true, true, nowMs);
    assert(config.enrollment().state == EnrollmentState::None);
    assert(signedMessage.find("challenge-4") != std::string::npos);

    nowMs += 1000;
    challenge("challenge-5");
    HTTPClient::responses.push_back({409, ""});
    restarted.update(true, true, nowMs);
    assert(config.enrollment().state == EnrollmentState::Pending);
    assert(HTTPClient::requests.back().url == "https://example.test/api/v1/enrollment/start");
    const EnrollmentRecord pending = config.enrollment();
    nowMs += 5000;
    challenge("challenge-6");
    HTTPClient::responses.push_back({409, ""});
    restarted.update(true, true, nowMs);
    assert(config.enrollment().state == EnrollmentState::Pending);
    assert(std::memcmp(config.enrollment().verifier, pending.verifier,
                       sizeof(pending.verifier)) == 0);
}
