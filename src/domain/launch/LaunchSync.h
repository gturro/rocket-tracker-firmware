#pragma once

#include <cstddef>
#include <cstdint>
#include "../../connectivity/api/ApiClient.h"
#include "connectivity/mqtt/MqttClient.h"
#include "Launch.h"
#include "utils/RetryBackoff.h"

class Logger;

class LaunchSync {
public:
    enum class MissionControlEvent : uint8_t {
        None,
        Hold,
        Go,
        Abort
    };

    enum class RequestFailure : uint8_t {
        None, Transport, Http, TooLarge, InvalidData, SameLaunch, Queue
    };

    static constexpr std::uint32_t kDefaultRetryIntervalMs = RetryBackoff::kInitialMs;

    explicit LaunchSync(const Logger& logger) : logger_(logger) {}
    LaunchSync(const LaunchSync&) = delete;
    LaunchSync& operator=(const LaunchSync&) = delete;

    void setRetryIntervalMs(std::uint32_t retryIntervalMs);

    // Startup probes own the MQTT client until normal mission control begins.
    void update(ApiClient& apiClient, MqttClient& mqttClient, std::uint32_t nowMs,
                bool wifiConnected, double unixSeconds, bool clockSynchronized,
                bool processMqtt = true);

    // An in-flight HOLD rewinds playback to T-0; GO may add a countdown delay.
    MissionControlEvent handleMqttMessage(const char* payload, std::uint32_t nowMs);

    bool hasLaunch() const { return hasLaunch_; }
    const Launch& launch() const { return currentLaunch_; }
    const VehicleEvent* currentEvent(std::uint32_t nowMs) const;
    LaunchPhase phase(std::uint32_t nowMs) const;

    bool hasEventsStarted() const { return eventsStarted_; }
    bool isMissionHeld() const { return missionHeld_; }
    bool isLaunchAborted() const { return launchAborted_; }
    bool isLaunchConcluded() const { return launchConcluded_; }

    // True once while events have just started (e.g., to switch display mode once).
    bool consumeEventsJustStarted();

    // True when MQTT should be connected vs. disconnected.
    bool shouldMqttBeConnected() const { return clockSynchronized_ && hasLaunch_ && eventsStarted_ && !launchConcluded_; }

    double elapsedSeconds(std::uint32_t nowMs) const;
    double accumulatedHoldSeconds() const { return accumulatedHoldSeconds_; }
    double accumulatedGoDelaySeconds() const { return accumulatedGoDelaySeconds_; }
    bool shouldEnableMqtt(bool wifiConnected) const {
        return wifiConnected && shouldMqttBeConnected();
    }
    LaunchStatus launchStatus() const { return launchStatus_; }
    RequestFailure requestFailure() const { return requestFailure_; }
    int lastHttpStatus() const { return lastHttpStatus_; }
    std::uint32_t requestRetries() const { return requestRetries_; }
    bool requestInFlight() const { return requestInFlight_; }
    bool waitingForNextRequest() const {
        return pendingNextRequestOnConclusion_ && requestWaitReason_ != RequestWaitReason::None;
    }

private:
    enum class RequestWaitReason { None, Wifi, ApiBusy, Cooldown, EnqueueFailed };

    void handleResult(const ApiClient::Result& result, const char* body, std::uint32_t nowMs);
    void recordRequestFailure(RequestFailure failure, std::uint32_t nowMs);
    void activateLaunch(Launch&& parsedLaunch, std::uint32_t nowMs);
    void computeEventBounds(const Launch& launch);
    void updateHoldClock(std::uint32_t nowMs);
    void enterMissionHold(std::uint32_t nowMs);
    void exitMissionHold(std::uint32_t nowMs, double extraDelaySeconds);
    void finishLaunchAndRequestNext(bool aborted, std::uint32_t nowMs);
    void logRequestWait(RequestWaitReason reason);
    bool tryRequestNextLaunch(ApiClient& apiClient, std::uint32_t nowMs, bool wifiConnected);
    void drainMqttMessages(MqttClient& mqttClient, std::uint32_t nowMs);
    LaunchStatus launchStatus_ = LaunchStatus::Unknown;
    const Logger& logger_;

    Launch currentLaunch_;
    bool hasLaunch_ = false;
    bool eventsStarted_ = false;
    bool eventsJustStarted_ = false;
    bool missionHeld_ = false;
    bool launchAborted_ = false;
    bool launchConcluded_ = false;
    bool clockSynchronized_ = false;

    std::uint32_t clockUpdateMs_ = 0;
    double clockUnixSeconds_ = 0;
    std::uint32_t holdStartMs_ = 0;
    double heldElapsedSeconds_ = 0.0;
    double accumulatedHoldSeconds_ = 0.0;
    double accumulatedGoDelaySeconds_ = 0.0;
    double rewindSeconds_ = 0.0;

    double minEventOffsetSeconds_ = 0.0;
    double maxEventOffsetSeconds_ = 0.0;
    bool hasEventBounds_ = false;

    std::uint32_t retryIntervalMs_ = kDefaultRetryIntervalMs;
    std::uint32_t lastRequestFailureMs_ = 0;
    std::uint32_t consecutiveRequestFailures_ = 0;
    bool pendingNextRequestOnConclusion_ = false;
    RequestWaitReason requestWaitReason_ = RequestWaitReason::None;
    RequestFailure requestFailure_ = RequestFailure::None;
    std::uint32_t requestRetries_ = 0;
    int lastHttpStatus_ = 0;
    bool requestInFlight_ = false;

};