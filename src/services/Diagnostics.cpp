#include "Diagnostics.h"

#include <Arduino.h>
#include <stdint.h>

void Diagnostics::begin() {
    lastMillis_ = millis();
    uptimeMs_ = 0;
    errors_ = 0;
    started_ = true;
}

void Diagnostics::update() {
    if (!started_) {
        return;
    }
    const uint32_t now = millis();
    uptimeMs_ += static_cast<uint32_t>(now - lastMillis_);
    lastMillis_ = now;
}

void Diagnostics::recordError() {
    if (errors_ != UINT32_MAX) {
        ++errors_;
    }
}

Diagnostics::Snapshot Diagnostics::snapshot() const {
    return {uptimeMs_, ESP.getFreeHeap(), errors_};
}
