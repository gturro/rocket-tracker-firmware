#include "icons.h"

namespace display::ui::components {
namespace {

constexpr std::uint8_t Wifi[] = {0x00, 0x18, 0x24, 0x42, 0x81, 0x18, 0x18, 0x00};
constexpr std::uint8_t Battery[] = {0x00, 0x7e, 0xc3, 0xc3, 0xc3, 0xc3, 0x7e, 0x00};
constexpr std::uint8_t Rocket[] = {0x10, 0x38, 0x7c, 0x7c, 0x38, 0x28, 0x44, 0x44};
constexpr std::uint8_t Sun[] = {0x24, 0x00, 0x18, 0x3c, 0x3c, 0x18, 0x00, 0x24};
constexpr std::uint8_t Cloud[] = {0x00, 0x00, 0x38, 0x7c, 0xfe, 0x7c, 0x38, 0x00};
constexpr std::uint8_t Warning[] = {0x18, 0x18, 0x3c, 0x3c, 0x7e, 0x7e, 0xff, 0x18};
constexpr std::uint8_t Play[] = {0x00, 0x20, 0x30, 0x38, 0x3c, 0x38, 0x30, 0x20};
constexpr std::uint8_t Pause[] = {0x00, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x00};

}  // namespace

const std::uint8_t* iconBitmap(IconId id) {
    switch (id) {
        case IconId::Battery: return Battery;
        case IconId::Rocket: return Rocket;
        case IconId::Sun: return Sun;
        case IconId::Cloud: return Cloud;
        case IconId::Warning: return Warning;
        case IconId::Play: return Play;
        case IconId::Pause: return Pause;
        default: return Wifi;
    }
}

bool drawIcon(display::GraphicsRenderer& graphics, int x, int y, IconId id) {
    return graphics.drawBitmap(x, y, iconBitmap(id), 8, 8, 8);
}

}  // namespace display::ui::components
