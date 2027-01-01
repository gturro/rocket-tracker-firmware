#include "notification.h"

#include "display/ui/theme/theme.h"
#include "display/ui/ui.h"

namespace display::ui::layouts {

void drawNotification(UI& ui, const char* title, const char* message,
                      const char* footer, Status status) {
    const Rect area = ui.standardLayout("NOTIFICATION", footer, "", status);
    ui.text(area.x, area.y + 1, title, Theme.bodyFont, TextAlign::Left,
            area.width, TextOverflow::Truncate);
    const Rect messageArea = {area.x, area.y + 10, area.width, area.height - 10};
    ui.wrappedText(messageArea, message, Theme.smallFont, 3);
}

}  // namespace display::ui::layouts
