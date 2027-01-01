#include "standard.h"

#include "display/ui/theme/dimensions.h"
#include "display/ui/ui.h"

namespace display::ui::layouts {

Rect drawStandard(UI& ui, const char* title, const char* footerLeft,
                  const char* footerRight, Status status) {
    ui.header(title, status);
    ui.footer(footerLeft, footerRight);
    return {dimensions::MarginX, dimensions::ContentTop,
            dimensions::Width - dimensions::MarginX * 2,
            dimensions::ContentHeight};
}

}  // namespace display::ui::layouts
