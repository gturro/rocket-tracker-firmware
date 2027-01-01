#include "display/driver/wire_transport.h"

#include <Wire.h>
#include <cassert>

int main() {
    TwoWire wire;
    display::WireTransport transport(wire);
    const std::uint8_t bytes[] = {0, 0xae};
    assert(transport.write(0x3c, bytes, sizeof(bytes)));
    assert(wire.lastAddress == 0x3c && wire.transmissions == 1);
    wire.result = 2;
    assert(!transport.write(0x3d, bytes, sizeof(bytes)));
    wire.result = 0;
    wire.partialWrite = true;
    assert(!transport.write(0x3c, bytes, sizeof(bytes)));
    assert(wire.transmissions == 3);
}
