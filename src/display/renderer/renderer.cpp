#include "renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>

namespace display {
namespace {

bool clipEdge(double p, double q, double& first, double& last) {
    if (p == 0) return q >= 0;
    const double ratio = q / p;
    if (p < 0) {
        if (ratio > last) return false;
        first = std::max(first, ratio);
    } else {
        if (ratio < first) return false;
        last = std::min(last, ratio);
    }
    return true;
}

bool clipLine(int& x0, int& y0, int& x1, int& y1) {
    const double dx = static_cast<double>(x1) - x0;
    const double dy = static_cast<double>(y1) - y0;
    double first = 0;
    double last = 1;
    if (!clipEdge(-dx, x0, first, last) ||
        !clipEdge(dx, Framebuffer::Width - 1.0 - x0, first, last) ||
        !clipEdge(-dy, y0, first, last) ||
        !clipEdge(dy, Framebuffer::Height - 1.0 - y0, first, last)) return false;
    const int left = x0;
    const int top = y0;
    x0 = std::clamp(static_cast<int>(std::lround(left + first * dx)), 0, Framebuffer::Width - 1);
    y0 = std::clamp(static_cast<int>(std::lround(top + first * dy)), 0, Framebuffer::Height - 1);
    x1 = std::clamp(static_cast<int>(std::lround(left + last * dx)), 0, Framebuffer::Width - 1);
    y1 = std::clamp(static_cast<int>(std::lround(top + last * dy)), 0, Framebuffer::Height - 1);
    return true;
}

}  // namespace

void Renderer::clear(bool on) {
    framebuffer_.clear(on);
}

void Renderer::pixel(int x, int y, bool on) {
    framebuffer_.setPixel(x, y, on);
}

void Renderer::line(int x0, int y0, int x1, int y1, bool on) {
    if (!clipLine(x0, y0, x1, y1)) return;
    const int dx = std::abs(x1 - x0);
    const int dy = -std::abs(y1 - y0);
    const int stepX = x0 < x1 ? 1 : -1;
    const int stepY = y0 < y1 ? 1 : -1;
    int error = dx + dy;
    while (true) {
        pixel(x0, y0, on);
        if (x0 == x1 && y0 == y1) break;
        const int doubled = 2 * error;
        if (doubled >= dy) {
            error += dy;
            x0 += stepX;
        }
        if (doubled <= dx) {
            error += dx;
            y0 += stepY;
        }
    }
}

void Renderer::rectangle(int x, int y, int width, int height, bool on) {
    if (width <= 0 || height <= 0) return;
    const auto right = static_cast<std::int64_t>(x) + width - 1;
    const auto bottom = static_cast<std::int64_t>(y) + height - 1;
    const auto leftClipped = std::max<std::int64_t>(x, 0);
    const auto rightClipped = std::min<std::int64_t>(right, Framebuffer::Width - 1);
    const auto topClipped = std::max<std::int64_t>(y, 0);
    const auto bottomClipped = std::min<std::int64_t>(bottom, Framebuffer::Height - 1);
    for (auto column = leftClipped; column <= rightClipped; ++column) {
        if (y >= 0 && y < Framebuffer::Height) pixel(static_cast<int>(column), y, on);
        if (bottom >= 0 && bottom < Framebuffer::Height) pixel(static_cast<int>(column), static_cast<int>(bottom), on);
    }
    for (auto row = topClipped; row <= bottomClipped; ++row) {
        if (x >= 0 && x < Framebuffer::Width) pixel(x, static_cast<int>(row), on);
        if (right >= 0 && right < Framebuffer::Width) pixel(static_cast<int>(right), static_cast<int>(row), on);
    }
}

void Renderer::filledRectangle(int x, int y, int width, int height, bool on) {
    if (width <= 0 || height <= 0) return;
    const auto right = std::min<std::int64_t>(Framebuffer::Width, static_cast<std::int64_t>(x) + width);
    const auto bottom = std::min<std::int64_t>(Framebuffer::Height, static_cast<std::int64_t>(y) + height);
    for (int row = std::max(y, 0); row < bottom; ++row) {
        for (int column = std::max(x, 0); column < right; ++column) pixel(column, row, on);
    }
}

void Renderer::circle(int x, int y, int radius, bool on) {
    drawCircle(x, y, radius, false, on);
}

void Renderer::filledCircle(int x, int y, int radius, bool on) {
    drawCircle(x, y, radius, true, on);
}

void Renderer::drawCircle(int x, int y, int radius, bool filled, bool on) {
    if (radius < 0) return;
    const auto left = std::max<std::int64_t>(0, static_cast<std::int64_t>(x) - radius);
    const auto right = std::min<std::int64_t>(Framebuffer::Width - 1, static_cast<std::int64_t>(x) + radius);
    const auto top = std::max<std::int64_t>(0, static_cast<std::int64_t>(y) - radius);
    const auto bottom = std::min<std::int64_t>(Framebuffer::Height - 1, static_cast<std::int64_t>(y) + radius);
    const auto outer = static_cast<std::uint64_t>(radius) * radius;
    const auto inner = radius > 0 ? static_cast<std::uint64_t>(radius - 1) * (radius - 1) : 0;
    for (auto row = top; row <= bottom; ++row) {
        for (auto column = left; column <= right; ++column) {
            const auto dx = static_cast<std::uint64_t>(std::abs(column - x));
            const auto dy = static_cast<std::uint64_t>(std::abs(row - y));
            const std::uint64_t distance = dx * dx + dy * dy;
            if (distance <= outer && (filled || radius == 0 || distance > inner)) {
                pixel(static_cast<int>(column), static_cast<int>(row), on);
            }
        }
    }
}

}  // namespace display
