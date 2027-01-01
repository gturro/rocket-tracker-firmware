#pragma once

#include "display/renderer/renderer.h"
#include "display/ui/theme/fonts.h"

namespace display {

enum class TextAlign : std::uint8_t {
    Left,
    Center,
    Right
};

enum class TextOverflow : std::uint8_t {
    Clip,
    Truncate
};

class TextRenderer {
public:
    explicit TextRenderer(Renderer& renderer) : renderer_(renderer) {}

    int draw(int x, int y, const char* text, ui::FontId fontId,
             TextAlign align = TextAlign::Left, int maxWidth = -1,
             TextOverflow overflow = TextOverflow::Clip) const;
    int measureWidth(const char* text, ui::FontId fontId) const;
    int fontHeight(ui::FontId fontId) const;
    bool fits(const char* text, ui::FontId fontId, int maxWidth) const;

private:
    Renderer& renderer_;
};

}  // namespace display
