#pragma once

#include <cstdint>

class ApiClient;
class Logger;

class Heartbeat {
public:
    Heartbeat(const Logger& logger, const char* deviceId)
        : logger_(logger), deviceId_(deviceId) {}
    void setDeviceId(const char* deviceId) { deviceId_ = deviceId; }
    void requestConfigFetch() { configFetchPending_ = true; }

    void update(ApiClient& apiClient, std::uint32_t nowMs, bool wifiConnected);

private:
    const Logger& logger_;
    const char* deviceId_;
    std::uint32_t lastRequestMs_ = 0;
    std::uint32_t lastFailureMs_ = 0;
    std::uint32_t consecutiveFailures_ = 0;
    bool checkedConfig_ = false;
    bool configured_ = false;
    bool requested_ = false;
    bool retryPending_ = false;
    bool configFetchPending_ = false;
};
