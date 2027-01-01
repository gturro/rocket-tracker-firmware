#include "display/driver/oled_driver.h"

#include <cassert>
#include <vector>

class FakeTransport : public display::I2cTransport {
public:
    bool write(std::uint8_t address, const std::uint8_t* bytes,
               std::size_t size) override {
        addresses.push_back(address);
        packets.emplace_back(bytes, bytes + size);
        return packets.size() != failAt;
    }

    std::vector<std::uint8_t> addresses;
    std::vector<std::vector<std::uint8_t>> packets;
    std::size_t failAt = 0;
};

int main() {
    FakeTransport transport;
    display::OledDriver driver(transport);
    display::Framebuffer frame;
    assert(!driver.flush(frame));
    assert(!driver.displayOn());
    assert(transport.packets.empty());
    assert(driver.begin());
    assert(transport.addresses[0] == 0x3c);
    assert(transport.packets[0][0] == 0x00);
    assert(transport.packets[0][1] == 0xae);
    assert(transport.packets[0].back() == 0xaf);
    frame.setPixel(0, 0);
    frame.setPixel(127, 63);
    assert(driver.flush(frame));
    assert(transport.packets.size() == 1 + 8 * 9);
    for (int page = 0; page < 8; ++page) {
        const auto& address = transport.packets[1 + page * 9];
        assert(address.size() == 4 && address[0] == 0x00);
        assert(address[1] == 0xb0 + page && address[2] == 0x02 && address[3] == 0x10);
        for (int chunk = 0; chunk < 8; ++chunk) {
            const auto& data = transport.packets[2 + page * 9 + chunk];
            assert(data.size() == 17 && data[0] == 0x40);
            for (int i = 0; i < 16; ++i) {
                assert(data[i + 1] == frame.data()[page * 128 + chunk * 16 + i]);
            }
        }
    }
    assert(driver.setContrast(42));
    assert(transport.packets.back() == std::vector<std::uint8_t>({0, 0x81, 42}));
    assert(driver.displayOff());
    assert(transport.packets.back() == std::vector<std::uint8_t>({0, 0xae}));
    transport.failAt = transport.packets.size() + 2;
    assert(!driver.flush(frame));
    assert(transport.packets.size() == transport.failAt);

    FakeTransport failed;
    failed.failAt = 1;
    display::OledDriver failedDriver(failed);
    assert(!failedDriver.begin());
    assert(!failedDriver.flush(frame));
    display::OledDriver invalid(failed, 0x80);
    assert(!invalid.begin());
    assert(failed.packets.size() == 1);
}
