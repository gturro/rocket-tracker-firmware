#include "header.h"

#include "status.h"
#include "display/ui/theme/theme.h"

namespace display::ui::components {

void drawHeader(display::Renderer& renderer, display::TextRenderer& text,
                const char* title, Status status) {
    const int y = Theme.marginY;
    text.draw(Theme.marginX, y, title, Theme.bodyFont, TextAlign::Left,
              92, TextOverflow::Truncate);
    drawStatus(renderer, text, dimensions::Width - Theme.marginX - 1, y, status);
    renderer.line(Theme.marginX, dimensions::SeparatorY,
                  dimensions::Width - Theme.marginX - 1, dimensions::SeparatorY);
}

}  // namespace display::ui::components
