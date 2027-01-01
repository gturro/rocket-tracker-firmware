#pragma once

#include "display/renderer/renderer.h"

namespace display::ui::components {

void drawProgressBar(display::Renderer& renderer, int x, int y, int width,
                     int height, std::uint8_t percentage);

}  // namespace display::ui::components
