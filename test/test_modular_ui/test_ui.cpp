#include "display/driver/framebuffer.h"
#include "display/renderer/graphics_renderer.h"
#include "display/renderer/renderer.h"
#include "display/renderer/text_renderer.h"
#include "display/ui/theme/dimensions.h"
#include "display/ui/ui.h"

#include <cassert>

int main() {
    display::Framebuffer framebuffer;
    display::Renderer renderer(framebuffer);
    display::TextRenderer text(renderer);
    display::GraphicsRenderer graphics(renderer);
    display::ui::UI ui(renderer, text, graphics);

    ui.beginFrame();
    const auto content = ui.standardLayout("CLOCK", "FRI 01 JAN", "WIFI",
                                           display::ui::Status::Ok);
    ui.centeredText(content.y + 4, "12:34:56", display::ui::FontId::Large);
    ui.endFrame();

    assert(content.x == display::ui::dimensions::MarginX);
    assert(content.y == display::ui::dimensions::ContentTop);
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < display::ui::dimensions::MarginX; ++x)
            assert(!framebuffer.getPixel(x, y));
        for (int x = 124; x < 128; ++x) assert(!framebuffer.getPixel(x, y));
    }
    assert(framebuffer.getPixel(display::ui::dimensions::MarginX,
                                display::ui::dimensions::SeparatorY));
    assert(framebuffer.getPixel(123, display::ui::dimensions::FooterTop));

    ui.beginFrame();
    ui.notificationLayout("ALERT", "BACKEND CONNECTION LOST. RETRY SOON.",
                          "12:34:56", display::ui::Status::Warning);
    ui.endFrame();
    for (int x = 0; x < 128; ++x) {
        assert(!framebuffer.getPixel(x, 0));
        assert(!framebuffer.getPixel(x, 63));
    }

    ui.beginFrame();
    assert(ui.wrappedText({4, 4, 1, 10}, "A",
                          display::ui::FontId::Small, 1) == 0);
}
