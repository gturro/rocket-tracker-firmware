#pragma once

#include <atomic>
#include <cstdint>

class Logger;

class OtaUpdater {
public:
    explicit OtaUpdater(const Logger& logger) : logger_(logger) {}
    void begin(bool enabled);
    void update(std::uint32_t nowMs, bool networkReady);

private:
    static void taskEntry(void* context);
    void check();

    const Logger& logger_;
    std::atomic<bool> running_{false};
    std::uint32_t lastAttemptMs_ = 0;
    bool enabled_ = false;
    bool attempted_ = false;
};
