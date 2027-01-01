#pragma once

#include "display/renderer/text_renderer.h"
#include "display/ui/ui_types.h"

namespace display::ui::components {

int drawText(display::TextRenderer& renderer, int x, int y, const char* value,
             FontId fontId, TextAlign align = TextAlign::Left, int maxWidth = -1,
             TextOverflow overflow = TextOverflow::Clip);
int wrapText(display::TextRenderer& renderer, const Rect& area, const char* value,
             FontId fontId, int maxLines);

}  // namespace display::ui::components
