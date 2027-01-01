#pragma once

namespace display::ui {

namespace dimensions {

inline constexpr int Width = 128;
inline constexpr int Height = 64;
inline constexpr int MarginX = 4;
inline constexpr int MarginY = 3;
inline constexpr int HeaderHeight = 12;
inline constexpr int FooterHeight = 9;
inline constexpr int SeparatorY = MarginY + HeaderHeight;
inline constexpr int FooterTop = Height - MarginY - FooterHeight;
inline constexpr int ContentTop = SeparatorY + 1;
inline constexpr int ContentBottom = FooterTop - 1;
inline constexpr int ContentHeight = ContentBottom - ContentTop + 1;

inline constexpr int SpacingXS = 1;
inline constexpr int SpacingSM = 2;
inline constexpr int SpacingMD = 4;
inline constexpr int BorderThickness = 1;
inline constexpr int ProgressBarHeight = 4;

}  // namespace dimensions

}  // namespace display::ui
