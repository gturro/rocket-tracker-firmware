#include "display/driver/framebuffer.h"

#include <cassert>
#include <climits>

int main() {
    display::Framebuffer frame;
    assert(display::Framebuffer::Size == 1024);
    assert(!frame.getPixel(0, 0));
    frame.setPixel(0, 0);
    frame.setPixel(0, 7);
    frame.setPixel(0, 8);
    frame.setPixel(127, 63);
    assert(frame.data()[0] == 0x81);
    assert(frame.data()[128] == 0x01);
    assert(frame.data()[1023] == 0x80);
    assert(frame.getPixel(127, 63));
    frame.setPixel(-1, 0);
    frame.setPixel(128, 0);
    frame.setPixel(0, -1);
    frame.setPixel(0, 64);
    assert(!frame.getPixel(-1, 0));
    assert(!frame.getPixel(0, 64));
    frame.setPixel(0, 7, false);
    assert(frame.data()[0] == 0x01);

    frame.clear(true);
    frame.clearRegion(-2, -2, 4, 4);
    assert(!frame.getPixel(0, 0));
    assert(!frame.getPixel(1, 1));
    assert(frame.getPixel(2, 1));
    frame.clearRegion(127, 63, INT_MAX, INT_MAX);
    assert(!frame.getPixel(127, 63));
    frame.clearRegion(INT_MIN, INT_MIN, INT_MAX, INT_MAX);
    assert(frame.getPixel(2, 2));
    frame.clearRegion(2, 2, 0, 10);
    assert(frame.getPixel(2, 2));
    frame.clear();
    for (std::size_t i = 0; i < frame.Size; ++i) assert(frame.data()[i] == 0);
}
