#pragma once

#include "display/renderer/graphics_renderer.h"
#include "display/ui/ui_types.h"

namespace display::ui::components {

bool drawIcon(display::GraphicsRenderer& graphics, int x, int y, IconId id);
const std::uint8_t* iconBitmap(IconId id);

}  // namespace display::ui::components
