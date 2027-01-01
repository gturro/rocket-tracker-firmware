#include "wire_transport.h"

#include <Wire.h>

namespace display {

bool WireTransport::write(std::uint8_t address, const std::uint8_t* bytes,
                          std::size_t size) {
    wire_.beginTransmission(address);
    const std::size_t written = wire_.write(bytes, size);
    const std::uint8_t result = wire_.endTransmission();
    return written == size && result == 0;
}

}  // namespace display
