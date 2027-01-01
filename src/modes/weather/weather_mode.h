#pragma once

#include "modes/mode.h"

namespace modes {

enum class WeatherCondition : std::uint8_t {
    Clear,
    Cloudy,
    Unknown
};

struct WeatherData {
    bool available = false;
    bool stale = false;
    int temperature = 0;
    int high = 0;
    int low = 0;
    WeatherCondition condition = WeatherCondition::Unknown;
    const char* location = "";
};

class WeatherMode final : public IDisplayMode {
public:
    const char* name() const override { return "WEATHER"; }
    void setData(const WeatherData& data);
    void onEnter() override {}
    void onExit() override {}
    void update(std::uint64_t) override;
    void render(display::ui::UI& ui) override;
    void handleInput(InputEvent, std::uint64_t) override {}

private:
    WeatherData data_{};
    char temperature_[16] = "--";
    char range_[32] = "";
};

}  // namespace modes
