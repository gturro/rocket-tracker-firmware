#pragma once

#include "oled_driver.h"

class TwoWire;

namespace display {

class WireTransport : public I2cTransport {
public:
    explicit WireTransport(TwoWire& wire) : wire_(wire) {}
    bool write(std::uint8_t address, const std::uint8_t* bytes,
               std::size_t size) override;

private:
    TwoWire& wire_;
};

}  // namespace display
