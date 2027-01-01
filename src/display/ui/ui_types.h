#pragma once

#include <cstdint>

namespace display::ui {

struct Rect {
    int x;
    int y;
    int width;
    int height;
};

enum class Status : std::uint8_t {
    Ok,
    Warning,
    Error,
    Offline,
    Running,
    Paused
};

enum class IconId : std::uint8_t {
    Wifi,
    Battery,
    Rocket,
    Sun,
    Cloud,
    Warning,
    Play,
    Pause
};

}  // namespace display::ui
