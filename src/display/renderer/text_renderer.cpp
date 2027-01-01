#include "text_renderer.h"

#include <algorithm>
#include <cstddef>
#include <cstring>

namespace display {
namespace {

int glyphAdvance(const ui::Font& value) {
    return (value.width + value.spacing) * value.scale;
}

void drawGlyph(Renderer& renderer, int x, int y, const ui::Font& value,
               const ui::Glyph& glyph, int clipRight) {
    for (std::size_t row = 0; row < value.height; ++row) {
        for (std::size_t column = 0; column < value.width; ++column) {
            if ((glyph.rows[row] & (1u << (value.width - 1 - column))) == 0) continue;
            for (int scaleY = 0; scaleY < value.scale; ++scaleY) {
                for (int scaleX = 0; scaleX < value.scale; ++scaleX) {
                    const int pixelX = x + static_cast<int>(column) * value.scale + scaleX;
                    if (clipRight < 0 || pixelX < clipRight) {
                        renderer.pixel(pixelX,
                                       y + static_cast<int>(row) * value.scale + scaleY);
                    }
                }
            }
        }
    }
}

}  // namespace

int TextRenderer::draw(int x, int y, const char* text, ui::FontId fontId,
                       TextAlign align, int maxWidth, TextOverflow overflow) const {
    if (!text) return 0;
    const ui::Font& value = ui::font(fontId);
    const int fullWidth = measureWidth(text, fontId);
    const bool truncating = overflow == TextOverflow::Truncate && maxWidth >= 0 &&
                            fullWidth > maxWidth;
    const int ellipsisWidth = measureWidth("...", fontId);
    int visibleWidth = fullWidth;
    if (maxWidth >= 0 && fullWidth > maxWidth) {
        visibleWidth = maxWidth;
    }

    int drawX = x;
    if (align == TextAlign::Center) drawX -= visibleWidth / 2;
    if (align == TextAlign::Right) drawX -= visibleWidth;
    const int clipRight = maxWidth >= 0 ? drawX + maxWidth : -1;

    const char* cursor = text;
    int offset = 0;
    while (*cursor) {
        const bool hasNext = cursor[1] != '\0';
        if (truncating && hasNext && maxWidth >= ellipsisWidth &&
            offset + glyphAdvance(value) + ellipsisWidth > maxWidth) {
            const ui::Glyph& dot = ui::glyphFor(value, '.');
            for (int i = 0; i < 3; ++i) {
                drawGlyph(renderer_, drawX + offset, y, value, dot, clipRight);
                offset += glyphAdvance(value);
            }
            return std::min(offset - value.spacing * value.scale, maxWidth);
        }
        drawGlyph(renderer_, drawX + offset, y, value, ui::glyphFor(value, *cursor),
                  clipRight);
        offset += glyphAdvance(value);
        if (maxWidth >= 0 && offset >= maxWidth) return maxWidth;
        ++cursor;
    }
    return std::max(0, offset - value.spacing * value.scale);
}

int TextRenderer::measureWidth(const char* text, ui::FontId fontId) const {
    if (!text || !*text) return 0;
    const ui::Font& value = ui::font(fontId);
    const std::size_t length = std::strlen(text);
    return static_cast<int>(length) * glyphAdvance(value) -
           value.spacing * value.scale;
}

int TextRenderer::fontHeight(ui::FontId fontId) const {
    const ui::Font& value = ui::font(fontId);
    return value.height * value.scale;
}

bool TextRenderer::fits(const char* text, ui::FontId fontId, int maxWidth) const {
    return measureWidth(text, fontId) <= std::max(0, maxWidth);
}

}  // namespace display
