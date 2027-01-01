#include "mode.h"

namespace modes {

ModeManager::ModeManager(IDisplayMode** modes, std::size_t count)
    : modes_(modes), count_(count) {
    if (count_ > 0 && modes_ && modes_[0]) modes_[0]->onEnter();
}

bool ModeManager::select(std::size_t index) {
    if (!modes_ || index >= count_ || !modes_[index] ||
        (count_ > 0 && index == activeIndex_)) return false;
    if (count_ > 0 && modes_[activeIndex_]) modes_[activeIndex_]->onExit();
    activeIndex_ = index;
    modes_[activeIndex_]->onEnter();
    return true;
}

void ModeManager::update(std::uint64_t nowMs) {
    if (active()) active()->update(nowMs);
}

void ModeManager::render(display::ui::UI& ui) {
    if (active()) active()->render(ui);
}

void ModeManager::handleInput(InputEvent event, std::uint64_t nowMs) {
    if (!active()) return;
    if (event == InputEvent::Next) {
        select((activeIndex_ + 1) % count_);
    } else if (event == InputEvent::Previous) {
        select((activeIndex_ + count_ - 1) % count_);
    } else {
        active()->handleInput(event, nowMs);
    }
}

IDisplayMode* ModeManager::active() const {
    return modes_ && count_ > 0 ? modes_[activeIndex_] : nullptr;
}

}  // namespace modes
