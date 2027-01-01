#pragma once

#include "display/renderer/graphics_renderer.h"
#include "display/renderer/renderer.h"
#include "display/renderer/text_renderer.h"
#include "display/ui/theme/theme.h"
#include "display/ui/ui_types.h"

namespace display::ui {

class UI {
public:
    UI(Renderer& renderer, TextRenderer& text, GraphicsRenderer& graphics)
        : renderer_(renderer), text_(text), graphics_(graphics) {}

    void beginFrame(bool on = false);
    void endFrame();

    int text(int x, int y, const char* value, FontId fontId = Theme.bodyFont,
             TextAlign align = TextAlign::Left, int maxWidth = -1,
             TextOverflow overflow = TextOverflow::Clip);
    int wrappedText(const Rect& area, const char* value,
                    FontId fontId = Theme.bodyFont, int maxLines = 4);
    int centeredText(int y, const char* value,
                     FontId fontId = Theme.primaryFont);
    void header(const char* title, Status status = Status::Ok);
    void footer(const char* left, const char* right);
    void progressBar(int x, int y, int width, std::uint8_t percentage);
    int statusIndicator(int right, int y, Status status);
    bool icon(int x, int y, IconId id);

    Rect standardLayout(const char* title, const char* footerLeft,
                        const char* footerRight,
                        Status status = Status::Ok);
    Rect metricLayout(const char* title, const char* value, const char* label,
                      const char* footerLeft, const char* footerRight,
                      std::uint8_t percentage = 0,
                      bool showProgress = false,
                      Status status = Status::Ok);
    void notificationLayout(const char* title, const char* message,
                            const char* footer, Status status);

private:
    Renderer& renderer_;
    TextRenderer& text_;
    GraphicsRenderer& graphics_;
};

}  // namespace display::ui
