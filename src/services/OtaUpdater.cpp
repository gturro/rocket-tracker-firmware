#include "OtaUpdater.h"

#include <Arduino.h>
#include <HTTPClient.h>
#include <Update.h>
#include <WiFiClientSecure.h>
#include <cstdio>
#include <cstring>

#include "OtaManifest.h"
#include "config.h"
#include "cert.h"
#include "utils/Logger.h"

namespace {
constexpr std::uint32_t kCheckIntervalMs = 24UL * 60UL * 60UL * 1000UL;
constexpr std::uint16_t kTimeoutMs = 10000;
constexpr std::size_t kMaxManifestBytes = 2048;

#if OTA_AUTHENTICATED
constexpr char kManifestPath[] = "/api/v1/ota/manifest";
constexpr char kFirmwarePath[] = "/api/v1/ota/firmware/";

bool validAuthenticatedConfig(const char* apiToken) {
    const char* url = OTA_MANIFEST_URL;
    if (std::strncmp(url, "https://", 8) != 0) return false;
    const char* path = std::strchr(url + 8, '/');
    if (path == nullptr || path == url + 8) return false;
    // A reverse proxy may serve the API under a prefix, so only the suffix is fixed.
    const std::size_t pathLength = std::strlen(path);
    const std::size_t suffixLength = std::strlen(kManifestPath);
    if (pathLength < suffixLength ||
        std::strcmp(path + pathLength - suffixLength, kManifestPath) != 0) return false;
    for (const char* p = url + 8; *p; ++p) {
        const unsigned char c = static_cast<unsigned char>(*p);
        if (c <= 32 || c >= 127 || c == '@' || c == '\\' || c == '?' || c == '#') return false;
    }
    if (apiToken == nullptr || std::strlen(apiToken) != 43) return false;
    for (const char* p = apiToken; *p; ++p) {
        const char c = *p;
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
              (c >= '0' && c <= '9') || c == '-' || c == '_')) return false;
    }
    return true;
}

// The backend cannot include a proxy prefix in the URL it returns, so accept the
// URL with or without it and always download through the configured prefix.
bool resolveFirmwareURL(OtaManifest& manifest) {
    const char* url = OTA_MANIFEST_URL;
    const char* path = std::strchr(url + 8, '/');
    if (path == nullptr) return false;
    const int originLength = static_cast<int>(path - url);
    const int baseLength = static_cast<int>(std::strlen(url) - std::strlen(kManifestPath));
    const unsigned long version = manifest.version;
    char direct[sizeof(manifest.url)];
    char prefixed[sizeof(manifest.url)];
    const int directLength = std::snprintf(direct, sizeof(direct), "%.*s%s%lu",
                                           originLength, url, kFirmwarePath, version);
    const int prefixedLength = std::snprintf(prefixed, sizeof(prefixed), "%.*s%s%lu",
                                             baseLength, url, kFirmwarePath, version);
    if (directLength <= 0 || static_cast<std::size_t>(directLength) >= sizeof(direct) ||
        prefixedLength <= 0 || static_cast<std::size_t>(prefixedLength) >= sizeof(prefixed) ||
        (std::strcmp(manifest.url, direct) != 0 && std::strcmp(manifest.url, prefixed) != 0)) {
        return false;
    }
    std::memcpy(manifest.url, prefixed, prefixedLength + 1);
    return true;
}
#endif

bool startRequest(HTTPClient& http, WiFiClientSecure& client, const char* url,
                  const char* apiToken) {
    client.setCACert(CA_CERT);
    http.setConnectTimeout(kTimeoutMs);
    http.setTimeout(kTimeoutMs);
    http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
    http.useHTTP10(true);
    http.setAcceptEncoding("identity");
    const char* headers[] = {"Transfer-Encoding", "Content-Encoding"};
    http.collectHeaders(headers, 2);
    if (!http.begin(client, url)) return false;
#if OTA_AUTHENTICATED
    http.addHeader("Authorization", String("Bearer ") + apiToken);
#endif
    return true;
}

bool hasPlainBody(HTTPClient& http) {
    const String encoding = http.header("Content-Encoding");
    return http.header("Transfer-Encoding").length() == 0 &&
           (encoding.length() == 0 || encoding.equalsIgnoreCase("identity")) &&
           http.getSize() > 0;
}
}

