#include "ui.h"

#include "display/ui/components/footer.h"
#include "display/ui/components/header.h"
#include "display/ui/components/icons.h"
#include "display/ui/components/progress_bar.h"
#include "display/ui/components/status.h"
#include "display/ui/components/text.h"
#include "display/ui/layouts/metric.h"
#include "display/ui/layouts/notification.h"
#include "display/ui/layouts/standard.h"

namespace display::ui {

void UI::beginFrame(bool on) { renderer_.clear(on); }
void UI::endFrame() {}

int UI::text(int x, int y, const char* value, FontId fontId, TextAlign align,
             int maxWidth, TextOverflow overflow) {
    return components::drawText(text_, x, y, value, fontId, align, maxWidth,
                                overflow);
}

int UI::wrappedText(const Rect& area, const char* value, FontId fontId,
                    int maxLines) {
    return components::wrapText(text_, area, value, fontId, maxLines);
}

int UI::centeredText(int y, const char* value, FontId fontId) {
    return text(dimensions::Width / 2, y, value, fontId, TextAlign::Center,
                dimensions::Width - 2 * Theme.marginX,
                TextOverflow::Truncate);
}

void UI::header(const char* title, Status status) {
    components::drawHeader(renderer_, text_, title, status);
}

void UI::footer(const char* left, const char* right) {
    components::drawFooter(renderer_, text_, left, right);
}

void UI::progressBar(int x, int y, int width, std::uint8_t percentage) {
    components::drawProgressBar(renderer_, x, y, width,
                                Theme.progressBarHeight, percentage);
}

int UI::statusIndicator(int right, int y, Status status) {
    return components::drawStatus(renderer_, text_, right, y, status);
}

bool UI::icon(int x, int y, IconId id) {
    return components::drawIcon(graphics_, x, y, id);
}

Rect UI::standardLayout(const char* title, const char* footerLeft,
                        const char* footerRight, Status status) {
    return layouts::drawStandard(*this, title, footerLeft, footerRight, status);
}

Rect UI::metricLayout(const char* title, const char* value, const char* label,
                      const char* footerLeft, const char* footerRight,
                      std::uint8_t percentage, bool showProgress, Status status) {
    return layouts::drawMetric(*this, title, value, label, footerLeft,
                               footerRight, percentage, showProgress, status);
}

void UI::notificationLayout(const char* title, const char* message,
                            const char* footer, Status status) {
    layouts::drawNotification(*this, title, message, footer, status);
}

}  // namespace display::ui
