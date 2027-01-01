#pragma once

#include "dimensions.h"
#include "fonts.h"

namespace display::ui {

struct DisplayTheme {
    int marginX = dimensions::MarginX;
    int marginY = dimensions::MarginY;
    int headerHeight = dimensions::HeaderHeight;
    int footerHeight = dimensions::FooterHeight;
    int spacingXS = dimensions::SpacingXS;
    int spacingSM = dimensions::SpacingSM;
    int spacingMD = dimensions::SpacingMD;
    int borderThickness = dimensions::BorderThickness;
    int progressBarHeight = dimensions::ProgressBarHeight;
    FontId smallFont = FontId::Small;
    FontId bodyFont = FontId::Medium;
    FontId primaryFont = FontId::Large;
};

inline constexpr DisplayTheme Theme{};

}  // namespace display::ui
