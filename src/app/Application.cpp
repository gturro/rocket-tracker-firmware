#include "Application.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <WiFi.h>
#include <Wire.h>
#include <esp_sntp.h>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <sys/time.h>

#include "../utils/EspLogSink.h"
#include "config.h"
#include "cert.h"

namespace {
    constexpr int kOledSdaPin = 6;
    constexpr int kOledSclPin = 9;
    std::atomic<bool> clockSynchronized{false};
    void onClockSynchronized(struct timeval*) { clockSynchronized.store(true); }

    void setText(DisplayText& text, const char* value) {
        if (std::strncmp(text.value, value, sizeof(text.value) - 1) != 0) {
            std::snprintf(text.value, sizeof(text.value), "%s", value);
        }
    }

    bool copyJsonString(JsonVariantConst value, char* destination, size_t capacity) {
        if (!value.is<const char*>()) return false;
        const JsonString text = value.as<JsonString>();
        if (text.isNull() || text.size() >= capacity ||
            std::strlen(text.c_str()) != text.size()) return false;
        std::memcpy(destination, text.c_str(), text.size() + 1);
        return true;
    }

    bool parseMinute(JsonVariantConst value, uint16_t& minutes) {
        char text[6] = {};
        if (!copyJsonString(value, text, sizeof(text)) || std::strlen(text) != 5 ||
            text[2] != ':' || text[0] < '0' || text[0] > '9' ||
            text[1] < '0' || text[1] > '9' || text[3] < '0' || text[3] > '9' ||
            text[4] < '0' || text[4] > '9') return false;
        const int hour = (text[0] - '0') * 10 + text[1] - '0';
        const int minute = (text[3] - '0') * 10 + text[4] - '0';
        if (hour > 23 || minute > 59) return false;
        minutes = static_cast<uint16_t>(hour * 60 + minute);
        return true;
    }
}

Application::Application()
    : logger_(espLogSink),
      enrollmentClient_(configManager_, logger_),
      display_(U8G2_R0, U8X8_PIN_NONE),
      displayManager_(display_, 250),
      wifiManager_(logger_),
      mqttClient_(logger_),
      heartbeat_(logger_, ""),
      otaUpdater_(logger_),
      launchSync_(logger_) {}

void Application::begin() {
    if (started_) {
        return;
    }
    if (!beginEspLogQueue()) {
        Serial.println("Log queue initialization failed; application not started");
        return;
    }
    logger_.log(Logger::Level::Info, "TEST OTA 2");

    diagnostics_.begin();
    const ConfigManager::LoadResult result = configManager_.begin();
    if (result == ConfigManager::LoadResult::StorageError) {
        diagnostics_.recordError();
        logger_.log(Logger::Level::Error, "Configuration storage unavailable; using defaults");
    } else if (result == ConfigManager::LoadResult::Invalid) {
        diagnostics_.recordError();
        logger_.log(Logger::Level::Warning, "Configuration invalid; using defaults");
    }
    applyTimezone();

    if (!Wire.begin(kOledSdaPin, kOledSclPin)) {
        diagnostics_.recordError();
        logger_.log(Logger::Level::Error, "OLED I2C initialization failed");
    } else if (!displayManager_.begin()) {
        diagnostics_.recordError();
        logger_.log(Logger::Level::Error, "OLED initialization failed");
    } else {
        updateBrightness(false);
    }

    view_ = DisplayViewModel{
        .page = DisplayPage::Diagnostics,
        .initializing = true,
        .diagnosticPageText = {
            .title = "ROCKET TRACKER",
            .mode = "BOOT",
            .wifiTitle = "WIFI",
            .mqttTitle = "MQTT",
            .apiTitle = "API",
            .clockTitle = "CLOCK",
            .wifiValue = "WAIT",
            .mqttValue = "WAIT",
            .apiValue = "WAIT",
            .clockValue = "WAIT",
            .diagnosticValue = "WIFI connecting",
            .diagnosticActionValue = ""
        },
    };

    wifiManager_.begin();
    enrollmentClient_.begin(httpsClient_);
    if (NTP_SERVER[0] == '\0') {
        logger_.log(Logger::Level::Error, "Configure NTP_SERVER");
    }

    started_ = true;
    logger_.log(Logger::Level::Info, "Application started");
}

