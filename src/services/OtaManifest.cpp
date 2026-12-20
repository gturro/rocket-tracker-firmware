#include "OtaManifest.h"

#include <ArduinoJson.h>
#include <cstring>

bool parseOtaManifest(const char* body, std::size_t length, OtaManifest& manifest) {
    JsonDocument document;
    if (deserializeJson(document, body, length)) return false;

    JsonVariantConst version = document["version"];
    JsonString url = document["url"].as<JsonString>();
    JsonString sha256 = document["sha256"].as<JsonString>();
    if (!version.is<std::uint32_t>() || version.as<std::uint32_t>() == 0 ||
        url.isNull() || url.size() <= 8 || url.size() >= sizeof(manifest.url) ||
        std::strlen(url.c_str()) != url.size() ||
        std::strncmp(url.c_str(), "https://", 8) != 0 ||
        sha256.isNull() || sha256.size() != 64 ||
        std::strlen(sha256.c_str()) != sha256.size()) {
        return false;
    }
    for (std::size_t i = 0; i < sha256.size(); ++i) {
        const char c = sha256.c_str()[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
              (c >= 'A' && c <= 'F'))) return false;
    }
    manifest.version = version.as<std::uint32_t>();
    std::memcpy(manifest.url, url.c_str(), url.size() + 1);
    std::memcpy(manifest.sha256, sha256.c_str(), sha256.size() + 1);
    return true;
}
