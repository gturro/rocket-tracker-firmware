#include "LaunchSync.h"

#include "LaunchParser.h"
#include "Trajectory.h"
#include "utils/Logger.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>
#include <utility>

namespace {

const char* skipSpaces(const char* p) {
    while (p != nullptr && *p != '\0' && std::isspace(static_cast<unsigned char>(*p))) {
        ++p;
    }
    return p;
}

bool startsWithWord(const char* text, const char* word, const char*& afterWord) {
    const std::size_t len = std::strlen(word);
    if (std::strncmp(text, word, len) != 0) {
        return false;
    }
    const char next = text[len];
    if (next != '\0' && !std::isspace(static_cast<unsigned char>(next))) {
        return false;
    }
    afterWord = text + len;
    return true;
}

bool parseGoDelaySeconds(const char* rest, double& delay) {
    const char* p = skipSpaces(rest);
    delay = 0;
    if (*p == '\0') return true;
    if (*p == '+') {
        p = skipSpaces(p + 1);
    }
    if (*p == '\0') return false;

    char* endPtr = nullptr;
    const double val = std::strtod(p, &endPtr);
    if (endPtr == p || !std::isfinite(val) || val < 0.0) return false;
    if (*endPtr == 's') ++endPtr;
    if (*skipSpaces(endPtr) != '\0') return false;
    delay = val;
    return true;
}

}  // namespace

void LaunchSync::setRetryIntervalMs(std::uint32_t retryIntervalMs) {
    retryIntervalMs_ = retryIntervalMs > 0 ? retryIntervalMs : kDefaultRetryIntervalMs;
}

bool LaunchSync::consumeEventsJustStarted() {
    const bool triggered = eventsJustStarted_;
    eventsJustStarted_ = false;
    return triggered;
}

void LaunchSync::updateHoldClock(std::uint32_t nowMs) {
    if (!missionHeld_) {
        return;
    }
    accumulatedHoldSeconds_ += static_cast<double>(nowMs - holdStartMs_) / 1000.0;
    holdStartMs_ = nowMs;
}

double LaunchSync::elapsedSeconds(std::uint32_t nowMs) const {
    if (!hasLaunch_ || !clockSynchronized_) {
        return 0.0;
    }
    if (missionHeld_ || launchAborted_) return heldElapsedSeconds_;
    const double now = clockUnixSeconds_ +
        static_cast<double>(nowMs - clockUpdateMs_) / 1000.0;
    return now - currentLaunch_.netUnixSeconds -
        accumulatedHoldSeconds_ - accumulatedGoDelaySeconds_ - rewindSeconds_;
}

const VehicleEvent* LaunchSync::currentEvent(std::uint32_t nowMs) const {
    if (!hasLaunch_ || !clockSynchronized_) return nullptr;
    const double elapsed = elapsedSeconds(nowMs);
    const VehicleEvent* current = nullptr;
    for (const auto& event : currentLaunch_.vehicleEvents) {
        if (missionHeld_ && elapsed == 0 && event.offsetSeconds >= 0) continue;
        if (event.offsetSeconds <= elapsed &&
            (current == nullptr || event.offsetSeconds >= current->offsetSeconds)) {
            current = &event;
        }
    }
    return current && (current->offsetSeconds <= 0 ||
                       elapsed - current->offsetSeconds < current->durationSeconds)
        ? current : nullptr;
}

LaunchPhase LaunchSync::phase(std::uint32_t nowMs) const {
    if (!hasLaunch_ || !clockSynchronized_) return LaunchPhase::Schedule;
    if (missionHeld_ && heldElapsedSeconds_ == 0) return LaunchPhase::Countdown;
    if (elapsedSeconds(nowMs) >= 0) return LaunchPhase::Trajectory;
    return eventsStarted_ ? LaunchPhase::Countdown : LaunchPhase::Schedule;
}

void LaunchSync::computeEventBounds(const Launch& launch) {
    hasEventBounds_ = false;
    minEventOffsetSeconds_ = std::numeric_limits<double>::infinity();
    maxEventOffsetSeconds_ = -std::numeric_limits<double>::infinity();

    for (const auto& ev : launch.vehicleEvents) {
        minEventOffsetSeconds_ = std::min(minEventOffsetSeconds_, ev.offsetSeconds);
        const double eventEnd = ev.offsetSeconds > 0
            ? ev.offsetSeconds + ev.durationSeconds : ev.offsetSeconds;
        maxEventOffsetSeconds_ = std::max(maxEventOffsetSeconds_, eventEnd);
        hasEventBounds_ = true;
    }

    if (!hasEventBounds_) {
        minEventOffsetSeconds_ = 0.0;
        maxEventOffsetSeconds_ = 0.0;
    } else {
        if (!launch.trajectory.rocket.points.empty())
            maxEventOffsetSeconds_ = std::max(maxEventOffsetSeconds_,
                static_cast<double>(launch.trajectory.rocket.points.back().time));
        if (!launch.trajectory.stage.points.empty())
            maxEventOffsetSeconds_ = std::max(maxEventOffsetSeconds_,
                static_cast<double>(launch.trajectory.stage.points.back().time));
    }
}

