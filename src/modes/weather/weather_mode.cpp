#include "weather_mode.h"

#include <cstdio>

namespace modes {

void WeatherMode::setData(const WeatherData& data) { data_ = data; }

void WeatherMode::update(std::uint64_t) {
    if (!data_.available) {
        std::snprintf(temperature_, sizeof(temperature_), "-- C");
        range_[0] = '\0';
        return;
    }
    std::snprintf(temperature_, sizeof(temperature_), "%d C", data_.temperature);
    std::snprintf(range_, sizeof(range_), "HIGH %d  LOW %d", data_.high, data_.low);
}

void WeatherMode::render(display::ui::UI& ui) {
    const auto status = !data_.available ? display::ui::Status::Offline :
                        data_.stale ? display::ui::Status::Warning :
                                      display::ui::Status::Ok;
    const auto area = ui.metricLayout("WEATHER", temperature_,
                                      data_.available ? data_.location : "NO DATA",
                                      range_, data_.stale ? "STALE" : "", 0, false,
                                      status);
    if (data_.available) {
        ui.icon(area.x + area.width - 9, area.y + 3,
                data_.condition == WeatherCondition::Clear
                    ? display::ui::IconId::Sun
                    : display::ui::IconId::Cloud);
    }
}

}  // namespace modes