void Application::beginApi() {
    apiBeginAttempted_ = true;
    if (!activeCredentials()) return;
    const ActiveCredentials& credentials = configManager_.enrollment().credentials;
    heartbeat_.setDeviceId(credentials.deviceId);
    char url[192] = {};
    const size_t baseUrlLength = std::strlen(API_BASE_URL);
    const char* separator =
        baseUrlLength > 0 && API_BASE_URL[baseUrlLength - 1] != '/' ? "/" : "";
    const int urlLength =
        std::snprintf(url, sizeof(url), "%s%s%s", API_BASE_URL, separator, API_VERSION);
    if (urlLength < 0 || urlLength >= static_cast<int>(sizeof(url))) {
        logger_.log(Logger::Level::Error, "Configure a shorter API_BASE_URL");
    } else if (std::strncmp(url, "https://", 8) == 0) {
        if (CA_CERT[0] != '\0') {
            httpsClient_.setCACert(CA_CERT);
            apiReady_ = apiClient_.begin(httpsClient_, url, credentials.apiToken);
        } else {
            logger_.log(Logger::Level::Error, "HTTPS requires CA_CERT");
        }
    } else {
        logger_.log(Logger::Level::Error, "Configure API_BASE_URL with https://");
    }
    if (!apiReady_) {
        diagnostics_.recordError();
        logger_.log(Logger::Level::Error, "API client not initialized");
    }
}

void Application::beginMqtt() {
    mqttBeginAttempted_ = true;
    if (!activeCredentials()) return;
    mqttClient_.setProbeMode(true);
    mqttReady_ = mqttClient_.begin(configManager_.enrollment().credentials);
    if (!mqttReady_) {
        diagnostics_.recordError();
        logger_.log(Logger::Level::Error, "MQTT client not initialized");
    }
}

void Application::update() {
    if (!started_) {
        return;
    }

    const std::uint32_t nowMs = millis();
    wifiManager_.update();
    const bool wifiConnected = wifiManager_.isConnected();
    startClockSync(wifiConnected);
    const bool synchronized = clockSynchronized.load();
    updateBrightness(synchronized && timezoneReady_);
    const bool wasEnrolled = activeCredentials();
    enrollmentClient_.update(wifiConnected, synchronized, nowMs);
    if (!wasEnrolled && activeCredentials()) {
        heartbeat_.requestConfigFetch();
    }
    otaUpdater_.update(nowMs, wifiConnected && synchronized);

    if (apiReady_) {
        heartbeat_.update(apiClient_, nowMs, wifiConnected);
        apiClient_.consumeResult(ApiClient::Operation::DeviceConfig,
            [](void* context, const ApiClient::Result& result, const char* body) {
                static_cast<Application*>(context)->handleDeviceConfig(result, body);
            }, this);
    }
    if (releaseRestartPending_) {
        mqttClient_.stop();
        ESP.restart();
        return;
    }
    updateServices(nowMs, wifiConnected, synchronized);
    updateCycleState(wifiConnected);
    updateView(nowMs, wifiConnected, synchronized);

    if (displayManager_.update(view_, nowMs) == DisplayUpdateResult::InvalidTrajectory) {
        logger_.log(Logger::Level::Error, "Invalid trajectory for display");
    }
    diagnostics_.update();
    drainEspLogQueue();
}

void Application::startClockSync(bool wifiConnected) {
    if (wifiConnected && timezoneReady_ && !ntpStarted_ && NTP_SERVER[0] != '\0') {
        sntp_set_time_sync_notification_cb(onClockSynchronized);
        configTzTime(configManager_.get().timezoneRule, NTP_SERVER);
        ntpStarted_ = true;
    }
}

