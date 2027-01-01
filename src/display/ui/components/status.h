#pragma once

#include "display/renderer/renderer.h"
#include "display/renderer/text_renderer.h"
#include "display/ui/ui_types.h"

namespace display::ui::components {

const char* statusLabel(Status status);
int drawStatus(display::Renderer& renderer, display::TextRenderer& text,
               int right, int y, Status status);

}  // namespace display::ui::components
