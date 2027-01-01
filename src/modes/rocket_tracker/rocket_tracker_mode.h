#pragma once

#include "modes/mode.h"

namespace modes {

enum class LaunchStatus : std::uint8_t {
    Go,
    Hold,
    Scrub
};

struct RocketTrackerData {
    bool available = false;
    const char* mission = "MISSION";
    const char* vehicle = "VEHICLE";
    std::uint64_t countdownSeconds = 0;
    LaunchStatus status = LaunchStatus::Go;
};

class RocketTrackerMode final : public IDisplayMode {
public:
    const char* name() const override { return "ROCKET"; }
    void setData(const RocketTrackerData& data);
    void onEnter() override {}
    void onExit() override {}
    void update(std::uint64_t) override;
    void render(display::ui::UI& ui) override;
    void handleInput(InputEvent, std::uint64_t) override {}

private:
    RocketTrackerData data_{};
    char countdown_[16] = "--:--";
};

}  // namespace modes
