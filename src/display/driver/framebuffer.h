#pragma once

#include <cstddef>
#include <cstdint>

namespace display {

// Each byte stores eight vertical pixels, with the top pixel in bit 0.
class Framebuffer {
public:
    static constexpr int Width = 128;
    static constexpr int Height = 64;
    static constexpr std::size_t Size = Width * Height / 8;

    void clear(bool on = false);
    void setPixel(int x, int y, bool on = true);
    bool getPixel(int x, int y) const;
    void clearRegion(int x, int y, int width, int height);

    const std::uint8_t* data() const { return pixels_; }

private:
    std::uint8_t pixels_[Size] = {};
};

}  // namespace display