void LaunchSync::activateLaunch(Launch&& parsedLaunch, std::uint32_t nowMs) {
    currentLaunch_ = std::move(parsedLaunch);
    hasLaunch_ = true;
    eventsStarted_ = false;
    eventsJustStarted_ = false;
    missionHeld_ = false;
    launchAborted_ = false;
    launchConcluded_ = false;
    launchStatus_ = LaunchStatus::Go;

    holdStartMs_ = nowMs;
    heldElapsedSeconds_ = 0.0;
    accumulatedHoldSeconds_ = 0.0;
    accumulatedGoDelaySeconds_ = 0.0;
    rewindSeconds_ = 0.0;
    pendingNextRequestOnConclusion_ = false;
    requestFailure_ = RequestFailure::None;
    requestRetries_ = 0;
    consecutiveRequestFailures_ = 0;

    computeEventBounds(currentLaunch_);
    logger_.logf(Logger::Level::Info, "LaunchSync",
                 "Launch activated: events=%u, rocket points=%u, stage points=%u",
                 static_cast<unsigned>(currentLaunch_.vehicleEvents.size()),
                 static_cast<unsigned>(currentLaunch_.trajectory.rocket.points.size()),
                 static_cast<unsigned>(currentLaunch_.trajectory.stage.points.size()));
    logger_.logf(Logger::Level::Info, "LaunchSync",
                 "Event bounds: start=%.1fs, end=%.1fs; clock synchronized=%d",
                 minEventOffsetSeconds_, maxEventOffsetSeconds_, clockSynchronized_);
}

void LaunchSync::enterMissionHold(std::uint32_t nowMs) {
    if (!hasLaunch_ || launchConcluded_ || missionHeld_) {
        return;
    }
    heldElapsedSeconds_ = elapsedSeconds(nowMs);
    if (clockSynchronized_ && heldElapsedSeconds_ > 0) {
        rewindSeconds_ += heldElapsedSeconds_;
        heldElapsedSeconds_ = 0;
        logger_.log(Logger::Level::Info, "LaunchSync", "In-flight HOLD reset to T-0");
    }
    missionHeld_ = true;
    holdStartMs_ = nowMs;
}

void LaunchSync::exitMissionHold(std::uint32_t nowMs, double extraDelaySeconds) {
    if (!hasLaunch_ || launchConcluded_) {
        return;
    }
    if (missionHeld_) {
        updateHoldClock(nowMs);
        missionHeld_ = false;
    }
    if (extraDelaySeconds > 0.0) {
        accumulatedGoDelaySeconds_ += extraDelaySeconds;
    }
}

void LaunchSync::finishLaunchAndRequestNext(bool aborted, std::uint32_t nowMs) {
    if (aborted) {
        heldElapsedSeconds_ = elapsedSeconds(nowMs);
    }
    launchAborted_ = aborted;
    launchConcluded_ = true;
    missionHeld_ = false;
    pendingNextRequestOnConclusion_ = true;
    logger_.log(Logger::Level::Info, "LaunchSync",
                aborted ? "Launch aborted; next launch pending"
                        : "Launch concluded; next launch pending");
}

