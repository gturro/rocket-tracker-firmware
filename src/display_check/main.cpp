// Hardware check for the modular display stack; built only by env:display-check.
#include "display/driver/framebuffer.h"
#include "display/driver/oled_driver.h"
#include "display/driver/wire_transport.h"
#include "display/renderer/renderer.h"

#include <Arduino.h>
#include <Wire.h>

namespace {

// Same wiring and bus speed as the tracker firmware.
constexpr int SdaPin = 6;
constexpr int SclPin = 9;
constexpr std::uint32_t I2cClockHz = 400000;
constexpr std::uint32_t PatternMs = 5000;

display::Framebuffer framebuffer;
display::Renderer renderer(framebuffer);
display::WireTransport transport(Wire);
display::OledDriver oled(transport);

void drawOrientation() {
    renderer.rectangle(0, 0, 128, 64);
    renderer.filledRectangle(3, 3, 8, 8);
    renderer.rectangle(117, 3, 8, 8);
    renderer.filledCircle(7, 56, 4);

    // The letter F exposes mirrored or rotated output.
    renderer.filledRectangle(56, 16, 4, 32);
    renderer.filledRectangle(60, 16, 16, 4);
    renderer.filledRectangle(60, 28, 10, 4);
}

// One single-pixel step down across each of the seven page boundaries.
void drawPageBoundaries() {
    for (int boundary = 8; boundary < 64; boundary += 8) {
        const int x = (boundary / 8 - 1) * 18;
        renderer.line(x, boundary - 1, x + 7, boundary - 1);
        renderer.line(x + 8, boundary, x + 15, boundary);
    }
}

void drawShapes() {
    renderer.line(0, 0, 127, 63);
    renderer.line(0, 63, 127, 0);
    renderer.circle(64, 32, 24);
    renderer.rectangle(4, 20, 24, 24);
    renderer.filledRectangle(100, 20, 24, 24);
}

void drawAllOn() {
    renderer.clear(true);
}

struct Pattern {
    const char* expected;
    void (*draw)();
};

const Pattern Patterns[] = {
    {"orientation: 1px border on all edges, solid square top-left, hollow "
     "square top-right, dot bottom-left, upright F in the middle",
     drawOrientation},
    {"page boundaries: seven short lines descending left to right, each with "
     "a single 1px step",
     drawPageBoundaries},
    {"shapes: corner-to-corner X, centred circle, hollow square left, solid "
     "square right",
     drawShapes},
    {"all pixels on: no dark rows or columns", drawAllOn},
};
constexpr std::size_t PatternCount = sizeof(Patterns) / sizeof(Patterns[0]);

bool oledReady = false;
std::size_t patternIndex = 0;

}  // namespace

void setup() {
    Serial.begin(115200);
    delay(100);  // Let the OLED power up before the init sequence.
    if (!Wire.begin(SdaPin, SclPin, I2cClockHz)) {
        Serial.println("I2C bus init failed");
    }
}

void loop() {
    if (!oledReady) {
        oledReady = oled.begin();
        if (!oledReady) {
            Serial.println("OLED init failed at 0x3C; check SDA=6 SCL=9 and power");
            delay(1000);
            return;
        }
    }

    const Pattern& pattern = Patterns[patternIndex];
    renderer.clear();
    pattern.draw();

    if (!oled.flush(framebuffer)) {
        Serial.println("OLED flush failed; reinitializing");
        oledReady = false;
        delay(1000);
        return;
    }

    Serial.printf("Pattern %u/%u - %s\n",
                  static_cast<unsigned>(patternIndex + 1),
                  static_cast<unsigned>(PatternCount), pattern.expected);
    patternIndex = (patternIndex + 1) % PatternCount;
    delay(PatternMs);
}
