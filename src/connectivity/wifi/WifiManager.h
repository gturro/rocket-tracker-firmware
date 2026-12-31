#pragma once

#include <Arduino.h>
#include <DNSServer.h>
#include <WebServer.h>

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
    bool requestNetworkChange(const String& ssid, const String& password);
    String getIpAddress() const;
    bool isProvisioning() const { return portalActive_; }
    const String& portalName() const { return portalName_; }
    String portalIpAddress() const;
    static const char* portalPassword() { return "setup1234"; }
    uint32_t retryCount() const { return attempts_ > 1 ? attempts_ - 1 : 0; }

private:
    enum class Attempt { None, Saved, Submitted, Remote };
    enum class PortalResult { Waiting, Connecting, Failed, StorageError, Connected };

    void loadCredentials();
    bool saveCredentials(const String& ssid, const String& password);
    void startAttempt(Attempt attempt, uint32_t now);
    void finishAttempt(uint32_t now);
    void startPortal(uint32_t now);
    void stopPortal();
    void startScan();
    void updateScan();
    void handleRoot();
    void handleSubmit();
    void handleStatus();

    const Logger& logger_;
    WebServer server_{80};
    DNSServer dns_;
    WifiState state_ = WifiState::DISCONNECTED;
    Attempt attempt_ = Attempt::None;
    PortalResult portalResult_ = PortalResult::Waiting;
    String savedSsid_;
    String savedPassword_;
    String submittedSsid_;
    String submittedPassword_;
    String portalName_;
    String networksHtml_;
    uint32_t lastAttemptAt_ = 0;
    uint32_t lastSavedRetryAt_ = 0;
    uint32_t lastPortalAttemptAt_ = 0;
    uint32_t connectedAt_ = 0;
    uint32_t attempts_ = 0;
    bool begun_ = false;
    bool portalActive_ = false;
    bool portalAttempted_ = false;
    bool scanning_ = false;
    bool submittedPending_ = false;
    bool remotePending_ = false;
    bool storageError_ = false;
};
