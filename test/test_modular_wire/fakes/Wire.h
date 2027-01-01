#pragma once

#include <cstddef>
#include <cstdint>

class TwoWire {
public:
    void beginTransmission(std::uint8_t address) { lastAddress = address; }
    std::size_t write(const std::uint8_t*, std::size_t size) {
        return partialWrite ? size - 1 : size;
    }
    std::uint8_t endTransmission() {
        ++transmissions;
        return result;
    }

    std::uint8_t lastAddress = 0;
    std::uint8_t result = 0;
    std::size_t transmissions = 0;
    bool partialWrite = false;
};
