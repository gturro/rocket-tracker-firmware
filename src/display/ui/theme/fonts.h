#pragma once

#include <cstdint>

namespace display::ui {

enum class FontId : std::uint8_t {
    Small,
    Medium,
    Large
};

struct Glyph {
    char character;
    std::uint8_t rows[7];
};

struct Font {
    const Glyph* glyphs;
    std::uint8_t glyphCount;
    std::uint8_t width;
    std::uint8_t height;
    std::uint8_t spacing;
    std::uint8_t scale;
};

const Font& font(FontId id);
const Glyph& glyphFor(const Font& value, char character);

}  // namespace display::ui
