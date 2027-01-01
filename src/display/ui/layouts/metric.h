#pragma once

#include "display/ui/ui_types.h"

namespace display::ui {
class UI;
namespace layouts {

Rect drawMetric(UI& ui, const char* title, const char* value, const char* label,
                const char* footerLeft, const char* footerRight,
                std::uint8_t percentage, bool showProgress, Status status);

}  // namespace layouts
}  // namespace display::ui
