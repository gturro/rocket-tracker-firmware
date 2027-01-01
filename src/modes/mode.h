#pragma once

#include "display/ui/ui.h"

#include <cstdint>

namespace modes {

enum class InputEvent : std::uint8_t {
    None,
    Select,
    Back,
    Next,
    Previous,
    Increase,
    Decrease
};

class IDisplayMode {
public:
    virtual ~IDisplayMode() = default;
    virtual const char* name() const = 0;
    virtual void onEnter() = 0;
    virtual void onExit() = 0;
    virtual void update(std::uint64_t nowMs) = 0;
    virtual void render(display::ui::UI& ui) = 0;
    virtual void handleInput(InputEvent event, std::uint64_t nowMs) = 0;
};

class ModeManager {
public:
    ModeManager(IDisplayMode** modes, std::size_t count);
    bool select(std::size_t index);
    void update(std::uint64_t nowMs);
    void render(display::ui::UI& ui);
    void handleInput(InputEvent event, std::uint64_t nowMs);
    IDisplayMode* active() const;
    std::size_t activeIndex() const { return activeIndex_; }

private:
    IDisplayMode** modes_;
    std::size_t count_;
    std::size_t activeIndex_ = 0;
};

}  // namespace modes
