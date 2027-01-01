#pragma once

#include "display/renderer/text_renderer.h"
#include "display/ui/ui_types.h"

namespace display::ui::components {

void drawHeader(display::Renderer& renderer, display::TextRenderer& text,
                const char* title, Status status);

}  // namespace display::ui::components
