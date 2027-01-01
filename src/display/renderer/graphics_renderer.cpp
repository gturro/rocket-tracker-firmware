#include "graphics_renderer.h"

#include <algorithm>
#include <limits>

namespace display {

bool GraphicsRenderer::drawBitmap(int x, int y, const std::uint8_t* bitmap,
                                  std::size_t size, int width, int height,
                                  bool transparent) {
    if (!bitmap || width <= 0 || height <= 0) return false;
    const std::size_t stride = (static_cast<std::size_t>(width) + 7) / 8;
    if (static_cast<std::size_t>(height) > std::numeric_limits<std::size_t>::max() / stride ||
        size < stride * static_cast<std::size_t>(height)) return false;

    const auto left = std::max<std::int64_t>(0, x);
    const auto top = std::max<std::int64_t>(0, y);
    const auto right = std::min<std::int64_t>(Framebuffer::Width, static_cast<std::int64_t>(x) + width);
    const auto bottom = std::min<std::int64_t>(Framebuffer::Height, static_cast<std::int64_t>(y) + height);
    for (auto row = top; row < bottom; ++row) {
        for (auto column = left; column < right; ++column) {
            const auto bitmapX = static_cast<std::size_t>(column - x);
            const auto bitmapY = static_cast<std::size_t>(row - y);
            const bool on = (bitmap[bitmapY * stride + bitmapX / 8] &
                             (0x80u >> (bitmapX % 8))) != 0;
            if (on || !transparent) {
                renderer_.pixel(static_cast<int>(column), static_cast<int>(row), on);
            }
        }
    }
    return true;
}

}  // namespace display
