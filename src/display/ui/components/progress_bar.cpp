#include "progress_bar.h"

#include "display/ui/theme/theme.h"

#include <algorithm>

namespace display::ui::components {

void drawProgressBar(display::Renderer& renderer, int x, int y, int width,
                     int height, std::uint8_t percentage) {
    const int value = std::min<int>(percentage, 100);
    const int safeHeight = height > 1 ? height : Theme.progressBarHeight;
    renderer.rectangle(x, y, width, safeHeight);
    if (width > 2 && safeHeight > 2) {
        const int fillWidth = ((width - 2) * value) / 100;
        renderer.filledRectangle(x + 1, y + 1, fillWidth, safeHeight - 2);
    }
}

}  // namespace display::ui::components
