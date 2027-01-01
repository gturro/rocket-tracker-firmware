#pragma once

#include "modes/mode.h"

#include <cstddef>

namespace modes {

struct Notification {
    char title[32] = {};
    char message[96] = {};
    char timestamp[16] = {};
    display::ui::Status severity = display::ui::Status::Warning;
};

class NotificationsMode final : public IDisplayMode {
public:
    static constexpr std::size_t Capacity = 4;
    static constexpr std::uint64_t VisibleLifetimeMs = 10000;

    const char* name() const override { return "NOTIFICATION"; }
    bool push(const Notification& notification);
    bool dismiss();
    std::size_t count() const { return count_; }
    std::uint64_t remainingVisibleMs() const;

    void onEnter() override;
    void onExit() override;
    void update(std::uint64_t nowMs) override;
    void render(display::ui::UI& ui) override;
    void handleInput(InputEvent event, std::uint64_t) override;

private:
    Notification queue_[Capacity]{};
    std::size_t count_ = 0;
    bool active_ = false;
    bool hasLastUpdate_ = false;
    std::uint64_t lastUpdateMs_ = 0;
    std::uint64_t visibleElapsedMs_ = 0;
};

}  // namespace modes
