#include "timer_mode.h"

#include <algorithm>
#include <cstdio>

namespace modes {

const char* TimerMode::name() const {
    return kind_ == TimerKind::Countdown ? "COUNTDOWN" : "STOPWATCH";
}

std::uint64_t TimerMode::elapsedAt(std::uint64_t nowMs) const {
    return baseMs_ + (running_ ? nowMs - startedAtMs_ : 0);
}

void TimerMode::setKind(TimerKind kind, std::uint64_t nowMs) {
    kind_ = kind;
    reset(nowMs);
}

void TimerMode::setDuration(std::uint64_t durationMs, std::uint64_t nowMs) {
    durationMs_ = durationMs;
    reset(nowMs);
}

void TimerMode::start(std::uint64_t nowMs) {
    if (running_) return;
    if (kind_ == TimerKind::Countdown && baseMs_ >= durationMs_) return;
    startedAtMs_ = nowMs;
    running_ = true;
}

void TimerMode::pause(std::uint64_t nowMs) {
    if (!running_) return;
    baseMs_ = elapsedAt(nowMs);
    running_ = false;
    if (kind_ == TimerKind::Countdown && baseMs_ >= durationMs_) {
        baseMs_ = durationMs_;
        completed_ = true;
        finishedPending_ = true;
    }
}

void TimerMode::reset(std::uint64_t) {
    running_ = false;
    baseMs_ = 0;
    completed_ = false;
    finishedPending_ = false;
    currentElapsedMs_ = 0;
    valueMs_ = kind_ == TimerKind::Countdown ? durationMs_ : 0;
}

bool TimerMode::takeFinished() {
    const bool result = finishedPending_;
    finishedPending_ = false;
    return result;
}

void TimerMode::update(std::uint64_t nowMs) {
    const std::uint64_t elapsed = elapsedAt(nowMs);
    currentElapsedMs_ = std::min(elapsed, durationMs_);
    if (kind_ == TimerKind::Countdown) {
        valueMs_ = elapsed >= durationMs_ ? 0 : durationMs_ - elapsed;
        if (running_ && valueMs_ == 0 && !completed_) {
            baseMs_ = durationMs_;
            running_ = false;
            completed_ = true;
            finishedPending_ = true;
        }
    } else {
        valueMs_ = elapsed;
    }
    const std::uint64_t totalSeconds = valueMs_ / 1000;
    const auto minutes = static_cast<unsigned>(totalSeconds / 60);
    const auto seconds = static_cast<unsigned>(totalSeconds % 60);
    std::snprintf(formatted_, sizeof(formatted_), "%02u:%02u", minutes, seconds);
}

void TimerMode::render(display::ui::UI& ui) {
    const auto status = running_ ? display::ui::Status::Running :
                        completed_ ? display::ui::Status::Ok :
                                    display::ui::Status::Paused;
    const std::uint8_t percentage =
        kind_ == TimerKind::Countdown && durationMs_ > 0
            ? static_cast<std::uint8_t>(std::min<std::uint64_t>(
                  100, currentElapsedMs_ * 100 / durationMs_))
            : 0;
    ui.metricLayout(name(), formatted_,
                    running_ ? "RUNNING" : completed_ ? "COMPLETE" : "READY",
                    running_ ? "SELECT: PAUSE" :
                    completed_ ? "SELECT: RESTART" : "SELECT: START",
                    kind_ == TimerKind::Countdown ? "COUNTDOWN" : "STOPWATCH",
                    percentage, kind_ == TimerKind::Countdown, status);
}

void TimerMode::handleInput(InputEvent event, std::uint64_t nowMs) {
    if (event == InputEvent::Select) {
        if (running_) pause(nowMs);
        else {
            if (completed_) reset(nowMs);
            start(nowMs);
        }
    } else if (event == InputEvent::Back) {
        reset(nowMs);
    }
}

}  // namespace modes
