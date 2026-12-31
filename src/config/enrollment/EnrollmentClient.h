#pragma once

#include <stdint.h>
#include <stddef.h>
#include <WiFiClientSecure.h>

#include "FactoryIdentity.h"

class ConfigManager;
class Logger;

class EnrollmentClient {
public:
    EnrollmentClient(ConfigManager& config, Logger& logger);
    void begin(WiFiClientSecure& networkClient);
    void update(bool wifiConnected, bool clockSynchronized, uint32_t nowMs);

private:
    bool postJson(const char* path, const char* body,
                  char* response, size_t responseCapacity,
                  int& httpStatus);
    bool requestChallenge(char* challengeId, size_t challengeCapacity,
                          char* nonce, size_t nonceCapacity,
                          char* response, size_t responseCapacity);
    void startEnrollment();
    void pollEnrollment();
    void acknowledgeEnrollment();
    void acknowledgeRelease();
    void clearExpired();

    ConfigManager& config_;
    Logger& logger_;
    WiFiClientSecure* networkClient_ = nullptr;
    FactoryIdentity identity_;
    uint32_t nextAttemptMs_ = 0;
    uint32_t pollIntervalMs_ = 5000;
    uint32_t attemptedSessionExpiresMs_ = 0;
    bool began_ = false;
};
