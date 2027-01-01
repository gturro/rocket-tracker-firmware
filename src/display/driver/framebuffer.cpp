#include "framebuffer.h"

#include <algorithm>
#include <cstring>

namespace display {

void Framebuffer::clear(bool on) {
    std::memset(pixels_, on ? 0xff : 0, Size);
}

void Framebuffer::setPixel(int x, int y, bool on) {
    if (x < 0 || x >= Width || y < 0 || y >= Height) return;
    const std::size_t index = static_cast<std::size_t>(y / 8 * Width + x);
    const auto mask = static_cast<std::uint8_t>(1u << (y % 8));
    if (on) {
        pixels_[index] |= mask;
    } else {
        pixels_[index] &= static_cast<std::uint8_t>(~mask);
    }
}

bool Framebuffer::getPixel(int x, int y) const {
    if (x < 0 || x >= Width || y < 0 || y >= Height) return false;
    const std::size_t index = static_cast<std::size_t>(y / 8 * Width + x);
    return (pixels_[index] & (1u << (y % 8))) != 0;
}

void Framebuffer::clearRegion(int x, int y, int width, int height) {
    if (width <= 0 || height <= 0) return;
    const auto right = std::min<std::int64_t>(Width, static_cast<std::int64_t>(x) + width);
    const auto bottom = std::min<std::int64_t>(Height, static_cast<std::int64_t>(y) + height);
    for (int row = std::max(y, 0); row < bottom; ++row) {
        for (int column = std::max(x, 0); column < right; ++column) {
            setPixel(column, row, false);
        }
    }
}

}  // namespace display
