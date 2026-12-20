#pragma once

#include <stdint.h>

// Non-secret local preferences only. Transport and identity contracts are TBD.
struct DeviceConfig {
    uint8_t brightness = 128;
    bool autoUpdate = true;
};
