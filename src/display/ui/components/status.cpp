#include "status.h"

#include "display/ui/theme/theme.h"

namespace display::ui::components {

const char* statusLabel(Status status) {
    switch (status) {
        case Status::Warning: return "WARN";
        case Status::Error: return "ERR";
        case Status::Offline: return "OFF";
        case Status::Running: return "RUN";
        case Status::Paused: return "PAUSE";
        default: return "OK";
    }
}

int drawStatus(display::Renderer&, display::TextRenderer& text, int right,
               int y, Status status) {
    const char* label = statusLabel(status);
    return text.draw(right, y, label, Theme.smallFont, TextAlign::Right, 40,
                     TextOverflow::Truncate);
}

}  // namespace display::ui::components
