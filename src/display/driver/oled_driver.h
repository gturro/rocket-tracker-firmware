#pragma once

#include "framebuffer.h"

#include <cstddef>
#include <cstdint>

namespace display {

class I2cTransport {
public:
    virtual ~I2cTransport() = default;
    virtual bool write(std::uint8_t address, const std::uint8_t* bytes,
                       std::size_t size) = 0;
};

class OledDriver {
public:
    explicit OledDriver(I2cTransport& transport, std::uint8_t address = 0x3c)
        : transport_(transport), address_(address) {}

    bool begin();
    bool displayOn();
    bool displayOff();
    bool setContrast(std::uint8_t contrast);
    bool flush(const Framebuffer& framebuffer);

private:
    bool sendCommand(std::uint8_t command);

    I2cTransport& transport_;
    std::uint8_t address_;
    bool initialized_ = false;
};

}  // namespace display