LaunchSync::MissionControlEvent LaunchSync::handleMqttMessage(const char* payload,
                                                            std::uint32_t nowMs) {
    if (payload == nullptr || !hasLaunch_ || launchConcluded_) {
        return MissionControlEvent::None;
    }

    const char* trimmed = skipSpaces(payload);
    const char* rest = nullptr;

    if (startsWithWord(trimmed, "HOLD", rest) && *skipSpaces(rest) == '\0') {
        enterMissionHold(nowMs);
        launchStatus_ = LaunchStatus::Hold;
        logger_.log(Logger::Level::Info, "LaunchSync", "Mission control: HOLD");
        return MissionControlEvent::Hold;
    }

    if (startsWithWord(trimmed, "GO", rest)) {
        double delay = 0;
        if (!parseGoDelaySeconds(rest, delay)) {
            logger_.log(Logger::Level::Warning, "LaunchSync", "Invalid GO delay");
            return MissionControlEvent::None;
        }
        if (!missionHeld_ && clockSynchronized_ && elapsedSeconds(nowMs) >= 0) {
            logger_.log(Logger::Level::Warning, "LaunchSync", "Ignoring GO after liftoff");
            return MissionControlEvent::None;
        }
        exitMissionHold(nowMs, delay);
        launchStatus_ = LaunchStatus::Go;
        logger_.logf(Logger::Level::Info, "LaunchSync",
                     "Mission control: GO, delay=%.1fs", delay);
        return MissionControlEvent::Go;
    }

    if (startsWithWord(trimmed, "ABORT", rest) && *skipSpaces(rest) == '\0') {
        finishLaunchAndRequestNext(true, nowMs);
        launchStatus_ = LaunchStatus::Abort;
        return MissionControlEvent::Abort;
    }

    logger_.log(Logger::Level::Warning, "LaunchSync", "Unknown mission control message");
    return MissionControlEvent::None;
}

void LaunchSync::drainMqttMessages(MqttClient& mqttClient, std::uint32_t nowMs) {
    MqttClient::Message msg = {};
    while (mqttClient.pollMessage(msg)) {
        char buf[MqttClient::kMaxPayloadBytes + 1] = {};
        const std::size_t copyLen = msg.payloadLength < MqttClient::kMaxPayloadBytes
                                          ? msg.payloadLength
                                          : MqttClient::kMaxPayloadBytes;
        if (copyLen > 0) {
            std::memcpy(buf, msg.payload, copyLen);
        }
        buf[copyLen] = '\0';
        handleMqttMessage(buf, nowMs);
    }
}

void LaunchSync::recordRequestFailure(RequestFailure failure, std::uint32_t nowMs) {
    requestFailure_ = failure;
    lastRequestFailureMs_ = nowMs;
    if (consecutiveRequestFailures_ < 32) ++consecutiveRequestFailures_;
}

void LaunchSync::handleResult(const ApiClient::Result& result,
                              const char* body,
                              std::uint32_t nowMs) {
    if (result.operation != ApiClient::Operation::NextLaunch) {
        return;
    }
    requestInFlight_ = false;
    lastHttpStatus_ = result.httpStatus;
    logger_.logf(Logger::Level::Info, "LaunchSync",
                 "Next launch response: HTTP %d, transport=%d, too large=%d, bytes=%u",
                 result.httpStatus, result.transportError, result.responseTooLarge,
                 static_cast<unsigned>(result.bodyLength));
    if (result.transportError || result.responseTooLarge || result.httpStatus != 200) {
        recordRequestFailure(result.transportError ? RequestFailure::Transport :
                             result.responseTooLarge ? RequestFailure::TooLarge :
                                                       RequestFailure::Http, nowMs);
        logger_.logf(Logger::Level::Warning, "LaunchSync",
                     "Launch request failed (HTTP %d, transport %d, too large %d)",
                     result.httpStatus, result.transportError, result.responseTooLarge);
        if (launchConcluded_) pendingNextRequestOnConclusion_ = true;
        return;
    }

    Launch parsed{};
    const char* error = nullptr;
    if (!LaunchParser::parse(body, result.bodyLength, parsed, error)) {
        recordRequestFailure(RequestFailure::InvalidData, nowMs);
        logger_.log(Logger::Level::Warning, "LaunchSync", error);
        if (launchConcluded_) pendingNextRequestOnConclusion_ = true;
    } else if (!Trajectory::valid(parsed.trajectory)) {
        recordRequestFailure(RequestFailure::InvalidData, nowMs);
        logger_.log(Logger::Level::Warning, "LaunchSync", "Invalid trajectory");
        if (launchConcluded_) pendingNextRequestOnConclusion_ = true;
    } else if (launchConcluded_ && parsed.launchId == currentLaunch_.launchId) {
        recordRequestFailure(RequestFailure::SameLaunch, nowMs);
        pendingNextRequestOnConclusion_ = true;
        logger_.log(Logger::Level::Warning, "LaunchSync",
                    "Server returned concluded launch; waiting to retry");
    } else {
        activateLaunch(std::move(parsed), nowMs);
    }
}