void Application::applyTimezone() {
    timezoneReady_ = setenv("TZ", configManager_.get().timezoneRule, 1) == 0;
    if (timezoneReady_) {
        tzset();
        ++timezoneRevision_;
    }
    else logger_.log(Logger::Level::Error, "Display timezone initialization failed");
}

void Application::updateBrightness(bool synchronized) {
    const time_t now = time(nullptr);
    std::tm local = {};
    const bool ready = synchronized && now > 0 && localtime_r(&now, &local) != nullptr;
    const int minutes = ready ? local.tm_hour * 60 + local.tm_min : 0;
    const int brightness = scheduledBrightness(configManager_.get(), minutes, ready);
    if (displayedBrightness_ != brightness) {
        display_.setContrast(static_cast<std::uint8_t>(brightness));
        displayedBrightness_ = brightness;
    }
}

bool Application::activeCredentials() const {
    return configManager_.enrollment().state == EnrollmentState::Active;
}

void Application::updateServices(std::uint32_t nowMs, bool wifiConnected, bool synchronized) {
    struct timeval now = {};
    gettimeofday(&now, nullptr);
    startup_.update(wifiConnected, false, synchronized && timezoneReady_, false);

    const bool usableLaunch = launchSync_.hasLaunch() && !launchSync_.isLaunchConcluded();
    const auto stage = startup_.stage(wifiConnected, synchronized && timezoneReady_,
                                      usableLaunch);
    if (stage == StartupGate::Stage::Wifi || stage == StartupGate::Stage::Clock) {
        if (mqttReady_ && !wifiConnected) mqttClient_.update(nowMs, false);
        return;
    }

    if (!activeCredentials()) {
        mqttReady_ = false;
        apiReady_ = false;
        return;
    }
    otaUpdater_.begin(configManager_.get().autoUpdate,
                      configManager_.enrollment().credentials.apiToken);

    if (!apiBeginAttempted_) beginApi();
    if (!apiReady_) return;

    if (stage == StartupGate::Stage::Mqtt) {
        if (!mqttBeginAttempted_) beginMqtt();
        updateMqttProbe(nowMs, wifiConnected, synchronized);
        if (!startup_.mqttTested()) return;
    }

    const bool waitingForMqtt = !startup_.ready() && !startup_.mqttTested();
    launchSync_.update(apiClient_, mqttClient_, nowMs, wifiConnected,
                       static_cast<double>(now.tv_sec) + now.tv_usec / 1000000.0,
                       synchronized, !waitingForMqtt);
    if (!waitingForMqtt && startup_.ready()) {
        mqttClient_.update(nowMs, wifiConnected && launchSync_.shouldEnableMqtt(wifiConnected));
    }
    startup_.update(wifiConnected, false, synchronized && timezoneReady_,
                    launchSync_.hasLaunch() && !launchSync_.isLaunchConcluded());
}

void Application::updateMqttProbe(std::uint32_t nowMs, bool wifiConnected, bool synchronized) {
    mqttClient_.setProbeMode(true);
    if (!mqttReady_) {
        return;
    }
    mqttClient_.update(nowMs, wifiConnected);
    if (wifiConnected && mqttClient_.getState() == MqttState::CONNECTED) {
        mqttClient_.stop();
        mqttClient_.setProbeMode(false);
        mqttReady_ = mqttClient_.begin(configManager_.enrollment().credentials);
        startup_.update(wifiConnected, mqttReady_, synchronized && timezoneReady_, false);
    }
}

void Application::updateCycleState(bool wifiConnected) {
    if (!startup_.ready()) {
        return;
    }
    if (!launchSync_.isLaunchConcluded()) {
        cycleBlocked_ = false;
    } else if (!wifiConnected || !apiReady_ || launchSync_.waitingForNextRequest() ||
               launchSync_.requestFailure() != LaunchSync::RequestFailure::None) {
        cycleBlocked_ = true;
    }
}

