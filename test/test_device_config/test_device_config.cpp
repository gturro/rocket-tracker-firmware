#include "config/ConfigManager.h"
#include <Preferences.h>
#include <cassert>
#include <cstring>

bool loadEnrollmentRecord(EnrollmentRecord&) { return false; }
bool saveEnrollmentRecord(const EnrollmentRecord&) { return false; }
bool clearEnrollmentRecord() { return false; }

int main() {
    Preferences::record.clear();
    ConfigManager manager;
    assert(manager.begin() == ConfigManager::LoadResult::Defaults);

    DeviceConfig config = manager.get();
    config.brightness = 200;
    config.time24Hour = true;
    config.dateFormat = DeviceConfig::DateFormat::Iso;
    config.nightEnabled = true;
    config.nightStart = 22 * 60;
    config.nightEnd = 7 * 60;
    config.nightBrightness = 10;
    assert(scheduledBrightness(config, 21 * 60 + 59, true) == 200);
    assert(scheduledBrightness(config, 22 * 60, true) == 10);
    assert(scheduledBrightness(config, 6 * 60 + 59, true) == 10);
    assert(scheduledBrightness(config, 7 * 60, true) == 200);
    assert(scheduledBrightness(config, 23 * 60, false) == 200);
    assert(manager.save(config));

    ConfigManager reloaded;
    assert(reloaded.begin() == ConfigManager::LoadResult::Loaded);
    assert(reloaded.get().brightness == 200 && reloaded.get().time24Hour);
    assert(reloaded.get().dateFormat == DeviceConfig::DateFormat::Iso);
    assert(reloaded.get().nightEnabled && reloaded.get().nightBrightness == 10);
    assert(std::strcmp(reloaded.get().timezone, "Europe/Madrid") == 0);

    config.nightEnd = config.nightStart;
    assert(!manager.save(config));
    Preferences::failWrite = true;
    config.nightEnd = 7 * 60;
    config.brightness = 1;
    assert(!manager.save(config) && manager.get().brightness == 200);
    Preferences::failWrite = false;

    Preferences::record = {0xD1, 1, 123, 1, 0};
    Preferences::record[4] = 0xD1 ^ 1 ^ 123 ^ 1 ^ 0xA5;
    assert(reloaded.begin() == ConfigManager::LoadResult::Loaded);
    assert(reloaded.get().brightness == 123 && !reloaded.get().time24Hour);
    assert(reloaded.save(reloaded.get()));
    assert(reloaded.begin() == ConfigManager::LoadResult::Loaded);
    Preferences::record.back() ^= 1;
    assert(reloaded.begin() == ConfigManager::LoadResult::Invalid);
}
