#pragma once

#include "DeviceConfig.h"
#include "enrollment/EnrollmentStore.h"

class ConfigManager {
public:
    enum class LoadResult {
        Loaded,
        Defaults,
        Invalid,
        StorageError
    };

    // Missing or invalid data leaves defaults in memory; it is not overwritten.
    LoadResult begin();
    const DeviceConfig& get() const;

    // Updates the in-memory copy only after the complete record is persisted.
    bool save(const DeviceConfig& config);

    const EnrollmentRecord& enrollment() const;
    bool loadEnrollment();
    bool saveEnrollment(const EnrollmentRecord& record);
    bool clearEnrollment();

private:
    DeviceConfig config_;
    EnrollmentRecord enrollment_;
};
