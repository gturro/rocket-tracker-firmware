#include "ConfigManager.h"

#include "enrollment/EnrollmentStore.h"

#include <Preferences.h>
#include <cstring>
#include <stddef.h>
#include <stdint.h>

namespace {
constexpr char kNamespace[] = "device";
constexpr char kKey[] = "preferences";
constexpr size_t kLegacyRecordSize = 5;
constexpr uint8_t kMagic = 0xD1;
constexpr uint8_t kLegacyVersion = 1;
constexpr uint8_t kVersion = 2;
constexpr size_t kRecordSize = 2 + 2 + 65 + 97 + 1 + 1 + 1 + 2 + 2 + 1 + 1;

uint8_t checksum(const uint8_t* record, size_t size) {
    uint8_t value = 0xA5;
    for (size_t i = 0; i + 1 < size; ++i) value ^= record[i];
    return value;
}

bool validText(const char* text, size_t capacity, bool zoneName) {
    const size_t length = strnlen(text, capacity);
    if (length == 0 || length == capacity) return false;
    for (size_t i = 0; i < length; ++i) {
        const char c = text[i];
        const bool alphaNumeric = (c >= 'A' && c <= 'Z') ||
                                  (c >= 'a' && c <= 'z') ||
                                  (c >= '0' && c <= '9');
        if (!alphaNumeric && c != '/' && c != '_' && c != '-' && c != '+' &&
            (zoneName || (c != ',' && c != '.' && c != ':' && c != '<' && c != '>')))
            return false;
    }
    return true;
}
}

bool validDeviceConfig(const DeviceConfig& config) {
    return validText(config.timezone, sizeof(config.timezone), true) &&
           validText(config.timezoneRule, sizeof(config.timezoneRule), false) &&
           (config.dateFormat == DeviceConfig::DateFormat::DayMonth ||
            config.dateFormat == DeviceConfig::DateFormat::MonthDay ||
            config.dateFormat == DeviceConfig::DateFormat::Iso) &&
           config.nightStart < 1440 && config.nightEnd < 1440 &&
           config.nightStart != config.nightEnd;
}

uint8_t scheduledBrightness(const DeviceConfig& config, int localMinutes, bool clockReady) {
    if (!config.nightEnabled || !clockReady || localMinutes < 0 || localMinutes >= 1440)
        return config.brightness;
    const bool night = config.nightStart < config.nightEnd
        ? localMinutes >= config.nightStart && localMinutes < config.nightEnd
        : localMinutes >= config.nightStart || localMinutes < config.nightEnd;
    return night ? config.nightBrightness : config.brightness;
}

ConfigManager::LoadResult ConfigManager::begin() {
    config_ = DeviceConfig{};
    enrollment_ = EnrollmentRecord{};
    loadEnrollment();
    Preferences preferences;
    if (!preferences.begin(kNamespace, false)) {
        return LoadResult::StorageError;
    }

    if (!preferences.isKey(kKey)) {
        preferences.end();
        return LoadResult::Defaults;
    }

    uint8_t record[kRecordSize] = {};
    const size_t length = preferences.getBytesLength(kKey);
    const bool read = (length == kLegacyRecordSize || length == sizeof(record)) &&
        preferences.getBytes(kKey, record, length) == length;
    preferences.end();
    if (!read || record[0] != kMagic || record[length - 1] != checksum(record, length) ||
        record[3] > 1) {
        return LoadResult::Invalid;
    }
    config_.brightness = record[2];
    config_.autoUpdate = record[3] != 0;
    if (length == kLegacyRecordSize && record[1] == kLegacyVersion) return LoadResult::Loaded;
    if (length != sizeof(record) || record[1] != kVersion) {
        config_ = DeviceConfig{};
        return LoadResult::Invalid;
    }
    size_t offset = 4;
    std::memcpy(config_.timezone, record + offset, sizeof(config_.timezone));
    offset += sizeof(config_.timezone);
    std::memcpy(config_.timezoneRule, record + offset, sizeof(config_.timezoneRule));
    offset += sizeof(config_.timezoneRule);
    const uint8_t timeFormat = record[offset++];
    config_.dateFormat = static_cast<DeviceConfig::DateFormat>(record[offset++]);
    const uint8_t nightEnabled = record[offset++];
    config_.nightStart = record[offset++];
    config_.nightStart |= static_cast<uint16_t>(record[offset++]) << 8;
    config_.nightEnd = record[offset++];
    config_.nightEnd |= static_cast<uint16_t>(record[offset++]) << 8;
    config_.nightBrightness = record[offset++];
    config_.time24Hour = timeFormat != 0;
    config_.nightEnabled = nightEnabled != 0;
    if (timeFormat > 1 || nightEnabled > 1 || !validDeviceConfig(config_)) {
        config_ = DeviceConfig{};
        return LoadResult::Invalid;
    }
    return LoadResult::Loaded;
}

const DeviceConfig& ConfigManager::get() const {
    return config_;
}

const EnrollmentRecord& ConfigManager::enrollment() const {
    return enrollment_;
}

bool ConfigManager::loadEnrollment() {
    enrollment_ = EnrollmentRecord{};
    return loadEnrollmentRecord(enrollment_);
}

bool ConfigManager::saveEnrollment(const EnrollmentRecord& record) {
    if (!saveEnrollmentRecord(record)) return false;
    enrollment_ = record;
    return true;
}

bool ConfigManager::clearEnrollment() {
    if (!clearEnrollmentRecord()) return false;
    enrollment_ = EnrollmentRecord{};
    return true;
}

bool ConfigManager::save(const DeviceConfig& config) {
    if (!validDeviceConfig(config)) return false;
    uint8_t record[kRecordSize] = {};
    record[0] = kMagic;
    record[1] = kVersion;
    record[2] = config.brightness;
    record[3] = static_cast<uint8_t>(config.autoUpdate);
    size_t offset = 4;
    std::memcpy(record + offset, config.timezone, sizeof(config.timezone));
    offset += sizeof(config.timezone);
    std::memcpy(record + offset, config.timezoneRule, sizeof(config.timezoneRule));
    offset += sizeof(config.timezoneRule);
    record[offset++] = static_cast<uint8_t>(config.time24Hour);
    record[offset++] = static_cast<uint8_t>(config.dateFormat);
    record[offset++] = static_cast<uint8_t>(config.nightEnabled);
    record[offset++] = static_cast<uint8_t>(config.nightStart);
    record[offset++] = static_cast<uint8_t>(config.nightStart >> 8);
    record[offset++] = static_cast<uint8_t>(config.nightEnd);
    record[offset++] = static_cast<uint8_t>(config.nightEnd >> 8);
    record[offset++] = config.nightBrightness;
    record[offset] = checksum(record, sizeof(record));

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
