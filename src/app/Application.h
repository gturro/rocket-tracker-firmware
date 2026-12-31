#pragma once

#include "../connectivity/wifi/WifiManager.h"
#include "../connectivity/mqtt/MqttClient.h"
#include "../connectivity/api/ApiClient.h"
#include "../config/ConfigManager.h"
#include "../hardware/display/DisplayManager.h"
#include "../domain/launch/LaunchSync.h"
#include "../services/Diagnostics.h"
#include "../services/Heartbeat.h"
#include "../services/OtaUpdater.h"
#include "../utils/Logger.h"
#include "../config/enrollment/EnrollmentClient.h"
#include "StartupGate.h"

#include <U8g2lib.h>
#include <WiFiClientSecure.h>

class Application {
public:
    Application();
    void begin();
    void update();

private:
    void startClockSync(bool wifiConnected);
    void applyTimezone();
    void updateBrightness(bool synchronized);
    void beginApi();
    void beginMqtt();
    void updateServices(std::uint32_t nowMs, bool wifiConnected, bool synchronized);
    void updateMqttProbe(std::uint32_t nowMs, bool wifiConnected, bool synchronized);
    void updateCycleState(bool wifiConnected);
    void updateView(std::uint32_t nowMs, bool wifiConnected, bool synchronized);
    void updateDiagnosticsView(bool wifiConnected, bool synchronized);
    void updateLaunchView(std::uint32_t nowMs, bool synchronized);
    void handleDeviceConfig(const ApiClient::Result& result, const char* body);
    bool activeCredentials() const;

    const char* wifiStatus(bool wifiConnected) const;
    const char* mqttStatus(bool wifiConnected) const;
    const char* apiStatus(bool wifiConnected) const;
    void diagnosticMessage(char* output, std::size_t capacity,
                           bool wifiConnected, bool synchronized) const;

    ConfigManager configManager_;
    Diagnostics diagnostics_;
    Logger logger_;
    EnrollmentClient enrollmentClient_;
    U8G2_SH1106_128X64_NONAME_F_HW_I2C display_;
    DisplayManager displayManager_;
    WifiManager wifiManager_;
    MqttClient mqttClient_;
    DisplayViewModel view_;
    WiFiClientSecure httpsClient_;
    ApiClient apiClient_;
    Heartbeat heartbeat_;
    OtaUpdater otaUpdater_;
    LaunchSync launchSync_;
    StartupGate startup_;

    bool started_ = false;
    bool ntpStarted_ = false;
    bool timezoneReady_ = false;
    std::uint32_t timezoneRevision_ = 0;
    bool apiBeginAttempted_ = false;
    bool mqttBeginAttempted_ = false;
    bool mqttReady_ = false;
    bool apiReady_ = false;
    bool cycleBlocked_ = false;
    bool releaseRestartPending_ = false;
    int displayedHttpStatus_ = 0;
    int displayedBrightness_ = -1;
};