void Application::updateView(std::uint32_t nowMs, bool wifiConnected, bool synchronized) {
    view_.clockSynchronized = synchronized;
    view_.timezoneReady = timezoneReady_;
    view_.timezoneRevision = timezoneRevision_;
    view_.time24Hour = configManager_.get().time24Hour;
    view_.dateFormat = configManager_.get().dateFormat;
    view_.scheduleValidated = launchSync_.hasLaunch();
    view_.trajectoryValidated = launchSync_.hasLaunch();
    view_.statusValidated = launchSync_.hasLaunch();
    view_.status = launchSync_.launchStatus();
    view_.secondsRemaining = 0;
    if (wifiManager_.isProvisioning()) {
        view_.page = DisplayPage::WifiSetup;
        setText(view_.wifiSetupName, wifiManager_.portalName().c_str());
        setText(view_.wifiSetupPassword, wifiManager_.portalPassword());
        setText(view_.wifiSetupIp, wifiManager_.portalIpAddress().c_str());
    } else if (!activeCredentials()) {
        view_.page = DisplayPage::Enrollment;
        const EnrollmentRecord& enrollment = configManager_.enrollment();
        if (enrollment.state == EnrollmentState::StorageError) {
            setText(view_.enrollmentCode, "");
            setText(view_.enrollmentStatus, "STORAGE ERROR");
        } else if (enrollment.state == EnrollmentState::ReleasePending) {
            setText(view_.enrollmentCode, "");
            setText(view_.enrollmentStatus, "RESETTING");
        } else if (enrollment.code[0] != '\0') {
            setText(view_.enrollmentCode, enrollment.code);
            setText(view_.enrollmentStatus, "ENTER CODE");
        } else if (enrollment.state == EnrollmentState::AwaitingAcknowledgment) {
            setText(view_.enrollmentCode, "");
            setText(view_.enrollmentStatus, "ACTIVATING");
        } else if (!wifiConnected) {
            setText(view_.enrollmentCode, "");
            setText(view_.enrollmentStatus, "WIFI REQUIRED");
        } else if (!synchronized) {
            setText(view_.enrollmentCode, "");
            setText(view_.enrollmentStatus, "WAIT FOR CLOCK");
        } else {
            setText(view_.enrollmentCode, "");
            setText(view_.enrollmentStatus, "ENROLLING");
        }
        setText(view_.enrollmentSite, ENROLLMENT_SITE_URL);
    } else if (!startup_.ready() || cycleBlocked_) {
        view_.page = DisplayPage::Diagnostics;
    } else {
        switch (launchSync_.phase(nowMs)) {
        case LaunchPhase::Schedule: view_.page = DisplayPage::Schedule; break;
        case LaunchPhase::Countdown: view_.page = DisplayPage::Countdown; break;
        case LaunchPhase::Trajectory: view_.page = DisplayPage::Trajectory; break;
        }
    }
    view_.initializing = !startup_.ready();
    updateDiagnosticsView(wifiConnected, synchronized);
    updateLaunchView(nowMs, synchronized);
}

void Application::updateDiagnosticsView(bool wifiConnected, bool synchronized) {
    setText(view_.diagnosticPageText.wifiValue, wifiStatus(wifiConnected));
    setText(view_.diagnosticPageText.mqttValue, mqttStatus(wifiConnected));
    setText(view_.diagnosticPageText.apiValue, apiStatus(wifiConnected));

    const char* clockStatus = !timezoneReady_ || NTP_SERVER[0] == '\0' ? "ERROR" :
                              synchronized ? "OK" : wifiConnected ? "..." : "WAIT";

    setText(view_.diagnosticPageText.clockValue, clockStatus);

    char message[sizeof(DisplayText::value)];
    diagnosticMessage(message, sizeof(message), wifiConnected, synchronized);
    setText(view_.diagnosticPageText.diagnosticValue, message);
}

