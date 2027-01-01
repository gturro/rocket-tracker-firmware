#pragma once

#include "renderer.h"

#include <cstddef>
#include <cstdint>

namespace display {

class GraphicsRenderer {
public:
    explicit GraphicsRenderer(Renderer& renderer) : renderer_(renderer) {}

    // Bitmap rows are byte-aligned, with the leftmost pixel in bit 7.
    bool drawBitmap(int x, int y, const std::uint8_t* bitmap, std::size_t size,
                    int width, int height, bool transparent = true);

private:
    Renderer& renderer_;
};

}  // namespace display
