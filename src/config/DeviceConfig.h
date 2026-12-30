#pragma once

#include <stdint.h>

struct DeviceConfig {
    uint8_t brightness = 128;
    bool autoUpdate = true;
    char timezone[65] = "Europe/Madrid";
    char timezoneRule[97] = "CET-1CEST,M3.5.0/2,M10.5.0/3";
    bool time24Hour = false;
    enum class DateFormat : uint8_t { DayMonth, MonthDay, Iso };
    DateFormat dateFormat = DateFormat::DayMonth;
    bool nightEnabled = false;
    uint16_t nightStart = 22 * 60;
    uint16_t nightEnd = 7 * 60;
    uint8_t nightBrightness = 32;
};

bool validDeviceConfig(const DeviceConfig& config);
uint8_t scheduledBrightness(const DeviceConfig& config, int localMinutes, bool clockReady);
