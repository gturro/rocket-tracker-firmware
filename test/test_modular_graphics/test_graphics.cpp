#include "display/renderer/graphics_renderer.h"

#include <cassert>
#include <climits>

int main() {
    display::Framebuffer frame;
    display::Renderer renderer(frame);
    display::GraphicsRenderer graphics(renderer);
    const std::uint8_t bitmap[] = {0x80, 0x80, 0x40, 0x00};

    assert(!graphics.drawBitmap(0, 0, nullptr, 4, 9, 2));
    assert(!graphics.drawBitmap(0, 0, bitmap, 3, 9, 2));
    assert(!graphics.drawBitmap(0, 0, bitmap, 4, 0, 2));
    assert(!graphics.drawBitmap(0, 0, bitmap, 4, INT_MAX, INT_MAX));
    assert(graphics.drawBitmap(0, 0, bitmap, sizeof(bitmap), 9, 2));
    assert(frame.getPixel(0, 0) && frame.getPixel(8, 0));
    assert(frame.getPixel(1, 1) && !frame.getPixel(1, 0));

    renderer.clear(true);
    assert(graphics.drawBitmap(-1, -1, bitmap, sizeof(bitmap), 9, 2, false));
    assert(frame.getPixel(0, 0));
    assert(!frame.getPixel(1, 0));
    assert(frame.getPixel(8, 0));
}
