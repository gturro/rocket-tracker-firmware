#pragma once

#include "display/ui/ui_types.h"

namespace display::ui {
class UI;
namespace layouts {

Rect drawStandard(UI& ui, const char* title, const char* footerLeft,
                  const char* footerRight, Status status);

}  // namespace layouts
}  // namespace display::ui
