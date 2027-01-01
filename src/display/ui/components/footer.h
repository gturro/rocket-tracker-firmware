#pragma once

#include "display/renderer/renderer.h"
#include "display/renderer/text_renderer.h"

namespace display::ui::components {

void drawFooter(display::Renderer& renderer, display::TextRenderer& text,
                const char* left, const char* right);

}  // namespace display::ui::components
