#include "display/renderer/renderer.h"

#include <cassert>
#include <climits>

int main() {
    display::Framebuffer frame;
    display::Renderer renderer(frame);

    renderer.line(-20, 3, 140, 3);
    for (int x = 0; x < frame.Width; ++x) assert(frame.getPixel(x, 3));
    renderer.line(INT_MIN, 0, INT_MAX, 0);
    assert(frame.getPixel(0, 0) && frame.getPixel(127, 0));
    renderer.line(-10, -10, -1, -1);
    assert(!frame.getPixel(0, 1));
    renderer.line(1, 1, 3, 3);
    assert(frame.getPixel(1, 1) && frame.getPixel(2, 2) && frame.getPixel(3, 3));

    renderer.clear();
    renderer.rectangle(-1, -1, 4, 4);
    assert(frame.getPixel(2, 0) && frame.getPixel(0, 2));
    assert(!frame.getPixel(0, 0) && !frame.getPixel(3, 2));
    renderer.filledRectangle(126, 62, INT_MAX, INT_MAX);
    assert(frame.getPixel(126, 62) && frame.getPixel(127, 63));
    renderer.filledRectangle(126, 62, 1, 1, false);
    assert(!frame.getPixel(126, 62));

    renderer.clear();
    renderer.circle(10, 10, 2);
    assert(frame.getPixel(8, 10) && frame.getPixel(12, 10));
    assert(frame.getPixel(10, 8) && frame.getPixel(10, 12));
    assert(!frame.getPixel(10, 10));
    renderer.filledCircle(10, 10, 1);
    assert(frame.getPixel(10, 10) && frame.getPixel(11, 10));
    renderer.circle(0, 0, -1);
    renderer.circle(0, 0, 0);
    assert(frame.getPixel(0, 0));
    renderer.clear();
    renderer.filledCircle(-INT_MAX, 0, INT_MAX);
    assert(frame.getPixel(0, 0));
    assert(!frame.getPixel(0, 1));
}
