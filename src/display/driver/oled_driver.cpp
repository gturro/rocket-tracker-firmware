#include "oled_driver.h"

#include <cstring>

namespace display {
namespace {

constexpr std::size_t ChunkSize = 16;

}  // namespace

bool OledDriver::begin() {
    initialized_ = false;
    if (address_ > 0x7f) return false;
    const std::uint8_t commands[] = {
        0x00, 0xae, 0xd5, 0x80, 0xa8, 0x3f, 0xd3, 0x00, 0x40,
        0xad, 0x8b, 0x32, 0xa1, 0xc8, 0xda, 0x12, 0x81, 0x7f,
        0xd9, 0x22, 0xdb, 0x35, 0xa4, 0xa6, 0xaf
    };
    initialized_ = transport_.write(address_, commands, sizeof(commands));
    return initialized_;
}

bool OledDriver::sendCommand(std::uint8_t command) {
    if (!initialized_) return false;
    const std::uint8_t packet[] = {0x00, command};
    return transport_.write(address_, packet, sizeof(packet));
}

bool OledDriver::displayOn() {
    return sendCommand(0xaf);
}

bool OledDriver::displayOff() {
    return sendCommand(0xae);
}

bool OledDriver::setContrast(std::uint8_t contrast) {
    if (!initialized_) return false;
    const std::uint8_t packet[] = {0x00, 0x81, contrast};
    return transport_.write(address_, packet, sizeof(packet));
}

bool OledDriver::flush(const Framebuffer& framebuffer) {
    if (!initialized_) return false;
    for (std::uint8_t page = 0; page < Framebuffer::Height / 8; ++page) {
        const std::uint8_t address[] = {
            0x00, static_cast<std::uint8_t>(0xb0 | page), 0x02, 0x10
        };
        if (!transport_.write(address_, address, sizeof(address))) return false;
        for (std::size_t column = 0; column < Framebuffer::Width; column += ChunkSize) {
            std::uint8_t packet[ChunkSize + 1] = {0x40};
            std::memcpy(packet + 1, framebuffer.data() + page * Framebuffer::Width + column,
                        ChunkSize);
            if (!transport_.write(address_, packet, sizeof(packet))) return false;
        }
    }
    return true;
}

}  // namespace display
