#include "display/driver/framebuffer.h"
#include "display/renderer/renderer.h"
#include "display/renderer/text_renderer.h"
#include "display/ui/theme/fonts.h"

#include <cassert>

int main() {
    display::Framebuffer framebuffer;
    display::Renderer renderer(framebuffer);
    display::TextRenderer text(renderer);

    assert(text.measureWidth("", display::ui::FontId::Small) == 0);
    assert(text.measureWidth("A", display::ui::FontId::Small) == 5);
    assert(text.measureWidth("AB", display::ui::FontId::Small) == 11);
    assert(text.fontHeight(display::ui::FontId::Small) == 7);
    assert(text.fontHeight(display::ui::FontId::Large) == 14);
    assert(text.fits("HELLO", display::ui::FontId::Large, 58));
    assert(!text.fits("HELLO", display::ui::FontId::Large, 57));

    assert(text.draw(0, 0, "A", display::ui::FontId::Small) == 5);
    assert(framebuffer.getPixel(2, 0));
    assert(framebuffer.getPixel(0, 2));
    assert(framebuffer.getPixel(4, 6));

    renderer.clear();
    text.draw(62, 4, "AB", display::ui::FontId::Small,
              display::TextAlign::Center);
    for (int y = 4; y < 11; ++y) assert(!framebuffer.getPixel(127, y));

    renderer.clear();
    text.draw(0, 0, "THIS IS A LONG LABEL", display::ui::FontId::Small,
              display::TextAlign::Left, 20, display::TextOverflow::Truncate);
    assert(framebuffer.getPixel(1, 5));
    assert(framebuffer.getPixel(7, 5));
    assert(framebuffer.getPixel(13, 5));
    for (int y = 0; y < 7; ++y) {
        for (int x = 20; x < 128; ++x) assert(!framebuffer.getPixel(x, y));
    }

    const auto& fallback = display::ui::glyphFor(
        display::ui::font(display::ui::FontId::Small), '?');
    const auto& unsupported = display::ui::glyphFor(
        display::ui::font(display::ui::FontId::Small), '@');
    assert(fallback.rows[0] == unsupported.rows[0]);
}
