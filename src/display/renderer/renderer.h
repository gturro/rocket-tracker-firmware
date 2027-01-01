#pragma once

#include "display/driver/framebuffer.h"

namespace display {

class Renderer {
public:
    explicit Renderer(Framebuffer& framebuffer) : framebuffer_(framebuffer) {}

    void clear(bool on = false);
    void pixel(int x, int y, bool on = true);
    void line(int x0, int y0, int x1, int y1, bool on = true);
    void rectangle(int x, int y, int width, int height, bool on = true);
    void filledRectangle(int x, int y, int width, int height, bool on = true);
    void circle(int x, int y, int radius, bool on = true);
    void filledCircle(int x, int y, int radius, bool on = true);

private:
    void drawCircle(int x, int y, int radius, bool filled, bool on);

    Framebuffer& framebuffer_;
};

}  // namespace display
