#include "ConfigManager.h"

#include <Preferences.h>
#include <nvs_flash.h>
#include <stddef.h>
#include <stdint.h>

namespace {
constexpr char kNamespace[] = "device";
constexpr char kKey[] = "preferences";
constexpr size_t kRecordSize = 5;
constexpr uint8_t kMagic = 0xD1;
constexpr uint8_t kVersion = 1;

uint8_t checksum(const uint8_t* record) {
    return record[0] ^ record[1] ^ record[2] ^ record[3] ^ 0xA5;
}
}

ConfigManager::LoadResult ConfigManager::begin() {
    config_ = DeviceConfig{};
    Preferences preferences;
    if (!preferences.begin(kNamespace, false)) {
        return LoadResult::StorageError;
    }

    if (!preferences.isKey(kKey)) {
        preferences.end();
        return LoadResult::Defaults;
    }

    uint8_t record[kRecordSize] = {};
    const bool valid = preferences.getBytesLength(kKey) == sizeof(record) &&
        preferences.getBytes(kKey, record, sizeof(record)) == sizeof(record) &&
        record[0] == kMagic && record[1] == kVersion && record[3] <= 1 &&
        record[4] == checksum(record);
    preferences.end();
    if (!valid) {
        return LoadResult::Invalid;
    }

    config_.brightness = record[2];
    config_.autoUpdate = record[3] != 0;
    return LoadResult::Loaded;
}

const DeviceConfig& ConfigManager::get() const {
    return config_;
}

bool ConfigManager::save(const DeviceConfig& config) {
    uint8_t record[kRecordSize] = {
        kMagic, kVersion, config.brightness,
        static_cast<uint8_t>(config.autoUpdate), 0
    };
    record[4] = checksum(record);

    Preferences preferences;
    if (!preferences.begin(kNamespace, false)) {
        return false;
    }
    const bool saved = preferences.putBytes(kKey, record, sizeof(record)) == sizeof(record);
    preferences.end();
    if (saved) {
        config_ = config;
    }
    return saved;
}

bool ConfigManager::eraseStorage() {
    return nvs_flash_erase() == ESP_OK;
}