void OtaUpdater::begin(bool enabled, const char* apiToken) {
    // The update task reads apiToken_, so leave it untouched while one runs.
    if (running_.load()) return;
    apiToken_[0] = '\0';
    if (apiToken != nullptr) {
        const size_t length = strnlen(apiToken, sizeof(apiToken_));
        if (length < sizeof(apiToken_)) std::memcpy(apiToken_, apiToken, length + 1);
    }
    if (!enabled || OTA_MANIFEST_URL[0] == '\0') return;
    if (std::strncmp(OTA_MANIFEST_URL, "https://", 8) != 0 ||
        CA_CERT[0] == '\0' || OTA_FIRMWARE_VERSION <= 0) {
        logger_.log(Logger::Level::Error, "OTA: configure HTTPS manifest, CA certificate and firmware version");
        return;
    }
#if OTA_AUTHENTICATED
    if (!validAuthenticatedConfig(apiToken_)) {
        logger_.log(Logger::Level::Error, "OTA: invalid authenticated manifest URL or device token");
        return;
    }
#endif
    enabled_ = true;
}

void OtaUpdater::update(std::uint32_t nowMs, bool networkReady) {
    if (!enabled_ || !networkReady || running_.load() ||
        (attempted_ && nowMs - lastAttemptMs_ < kCheckIntervalMs)) return;

    attempted_ = true;
    lastAttemptMs_ = nowMs;
    running_.store(true);
    if (xTaskCreate(taskEntry, "ota-update", 12288, this, 1, nullptr) != pdPASS) {
        running_.store(false);
        logger_.log(Logger::Level::Error, "OTA: failed to start update task");
    }
}

void OtaUpdater::taskEntry(void* context) {
    auto* updater = static_cast<OtaUpdater*>(context);
    updater->check();
    updater->running_.store(false);
    vTaskDelete(nullptr);
}

void OtaUpdater::check() {
    OtaManifest manifest;
    {
        WiFiClientSecure client;
        HTTPClient http;
        if (!startRequest(http, client, OTA_MANIFEST_URL, apiToken_)) {
            logger_.log(Logger::Level::Error, "OTA: manifest request initialization failed");
            return;
        }
        const int status = http.GET();
        const int size = http.getSize();
        if (status != HTTP_CODE_OK || !hasPlainBody(http) ||
            size > static_cast<int>(kMaxManifestBytes)) {
            logger_.logf(Logger::Level::Error, "OTA", "Manifest request failed or invalid (HTTP %d)", status);
            return;
        }
        char body[kMaxManifestBytes + 1];
        client.setTimeout(kTimeoutMs);
        const std::size_t received = client.readBytes(body, static_cast<std::size_t>(size));
        if (received != static_cast<std::size_t>(size) ||
            !parseOtaManifest(body, received, manifest)) {
            logger_.log(Logger::Level::Error, "OTA: incomplete or invalid manifest");
            return;
        }
    }

    if (manifest.version <= OTA_FIRMWARE_VERSION) {
        logger_.log(Logger::Level::Debug, "OTA: firmware is up to date");
        return;
    }

#if OTA_AUTHENTICATED
    if (!resolveFirmwareURL(manifest)) {
        logger_.log(Logger::Level::Error, "OTA: firmware URL does not match authenticated endpoint");
        return;
    }
#endif
    WiFiClientSecure client;
    HTTPClient http;
    if (!startRequest(http, client, manifest.url, apiToken_)) {
        logger_.log(Logger::Level::Error, "OTA: firmware request initialization failed");
        return;
    }
    const int status = http.GET();
    const int size = http.getSize();
    if (status != HTTP_CODE_OK || !hasPlainBody(http)) {
        logger_.logf(Logger::Level::Error, "OTA", "Firmware request failed or invalid (HTTP %d)", status);
        return;
    }
    if (!Update.begin(static_cast<std::size_t>(size), U_FLASH)) {
        logger_.logf(Logger::Level::Error, "OTA", "Update initialization failed (%u)", Update.getError());
        return;
    }
    if (!Update.setSHA256(manifest.sha256)) {
        logger_.log(Logger::Level::Error, "OTA: unable to configure SHA-256 verification");
        Update.abort();
        return;
    }
    Update.setStreamTimeout(kTimeoutMs);
    if (Update.writeStream(client) != static_cast<std::size_t>(size)) {
        logger_.logf(Logger::Level::Error, "OTA", "Firmware download failed (%u)", Update.getError());
        Update.abort();
        return;
    }
    if (!Update.end()) {
        logger_.logf(Logger::Level::Error, "OTA", "Firmware verification or activation failed (%u)", Update.getError());
        return;
    }
    logger_.log(Logger::Level::Info, "OTA: update installed; restarting");
    delay(100);
    ESP.restart();
}