void LaunchSync::logRequestWait(RequestWaitReason reason) {
    if (reason == requestWaitReason_) return;
    requestWaitReason_ = reason;
    switch (reason) {
        case RequestWaitReason::None:
            break;
        case RequestWaitReason::Wifi:
            logger_.log(Logger::Level::Info, "LaunchSync", "Next launch request waiting: Wi-Fi disconnected");
            break;
        case RequestWaitReason::ApiBusy:
            logger_.log(Logger::Level::Info, "LaunchSync", "Next launch request waiting: API busy or unavailable");
            break;
        case RequestWaitReason::Cooldown:
            logger_.logf(Logger::Level::Info, "LaunchSync",
                         "Next launch request waiting: retry interval=%lu ms",
                         static_cast<unsigned long>(RetryBackoff::delay(consecutiveRequestFailures_, retryIntervalMs_)));
            break;
        case RequestWaitReason::EnqueueFailed:
            logger_.log(Logger::Level::Warning, "LaunchSync", "Next launch request could not be queued");
            break;
    }
}

bool LaunchSync::tryRequestNextLaunch(ApiClient& apiClient,
                                      std::uint32_t nowMs,
                                      bool wifiConnected) {
    if (!wifiConnected) {
        logRequestWait(RequestWaitReason::Wifi);
        return false;
    }
    if (apiClient.isBusy()) {
        logRequestWait(RequestWaitReason::ApiBusy);
        return false;
    }
    if (requestInFlight_) return false;
    if (requestFailure_ != RequestFailure::None &&
        (nowMs - lastRequestFailureMs_) < RetryBackoff::delay(consecutiveRequestFailures_, retryIntervalMs_)) {
        logRequestWait(RequestWaitReason::Cooldown);
        return false;
    }
    if (!apiClient.requestNextLaunch()) {
        recordRequestFailure(RequestFailure::Queue, nowMs);
        logRequestWait(RequestWaitReason::EnqueueFailed);
        return false;
    }
    if (requestFailure_ != RequestFailure::None) ++requestRetries_;
    requestInFlight_ = true;
    logRequestWait(RequestWaitReason::None);
    logger_.log(Logger::Level::Info, "LaunchSync",
                launchConcluded_ ? "Next launch request queued after conclusion"
                                 : "Initial launch request queued");
    return true;
}

void LaunchSync::update(ApiClient& apiClient,
                        MqttClient& mqttClient,
                        std::uint32_t nowMs,
                        bool wifiConnected,
                        double unixSeconds,
                        bool clockSynchronized,
                        bool processMqtt) {
    if (hasLaunch_ && clockSynchronized_ != clockSynchronized) {
        logger_.log(Logger::Level::Info, "LaunchSync",
                    clockSynchronized ? "Clock synchronized" : "Clock synchronization lost");
    }
    clockUnixSeconds_ = unixSeconds;
    clockUpdateMs_ = nowMs;
    clockSynchronized_ = clockSynchronized;
    struct ResultContext {
        LaunchSync* sync;
        std::uint32_t nowMs;
    } resultContext{this, nowMs};
    apiClient.consumeResult(ApiClient::Operation::NextLaunch, [](void* context, const ApiClient::Result& result,
                               const char* body) {
        auto& current = *static_cast<ResultContext*>(context);
        current.sync->handleResult(result, body, current.nowMs);
    }, &resultContext);

    if (!hasLaunch_) {
        tryRequestNextLaunch(apiClient, nowMs, wifiConnected);
        return;
    }

    updateHoldClock(nowMs);

    if (processMqtt && eventsStarted_ && !launchConcluded_) {
        drainMqttMessages(mqttClient, nowMs);
    }

    if (!launchConcluded_ && hasEventBounds_ && clockSynchronized_) {
        const double elapsed = elapsedSeconds(nowMs);
        if (!eventsStarted_ && elapsed >= minEventOffsetSeconds_) {
            eventsStarted_ = true;
            eventsJustStarted_ = true;
            logger_.logf(Logger::Level::Info, "LaunchSync",
                         "Launch events started: elapsed=%.1fs", elapsed);
        }
        if (!launchConcluded_ && !missionHeld_ && elapsed >= maxEventOffsetSeconds_) {
            logger_.logf(Logger::Level::Info, "LaunchSync",
                         "Launch events finished: elapsed=%.1fs, end=%.1fs",
                         elapsed, maxEventOffsetSeconds_);
            finishLaunchAndRequestNext(false, nowMs);
        }
    }

    if (pendingNextRequestOnConclusion_ &&
        tryRequestNextLaunch(apiClient, nowMs, wifiConnected)) {
        pendingNextRequestOnConclusion_ = false;
    }
}