#pragma once

#include "display/ui/ui_types.h"

namespace display::ui {
class UI;
namespace layouts {

void drawNotification(UI& ui, const char* title, const char* message,
                      const char* footer, Status status);

}  // namespace layouts
}  // namespace display::ui
