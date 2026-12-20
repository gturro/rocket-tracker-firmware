#pragma once

#include <Arduino.h>

class Logger;

enum class WifiState {
    DISCONNECTED,
    SCANNING,
    CONNECTING,
    CONNECTED,
    PROVISIONING
};

class WifiManager {
public:
    explicit WifiManager(const Logger& logger);
    void begin();
    void update();

    WifiState getState() const;
    bool isConnected() const;
    bool isConfigured() const;
    String getIpAddress() const;
    uint32_t retryCount() const { return attempts_ > 1 ? attempts_ - 1 : 0; }

private:
    void startScan(uint32_t now);
    void finishScan(int16_t result, uint32_t now);
    bool hasCredentials() const;

    const Logger& logger_;
    WifiState state_ = WifiState::DISCONNECTED;
    uint32_t lastAttemptAt_ = 0;
    uint32_t lastScanAt_ = 0;
    uint32_t attempts_ = 0;
    bool begun_ = false;
    bool scanning_ = false;
    bool scanFailed_ = false;
};
