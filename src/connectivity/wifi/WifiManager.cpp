#include "WifiManager.h"

#include <WiFi.h>
#include <cstring>

#include "config.h"
#include "utils/Logger.h"
#include "utils/config_utils.h"

namespace {
constexpr uint32_t kRetryIntervalMs = 5000;
constexpr uint32_t kConnectTimeoutMs = 15000;
constexpr uint32_t kRescanIntervalMs = 60UL * 60UL * 1000UL;

struct Credentials {
    const char* ssid;
    const char* password;
};

#ifndef WIFI_NETWORKS
#define WIFI_NETWORKS { { WIFI_1_SSID, WIFI_1_PASSWORD }, { WIFI_2_SSID, WIFI_2_PASSWORD }, { WIFI_3_SSID, WIFI_3_PASSWORD } }
#endif

const Credentials kNetworks[3] = WIFI_NETWORKS;

}  // namespace

WifiManager::WifiManager(const Logger& logger) : logger_(logger) {}

void WifiManager::begin() {
    logger_.log(Logger::Level::Debug, "Wi-Fi: initializing station mode");
    WiFi.mode(WIFI_STA);
    WiFi.persistent(false);
    WiFi.setAutoReconnect(false);
    begun_ = true;

    if (hasCredentials()) {
        startScan(millis());
    } else {
        logger_.log(Logger::Level::Warning, "Wi-Fi: credentials not configured");
    }
}

void WifiManager::update() {
    if (!begun_ || !hasCredentials()) {
        return;
    }

    const uint32_t now = millis();
    const wl_status_t status = WiFi.status();
    if (status == WL_CONNECTED) {
        if (state_ != WifiState::CONNECTED) {
            logger_.log(Logger::Level::Debug, "Wi-Fi: connected");
        }
        state_ = WifiState::CONNECTED;
        attempts_ = 0;
    } else if (state_ == WifiState::CONNECTED) {
        logger_.log(Logger::Level::Warning, "Wi-Fi: connection lost; retrying in 5 seconds");
        state_ = WifiState::DISCONNECTED;
        lastAttemptAt_ = now;
    }

    if (scanning_) {
        const int16_t result = WiFi.scanComplete();
        if (result != WIFI_SCAN_RUNNING) {
            finishScan(result, now);
        }
        return;
    }

    if (state_ == WifiState::CONNECTED) {
        const uint32_t interval = scanFailed_ ? kRetryIntervalMs : kRescanIntervalMs;
        if (now - lastScanAt_ >= interval) {
            startScan(now);
        }
        return;
    }

    if (state_ == WifiState::CONNECTING) {
        if (now - lastAttemptAt_ < kConnectTimeoutMs) {
            return;
        }

        if (status == WL_NO_SSID_AVAIL) {
            logger_.log(Logger::Level::Warning, "Wi-Fi: connection timed out; network not found");
        } else if (status == WL_CONNECT_FAILED) {
            logger_.log(Logger::Level::Warning, "Wi-Fi: connection timed out; connection failed");
        } else {
            logger_.log(Logger::Level::Warning, "Wi-Fi: connection timed out");
        }
        WiFi.disconnect(false, false);
        state_ = WifiState::DISCONNECTED;
        lastAttemptAt_ = now;
        return;
    }

    if (now - lastAttemptAt_ >= kRetryIntervalMs) {
        startScan(now);
    }
}

WifiState WifiManager::getState() const {
    return state_;
}

bool WifiManager::isConnected() const {
    return state_ == WifiState::CONNECTED && WiFi.status() == WL_CONNECTED;
}

bool WifiManager::isConfigured() const {
    return hasCredentials();
}

String WifiManager::getIpAddress() const {
    if (!isConnected()) {
        return String();
    }
    return WiFi.localIP().toString();
}

void WifiManager::startScan(uint32_t now) {
    logger_.log(Logger::Level::Debug, "Wi-Fi: scanning for configured networks");
    state_ = WifiState::SCANNING;
    const int16_t result = WiFi.scanNetworks(true);
    if (result == WIFI_SCAN_RUNNING) {
        scanning_ = true;
    } else {
        finishScan(result, now);
    }
}

void WifiManager::finishScan(int16_t result, uint32_t now) {
    scanning_ = false;
    lastScanAt_ = now;
    scanFailed_ = result < 0;
    if (scanFailed_) {
        logger_.log(Logger::Level::Warning, "Wi-Fi: network scan failed");
        WiFi.scanDelete();
        lastAttemptAt_ = now;
        state_ = WifiState::DISCONNECTED;
        return;
    }

    const Credentials* best = nullptr;
    int32_t bestRssi = INT32_MIN;
    const bool connected = WiFi.status() == WL_CONNECTED;
    const String currentSsid = connected ? WiFi.SSID() : String();
    for (int16_t i = 0; i < result; ++i) {
        for (const auto& network : kNetworks) {
            if (!isConfiguredValue(network.ssid) || !isConfiguredValue(network.password) ||
                WiFi.SSID(i) != network.ssid) {
                continue;
            }
            const int32_t rssi = WiFi.RSSI(i);
            if (!best || rssi > bestRssi ||
                (rssi == bestRssi && connected && WiFi.SSID(i) == currentSsid)) {
                best = &network;
                bestRssi = rssi;
            }
        }
    }
    WiFi.scanDelete();

    if (!best) {
        logger_.log(Logger::Level::Warning, "Wi-Fi: no configured networks found");
        lastAttemptAt_ = now;
        return;
    }
    if (connected && currentSsid == best->ssid) {
        return;
    }

    if (connected) {
        WiFi.disconnect(false, false);
    }
    logger_.log(Logger::Level::Debug, "Wi-Fi: starting connection attempt");
    lastAttemptAt_ = now;
    ++attempts_;
    state_ = WifiState::CONNECTING;
    WiFi.begin(best->ssid, best->password);
}

bool WifiManager::hasCredentials() const {
    for (const auto& network : kNetworks) {
        if (isConfiguredValue(network.ssid) && isConfiguredValue(network.password)) {
            return true;
        }
    }
    return false;
}
