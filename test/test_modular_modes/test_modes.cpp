#include "modes/mode.h"
#include "modes/notifications/notifications_mode.h"
#include "modes/timer/timer_mode.h"

#include <cassert>

namespace {

class CountingMode : public modes::IDisplayMode {
public:
    const char* name() const override { return "COUNT"; }
    void onEnter() override { ++enters; }
    void onExit() override { ++exits; }
    void update(std::uint64_t nowMs) override { updatedAt = nowMs; }
    void render(display::ui::UI&) override {}
    void handleInput(modes::InputEvent, std::uint64_t) override {}
    int enters = 0;
    int exits = 0;
    std::uint64_t updatedAt = 0;
};

}  // namespace

int main() {
    CountingMode one;
    CountingMode two;
    modes::IDisplayMode* list[] = {&one, &two};
    modes::ModeManager manager(list, 2);
    assert(manager.active() == &one && one.enters == 1);
    manager.update(42);
    assert(one.updatedAt == 42);
    assert(manager.select(1) && one.exits == 1 && two.enters == 1);
    manager.handleInput(modes::InputEvent::Next, 43);
    assert(manager.active() == &one && two.exits == 1);

    modes::TimerMode countdown(modes::TimerKind::Countdown);
    countdown.setDuration(1000, 0);
    countdown.start(100);
    countdown.update(599);
    assert(countdown.running() && countdown.valueMs() == 501);
    countdown.pause(700);
    countdown.update(5000);
    assert(!countdown.running() && countdown.valueMs() == 400);
    countdown.start(5000);
    countdown.update(5399);
    assert(countdown.running() && countdown.valueMs() == 1);
    countdown.update(5400);
    assert(!countdown.running() && countdown.valueMs() == 0);
    assert(countdown.takeFinished());
    assert(!countdown.takeFinished());
    assert(!countdown.finished() && countdown.completed());

    modes::TimerMode stopwatch(modes::TimerKind::Stopwatch);
    stopwatch.start(1000);
    stopwatch.update(2500);
    assert(stopwatch.valueMs() == 1500);
    stopwatch.pause(3000);
    stopwatch.update(4000);
    assert(stopwatch.valueMs() == 2000);

    modes::TimerMode pausedAtDeadline;
    pausedAtDeadline.setDuration(1000, 0);
    pausedAtDeadline.start(0);
    pausedAtDeadline.pause(1000);
    assert(pausedAtDeadline.completed() && pausedAtDeadline.takeFinished());

    modes::NotificationsMode notifications;
    modes::Notification item{"ONE", "MESSAGE", "12:00", display::ui::Status::Warning};
    assert(notifications.push(item));
    assert(notifications.push(item));
    assert(notifications.push(item));
    assert(notifications.push(item));
    assert(!notifications.push(item));
    notifications.onEnter();
    notifications.update(1000);
    notifications.onExit();
    notifications.update(20000);
    assert(notifications.remainingVisibleMs() == 10000);
    notifications.onEnter();
    notifications.update(30000);
    notifications.update(39999);
    assert(notifications.remainingVisibleMs() == 1 && notifications.count() == 4);
    notifications.update(40000);
    assert(notifications.count() == 3);
    assert(notifications.remainingVisibleMs() == 10000);
    notifications.dismiss();
    assert(notifications.count() == 2);
}
