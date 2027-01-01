#include "clock_mode.h"

#include <cstdio>

namespace modes {

void ClockMode::setData(const ClockData& data) { data_ = data; }

void ClockMode::update(std::uint64_t) {
    if (!data_.available) {
        std::snprintf(time_, sizeof(time_), "--:--");
        return;
    }
    int hour = data_.hour % 24;
    const char* suffix = "";
    if (!data_.twentyFourHour) {
        suffix = hour >= 12 ? " PM" : " AM";
        hour %= 12;
        if (hour == 0) hour = 12;
    }
    if (data_.showSeconds) {
        std::snprintf(time_, sizeof(time_), "%02d:%02d:%02d%s", hour,
                      data_.minute % 60, data_.second % 60, suffix);
    } else {
        std::snprintf(time_, sizeof(time_), "%02d:%02d%s", hour,
                      data_.minute % 60, suffix);
    }
}

void ClockMode::render(display::ui::UI& ui) {
    ui.metricLayout("CLOCK", time_,
                    data_.available ? "LOCAL TIME" : "TIME UNAVAILABLE",
                    data_.date ? data_.date : "", "CLOCK", 0, false,
                    data_.available ? display::ui::Status::Ok
                                    : display::ui::Status::Offline);
}

void ClockMode::handleInput(InputEvent event, std::uint64_t) {
    if (event == InputEvent::Select) data_.showSeconds = !data_.showSeconds;
}

}  // namespace modes
