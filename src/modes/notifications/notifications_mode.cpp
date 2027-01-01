#include "notifications_mode.h"

#include <cstring>

namespace modes {
namespace {

template <std::size_t Size>
void copyBounded(char (&destination)[Size], const char* source) {
    if (!source) source = "";
    std::strncpy(destination, source, Size - 1);
    destination[Size - 1] = '\0';
}

}  // namespace

bool NotificationsMode::push(const Notification& notification) {
    if (count_ >= Capacity) return false;
    Notification& target = queue_[count_++];
    copyBounded(target.title, notification.title);
    copyBounded(target.message, notification.message);
    copyBounded(target.timestamp, notification.timestamp);
    target.severity = notification.severity;
    if (count_ == 1) {
        visibleElapsedMs_ = 0;
        hasLastUpdate_ = false;
    }
    return true;
}

bool NotificationsMode::dismiss() {
    if (count_ == 0) return false;
    for (std::size_t i = 1; i < count_; ++i) queue_[i - 1] = queue_[i];
    --count_;
    visibleElapsedMs_ = 0;
    hasLastUpdate_ = false;
    return true;
}

std::uint64_t NotificationsMode::remainingVisibleMs() const {
    return visibleElapsedMs_ >= VisibleLifetimeMs
        ? 0
        : VisibleLifetimeMs - visibleElapsedMs_;
}

void NotificationsMode::onEnter() {
    active_ = true;
    hasLastUpdate_ = false;
}

void NotificationsMode::onExit() {
    active_ = false;
    hasLastUpdate_ = false;
}

void NotificationsMode::update(std::uint64_t nowMs) {
    if (!active_ || count_ == 0) return;
    if (hasLastUpdate_) visibleElapsedMs_ += nowMs - lastUpdateMs_;
    lastUpdateMs_ = nowMs;
    hasLastUpdate_ = true;
    if (visibleElapsedMs_ >= VisibleLifetimeMs) dismiss();
}

void NotificationsMode::render(display::ui::UI& ui) {
    if (count_ == 0) {
        ui.standardLayout("NOTIFICATION", "", "EMPTY");
        ui.centeredText(30, "NO MESSAGES");
        return;
    }
    const Notification& current = queue_[0];
    ui.notificationLayout(current.title, current.message, current.timestamp,
                          current.severity);
}

void NotificationsMode::handleInput(InputEvent event, std::uint64_t) {
    if (event == InputEvent::Select || event == InputEvent::Back) dismiss();
}

}  // namespace modes