void Application::updateLaunchView(std::uint32_t nowMs, bool synchronized) {
    if (launchSync_.hasLaunch()) {
        const Launch& launch = launchSync_.launch();
        setText(view_.rocketName, launch.rocketName.c_str());
        setText(view_.location, launch.location.c_str());
        setText(view_.missionName, launch.missionName.c_str());
        view_.netUnixSeconds = static_cast<std::int64_t>(launch.netUnixSeconds);
        view_.trajectoryData = &launch.trajectory;
        if (synchronized) {
            const double elapsed = launchSync_.elapsedSeconds(nowMs);
            view_.secondsRemaining = elapsed < 0 ? static_cast<std::uint64_t>(std::ceil(-elapsed)) : 0;
            view_.flightProgress = {true, elapsed, launch.simulated};
            const VehicleEvent* event = launchSync_.currentEvent(nowMs);
            setText(view_.eventName, event ? event->name.c_str() : "");
        }
    }
}

void Application::handleDeviceConfig(const ApiClient::Result& result, const char* body) {
    if (result.transportError || result.responseTooLarge || result.httpStatus != 200) {
        logger_.logf(Logger::Level::Warning, "Heartbeat",
                     "Device config failed (HTTP %d, transport %d, too large %d)",
                     result.httpStatus, result.transportError, result.responseTooLarge);
        return;
    }

    JsonDocument document;
    if (deserializeJson(document, body, result.bodyLength)) {
        logger_.log(Logger::Level::Warning, "Heartbeat", "Device config contains invalid JSON");
        return;
    }
    JsonObjectConst config = document.as<JsonObjectConst>();
    if (config.isNull() || config.size() != 1) {
        logger_.log(Logger::Level::Warning, "Heartbeat", "Device config action is invalid");
        return;
    }

    if (!config["releaseCredentials"].isNull()) {
        EnrollmentRecord release;
        release.state = EnrollmentState::ReleasePending;
        if (!copyJsonString(config["releaseCredentials"], release.enrollmentId,
                            sizeof(release.enrollmentId)) ||
            !validReleaseId(release.enrollmentId)) {
            logger_.log(Logger::Level::Warning, "Heartbeat", "Device release ID is invalid");
            return;
        }
        // Keep the worker's token buffer intact until reboot; NVS contains only the release ID.
        if (!saveEnrollmentRecord(release)) {
            diagnostics_.recordError();
            logger_.log(Logger::Level::Error, "Heartbeat", "Could not persist device release");
            return;
        }
        releaseRestartPending_ = true;
        logger_.log(Logger::Level::Info, "Heartbeat", "Device release saved; restarting");
        return;
    }

    DeviceConfig updated = configManager_.get();
    bool timezoneChanged = false;
    JsonVariantConst brightness = config["brightness"];
    if (!brightness.isNull()) {
        const bool numeric = !brightness.is<bool>() &&
            (brightness.is<double>() || brightness.is<long long>() ||
             brightness.is<unsigned long long>());
        if (!numeric) {
            logger_.log(Logger::Level::Warning, "Heartbeat",
                        "Device config brightness is invalid");
            return;
        }
        const double value = brightness.as<double>();
        if (!std::isfinite(value) || value < 0 || value > 255 || std::floor(value) != value) {
            logger_.log(Logger::Level::Warning, "Heartbeat",
                        "Device config brightness is outside 0-255");
            return;
        }

        updated.brightness = static_cast<std::uint8_t>(value);
    } else if (config["timezone"].is<JsonObjectConst>()) {
        JsonObjectConst timezone = config["timezone"];
        if (timezone.size() != 2 ||
            !copyJsonString(timezone["name"], updated.timezone, sizeof(updated.timezone)) ||
            !copyJsonString(timezone["posix"], updated.timezoneRule, sizeof(updated.timezoneRule))) {
            logger_.log(Logger::Level::Warning, "Heartbeat", "Device timezone is invalid");
            return;
        }
        timezoneChanged = true;
    } else if (config["timeFormat"].is<const char*>()) {
        char format[4] = {};
        if (!copyJsonString(config["timeFormat"], format, sizeof(format)) ||
            (std::strcmp(format, "12h") != 0 && std::strcmp(format, "24h") != 0)) {
            logger_.log(Logger::Level::Warning, "Heartbeat", "Device time format is invalid");
            return;
        }
        updated.time24Hour = std::strcmp(format, "24h") == 0;
    } else if (config["dateFormat"].is<const char*>()) {
        char format[11] = {};
        if (!copyJsonString(config["dateFormat"], format, sizeof(format))) {
            logger_.log(Logger::Level::Warning, "Heartbeat", "Device date format is invalid");
            return;
        }
        if (std::strcmp(format, "DD/MM") == 0) updated.dateFormat = DeviceConfig::DateFormat::DayMonth;
        else if (std::strcmp(format, "MM/DD") == 0) updated.dateFormat = DeviceConfig::DateFormat::MonthDay;
        else if (std::strcmp(format, "YYYY-MM-DD") == 0) updated.dateFormat = DeviceConfig::DateFormat::Iso;
        else {
            logger_.log(Logger::Level::Warning, "Heartbeat", "Device date format is invalid");
            return;
        }
    } else if (config["nightMode"].is<JsonObjectConst>()) {
        JsonObjectConst night = config["nightMode"];
        if (night.size() != 4 || !night["enabled"].is<bool>() ||
            !night["brightness"].is<int>() || night["brightness"].is<bool>() ||
            night["brightness"].as<int>() < 0 || night["brightness"].as<int>() > 255 ||
            !parseMinute(night["start"], updated.nightStart) ||
            !parseMinute(night["end"], updated.nightEnd)) {
            logger_.log(Logger::Level::Warning, "Heartbeat", "Device night mode is invalid");
            return;
        }
        updated.nightEnabled = night["enabled"].as<bool>();
        updated.nightBrightness = static_cast<uint8_t>(night["brightness"].as<int>());
    } else if (config["wifi"].is<JsonObjectConst>()) {
        JsonObjectConst wifi = config["wifi"];
        char ssid[33] = {};
        char password[65] = {};
        if (wifi.size() != 2 || !copyJsonString(wifi["ssid"], ssid, sizeof(ssid)) ||
            !copyJsonString(wifi["password"], password, sizeof(password)) ||
            !wifiManager_.requestNetworkChange(ssid, password)) {
            logger_.log(Logger::Level::Warning, "Heartbeat", "Device Wi-Fi change rejected");
        }
        std::memset(password, 0, sizeof(password));
        return;
    } else {
        logger_.log(Logger::Level::Warning, "Heartbeat", "Device config action is invalid");
        return;
    }

    if (!validDeviceConfig(updated)) {
        logger_.log(Logger::Level::Warning, "Heartbeat", "Device config values are invalid");
        return;
    }
    if (!configManager_.save(updated)) {
        diagnostics_.recordError();
        logger_.log(Logger::Level::Error, "Heartbeat", "Could not persist device config");
        return;
    }
    if (timezoneChanged) applyTimezone();
    updateBrightness(clockSynchronized.load() && timezoneReady_);
    logger_.log(Logger::Level::Info, "Heartbeat", "Device config updated");
}

