#include "rocket_tracker_mode.h"

#include <cstdio>

namespace modes {
namespace {

display::ui::Status uiStatus(LaunchStatus status) {
    switch (status) {
        case LaunchStatus::Scrub: return display::ui::Status::Error;
        case LaunchStatus::Hold: return display::ui::Status::Warning;
        default: return display::ui::Status::Ok;
    }
}

const char* label(LaunchStatus status) {
    switch (status) {
        case LaunchStatus::Scrub: return "SCRUB";
        case LaunchStatus::Hold: return "HOLD";
        default: return "GO";
    }
}

}  // namespace

void RocketTrackerMode::setData(const RocketTrackerData& data) { data_ = data; }

void RocketTrackerMode::update(std::uint64_t) {
    const auto minutes = static_cast<unsigned>(data_.countdownSeconds / 60);
    const auto seconds = static_cast<unsigned>(data_.countdownSeconds % 60);
    std::snprintf(countdown_, sizeof(countdown_), data_.available ? "%02u:%02u"
                                                                  : "--:--",
                  minutes, seconds);
}

void RocketTrackerMode::render(display::ui::UI& ui) {
    const char* mission = data_.mission ? data_.mission : "MISSION";
    const char* vehicle = data_.vehicle ? data_.vehicle : "VEHICLE";
    const auto status = data_.available ? uiStatus(data_.status)
                                        : display::ui::Status::Offline;
    ui.metricLayout("ROCKET", countdown_, vehicle, mission,
                    data_.available ? label(data_.status) : "NO DATA",
                    0, false, status);
}

}  // namespace modes
