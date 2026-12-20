#pragma once

#include <cstdint>
#include <string>
#include <vector>

#define U8G2_DRAW_ALL 0x0f

inline const std::uint8_t u8g2_font_5x8_tf[] = {0};
inline const std::uint8_t u8g2_font_helvB12_tr[] = {0};
inline const std::uint8_t u8g2_font_7x13B_tr[] = {0};
inline const std::uint8_t u8g2_font_profont10_tf[] = {0};
inline const std::uint8_t u8g2_font_profont10_tr[] = {0};
inline const std::uint8_t u8g2_font_profont11_tr[] = {0};
inline const std::uint8_t u8g2_font_profont17_tf[] = {0};
inline const std::uint8_t u8g2_font_4x6_tr[] = {0};

struct TestLine {
    int x0;
    int y0;
    int x1;
    int y1;
};

struct TestPoint {
    int x;
    int y;
};

class U8G2 {
public:
    void setI2CAddress(std::uint8_t value) { address = value; }
    bool begin() { return beginResult; }
    void clearBuffer() {
        lines.clear();
        pixels.clear();
        circles.clear();
        filledCircles.clear();
        text.clear();
        frame = {};
        printed.clear();
        ++clears;
    }
    void sendBuffer() { ++flushes; }
    void setDrawColor(std::uint8_t value) { drawColor = value; }
    void setFont(const std::uint8_t* value) { font = value; }
    void setFontPosTop() {}
    void setCursor(int x, int y) { cursor = {x, y}; }
    void print(const char* value) {
        text += value;
        printed.push_back({cursor, value, font});
    }
    void write(std::uint8_t value) { text += static_cast<char>(value); }
    int getDisplayWidth() { return 128; }
    int getDisplayHeight() { return 64; }
    int getAscent() { return font == u8g2_font_profont17_tf ? 12 : 9; }
    int getDescent() { return font == u8g2_font_profont17_tf ? -4 : -2; }
    int getStrWidth(const char* value) {
        int width = 0;
        for (const char* c = value; *c; ++c) {
            width += font == u8g2_font_profont17_tf ? 9 : 5;
        }
        return width;
    }
    void drawRFrame(int x, int y, int width, int height, int radius) {
        frame = {x, y, width, height};
        frameRadius = radius;
    }
    void drawLine(int x0, int y0, int x1, int y1) {
        lines.push_back({x0, y0, x1, y1});
    }
    void drawHLine(int x, int y, int width) { drawLine(x, y, x + width - 1, y); }
    void drawPixel(int x, int y) { pixels.push_back({x, y}); }
    void drawCircle(int x, int y, int, std::uint8_t) { circles.push_back({x, y}); }
    void drawDisc(int x, int y, int, std::uint8_t) { filledCircles.push_back({x, y}); }

    bool beginResult = true;
    std::uint8_t address = 0;
    std::uint8_t drawColor = 0;
    int clears = 0;
    int flushes = 0;
    TestLine frame = {};
    int frameRadius = 0;
    TestPoint cursor = {};
    const std::uint8_t* font = u8g2_font_5x8_tf;
    struct PrintedText { TestPoint position; std::string value; const std::uint8_t* font; };
    std::vector<PrintedText> printed;
    std::vector<TestLine> lines;
    std::vector<TestPoint> pixels;
    std::vector<TestPoint> circles;
    std::vector<TestPoint> filledCircles;
    std::string text;
};