const char* Application::wifiStatus(bool wifiConnected) const {
    if (wifiConnected) return "OK";
    if (wifiManager_.isProvisioning()) return "SETUP";
    if (wifiManager_.getState() == WifiState::PROVISIONING ||
        !wifiManager_.isConfigured()) return "ERROR";
    if (wifiManager_.getState() == WifiState::SCANNING || wifiManager_.getState() == WifiState::CONNECTING || WiFi.status() == WL_IDLE_STATUS || WiFi.status() == WL_NO_SSID_AVAIL) return "...";
    String status = "Wi-Fi status " + String(static_cast<int>(wifiManager_.getState()));
    logger_.log(Logger::Level::Info, status.c_str());
    return "WAIT";
}

const char* Application::mqttStatus(bool wifiConnected) const {
    if (!activeCredentials()) return "WAIT";
    if (!mqttBeginAttempted_) return "WAIT";
    if (!mqttReady_) return "ERROR";
    if (!wifiConnected) return "WAIT";
    if (!startup_.mqttTested()) return "...";
    if (!launchSync_.shouldEnableMqtt(wifiConnected)|| mqttClient_.getState() == MqttState::CONNECTED) return "OK";
    return "...";
}

const char* Application::apiStatus(bool wifiConnected) const {
    if (!activeCredentials()) return "WAIT";
    if (!apiBeginAttempted_) return "WAIT";
    if (!apiReady_) return "ERROR";
    using Failure = LaunchSync::RequestFailure;
    switch (launchSync_.requestFailure()) {
    case Failure::None:
        if (!wifiConnected) return "WAIT";
        if (launchSync_.requestInFlight()) return "...";
        return launchSync_.hasLaunch() && !launchSync_.isLaunchConcluded() ? "OK" : "...";
    case Failure::SameLaunch:
    case Failure::Http:
    case Failure::Transport:
    case Failure::TooLarge:
    case Failure::InvalidData:
    case Failure::Queue: return "ERROR";
    }
    return "ERROR";
}

