#include "Heartbeat.h"

#include "connectivity/api/ApiClient.h"
#include "utils/Logger.h"
#include "utils/config_utils.h"
#include "utils/RetryBackoff.h"

#include <ArduinoJson.h>
#include <cstring>

namespace {
constexpr std::uint32_t kHeartbeatIntervalMs = 5UL * 60UL * 1000UL;
}

void Heartbeat::update(ApiClient& apiClient, std::uint32_t nowMs, bool wifiConnected) {
    struct ResultContext {
        Heartbeat* heartbeat;
        std::uint32_t nowMs;
    } resultContext{this, nowMs};
    apiClient.consumeResult(ApiClient::Operation::Heartbeat,
        [](void* context, const ApiClient::Result& result, const char* body) {
            const auto& current = *static_cast<ResultContext*>(context);
            Heartbeat& heartbeat = *current.heartbeat;
            const auto& logger = heartbeat.logger_;
            if (result.transportError || result.responseTooLarge ||
                (result.httpStatus != 200 && result.httpStatus != 204)) {
                heartbeat.retryPending_ = true;
                heartbeat.lastFailureMs_ = current.nowMs;
                if (heartbeat.consecutiveFailures_ < 32) ++heartbeat.consecutiveFailures_;
                logger.logf(Logger::Level::Warning, "Heartbeat",
                            "Heartbeat failed (HTTP %d, transport %d, too large %d)",
                            result.httpStatus, result.transportError, result.responseTooLarge);
            } else {
                heartbeat.retryPending_ = false;
                heartbeat.consecutiveFailures_ = 0;
                logger.log(Logger::Level::Debug, "Heartbeat", "Heartbeat accepted");
                if (result.httpStatus == 200 && result.bodyLength > 0) {
                    JsonDocument document;
                    if (deserializeJson(document, body, result.bodyLength)) {
                        logger.log(Logger::Level::Warning, "Heartbeat",
                                   "Heartbeat response contains invalid JSON");
                    } else {
                        JsonVariantConst configFlag = document["config"];
                        if (configFlag.is<bool>() && configFlag.as<bool>()) {
                            heartbeat.configFetchPending_ = true;
                        }
                    }
                }
            }
        }, &resultContext);

    if (configFetchPending_) {
        if (wifiConnected && !apiClient.isBusy()) {
            if (apiClient.requestDeviceConfig()) {
                configFetchPending_ = false;
                logger_.log(Logger::Level::Info, "Heartbeat", "Fetching device config");
            } else {
                logger_.log(Logger::Level::Warning, "Heartbeat",
                            "Device config request could not be queued");
            }
        }
        return;
    }

    if (!checkedConfig_) {
        checkedConfig_ = true;
        configured_ = isConfiguredValue(deviceId_) &&
                      strnlen(deviceId_, ApiClient::kMaxDeviceIdLength + 1) <=
                          ApiClient::kMaxDeviceIdLength;
        if (!configured_) {
            logger_.log(Logger::Level::Error, "Heartbeat", "Configure a valid API_DEVICE_ID");
        }
    }

    if (!configured_ || !wifiConnected || apiClient.isBusy() ||
        (retryPending_ ? nowMs - lastFailureMs_ < RetryBackoff::delay(consecutiveFailures_)
                       : requested_ && nowMs - lastRequestMs_ < kHeartbeatIntervalMs)) {
        return;
    }

    if (!apiClient.postHeartbeat(deviceId_)) {
        logger_.log(Logger::Level::Warning, "Heartbeat", "Heartbeat could not be queued");
        retryPending_ = true;
        lastFailureMs_ = nowMs;
        if (consecutiveFailures_ < 32) ++consecutiveFailures_;
        return;
    }
    requested_ = true;
    retryPending_ = false;
    lastRequestMs_ = nowMs;
}
