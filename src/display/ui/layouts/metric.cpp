#include "metric.h"
#include "standard.h"

#include "display/ui/theme/theme.h"
#include "display/ui/ui.h"

namespace display::ui::layouts {

Rect drawMetric(UI& ui, const char* title, const char* value, const char* label,
                const char* footerLeft, const char* footerRight,
                std::uint8_t percentage, bool showProgress, Status status) {
    const Rect area = drawStandard(ui, title, footerLeft, footerRight, status);
    ui.centeredText(area.y + 3, value, Theme.primaryFont);
    ui.centeredText(area.y + 19, label, Theme.smallFont);
    if (showProgress) {
        ui.progressBar(area.x, area.y + area.height - Theme.progressBarHeight - 2,
                       area.width, percentage);
    }
    return area;
}

}  // namespace display::ui::layouts