void Application::diagnosticMessage(char* output, std::size_t capacity,
                                    bool wifiConnected, bool synchronized) const {
    const char* state = "";
    const char* service = "";
    std::uint32_t retries = 0;
    using Failure = LaunchSync::RequestFailure;

    if (wifiManager_.isProvisioning()) {
        service = "WIFI"; state = "setup";
    } else if (!wifiManager_.isConfigured() ||
               wifiManager_.getState() == WifiState::PROVISIONING) {
        service = "WIFI"; state = "config error";
    } else if (!wifiConnected) {
        switch (wifiManager_.getState()) {
        case WifiState::SCANNING: state = "scanning"; break;
        case WifiState::CONNECTING: state = "connecting"; break;
        default: state = "connecting"; break;
        }
        service = "WIFI"; state = "connecting";
        retries = wifiManager_.retryCount();
    } else if (!timezoneReady_ || NTP_SERVER[0] == '\0') {
        service = "CLOCK"; state = "config error";
    } else if (!synchronized) {
        service = "CLOCK"; state = "syncing";
    } else if (!activeCredentials()) {
        service = "ENROLL"; state = "waiting";
    } else if (!apiReady_) {
        service = "API"; state = "config error";
    } else if (launchSync_.requestFailure() != Failure::None) {
        service = "API";
        retries = launchSync_.requestRetries();
        switch (launchSync_.requestFailure()) {
        case Failure::SameLaunch: state = "same launch"; break;
        case Failure::Http: state = "server error"; break;
        case Failure::Transport: state = "no response"; break;
        case Failure::TooLarge: state = "too large"; break;
        case Failure::InvalidData: state = "invalid data"; break;
        default: state = "queue error"; break;
        }
    } else if (!startup_.ready() && !launchSync_.hasLaunch()) {
        service = "API"; state = "requesting";
    } else if (!startup_.ready() && !startup_.mqttTested()) {
        service = "MQTT"; state = mqttReady_ ? "connecting" : "config error";
        retries = mqttClient_.retryCount();
    } else if (launchSync_.isLaunchConcluded()) {
        service = "API"; state = "next launch";
    } else {
        service = "MQTT"; state = mqttReady_ ? "connecting" : "config error";
        retries = mqttClient_.retryCount();
    }

    if (retries > 0) {
        std::snprintf(output, capacity, "%s %s \xC2\xB7 retry %lu", service, state,
                      static_cast<unsigned long>(retries));
    } else {
        std::snprintf(output, capacity, "%s %s", service, state);
    }
}