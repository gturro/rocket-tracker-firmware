#include "footer.h"

#include "display/ui/theme/theme.h"

namespace display::ui::components {

void drawFooter(display::Renderer& renderer, display::TextRenderer& text,
                const char* left, const char* right) {
    const int y = dimensions::FooterTop + 2;
    renderer.line(Theme.marginX, dimensions::FooterTop,
                  dimensions::Width - Theme.marginX - 1, dimensions::FooterTop);
    text.draw(Theme.marginX, y, left, Theme.smallFont, TextAlign::Left, 72,
              TextOverflow::Truncate);
    text.draw(dimensions::Width - Theme.marginX, y, right, Theme.smallFont,
              TextAlign::Right, 44, TextOverflow::Truncate);
}

}  // namespace display::ui::components
