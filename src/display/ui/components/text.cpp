#include "text.h"

#include <algorithm>
#include <cstring>

namespace display::ui::components {

int drawText(display::TextRenderer& renderer, int x, int y, const char* value,
             FontId fontId, TextAlign align, int maxWidth,
             TextOverflow overflow) {
    return renderer.draw(x, y, value, fontId, align, maxWidth, overflow);
}

int wrapText(display::TextRenderer& renderer, const Rect& area, const char* value,
             FontId fontId, int maxLines) {
    if (!value || area.width <= 0 || maxLines <= 0) return 0;
    const int lineHeight = renderer.fontHeight(fontId) + 2;
    const char* cursor = value;
    int lines = 0;
    while (*cursor && lines < maxLines &&
           area.y + (lines + 1) * lineHeight <= area.y + area.height + 2) {
        const char* scan = cursor;
        const char* lastSpace = nullptr;
        char line[64];
        std::size_t length = 0;
        while (*scan && length + 1 < sizeof(line)) {
            line[length] = *scan;
            line[length + 1] = '\0';
            if (renderer.measureWidth(line, fontId) > area.width) {
                break;
            }
            ++length;
            if (*scan == ' ') lastSpace = scan;
            ++scan;
        }
        if (length == 0) return lines;
        if (*scan && lastSpace) {
            length = static_cast<std::size_t>(lastSpace - cursor);
            scan = lastSpace + 1;
        }
        line[length] = '\0';
        renderer.draw(area.x, area.y + lines * lineHeight, line, fontId,
                      TextAlign::Left, area.width, TextOverflow::Clip);
        ++lines;
        cursor = scan;
        while (*cursor == ' ') ++cursor;
    }
    return lines;
}

}  // namespace display::ui::components
