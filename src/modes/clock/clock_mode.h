#pragma once

#include "modes/mode.h"

namespace modes {

struct ClockData {
    bool available = false;
    std::uint8_t hour = 0;
    std::uint8_t minute = 0;
    std::uint8_t second = 0;
    bool showSeconds = true;
    bool twentyFourHour = true;
    const char* date = "";
};

class ClockMode final : public IDisplayMode {
public:
    const char* name() const override { return "CLOCK"; }
    void setData(const ClockData& data);
    void onEnter() override {}
    void onExit() override {}
    void update(std::uint64_t) override;
    void render(display::ui::UI& ui) override;
    void handleInput(InputEvent event, std::uint64_t) override;

private:
    ClockData data_{};
    char time_[16] = "--:--";
};

}  // namespace modes
