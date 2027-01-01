#pragma once

#include "modes/mode.h"

namespace modes {

enum class TimerKind : std::uint8_t {
    Countdown,
    Stopwatch
};

class TimerMode final : public IDisplayMode {
public:
    explicit TimerMode(TimerKind kind = TimerKind::Countdown)
        : kind_(kind) {}

    const char* name() const override;
    void setKind(TimerKind kind, std::uint64_t nowMs);
    void setDuration(std::uint64_t durationMs, std::uint64_t nowMs);
    void start(std::uint64_t nowMs);
    void pause(std::uint64_t nowMs);
    void reset(std::uint64_t nowMs);
    bool finished() const { return finishedPending_; }
    bool completed() const { return completed_; }
    bool takeFinished();
    bool running() const { return running_; }
    std::uint64_t valueMs() const { return valueMs_; }

    void onEnter() override {}
    void onExit() override {}
    void update(std::uint64_t nowMs) override;
    void render(display::ui::UI& ui) override;
    void handleInput(InputEvent event, std::uint64_t nowMs) override;

private:
    std::uint64_t elapsedAt(std::uint64_t nowMs) const;

    TimerKind kind_;
    std::uint64_t durationMs_ = 5 * 60 * 1000;
    std::uint64_t baseMs_ = 0;
    std::uint64_t startedAtMs_ = 0;
    std::uint64_t valueMs_ = durationMs_;
    std::uint64_t currentElapsedMs_ = 0;
    bool running_ = false;
    bool completed_ = false;
    bool finishedPending_ = false;
    char formatted_[16] = "05:00";
};

}  // namespace modes
