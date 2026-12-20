#pragma once

#include <stdint.h>

class Diagnostics {
public:
    struct Snapshot {
        uint64_t uptimeMs;
        uint32_t freeHeapBytes;
        uint32_t errors;
    };

    void begin();
    // Call at least once per 32-bit millis() wrap (about 49 days).
    void update();
    void recordError();
    // Uptime is measured from begin() and refreshed by update().
    Snapshot snapshot() const;

private:
    uint32_t lastMillis_ = 0;
    uint64_t uptimeMs_ = 0;
    uint32_t errors_ = 0;
    bool started_ = false;
};
