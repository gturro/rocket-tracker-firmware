#include "display/driver/framebuffer.h"
#include "display/renderer/graphics_renderer.h"
#include "display/renderer/renderer.h"
#include "display/renderer/text_renderer.h"
#include "display/ui/ui.h"
#include "modes/clock/clock_mode.h"
#include "modes/mode.h"
#include "modes/notifications/notifications_mode.h"
#include "modes/rocket_tracker/rocket_tracker_mode.h"
#include "modes/timer/timer_mode.h"
#include "modes/weather/weather_mode.h"

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace {

display::Framebuffer framebuffer;
display::Renderer renderer(framebuffer);
display::TextRenderer textRenderer(renderer);
display::GraphicsRenderer graphicsRenderer(renderer);
display::ui::UI ui(renderer, textRenderer, graphicsRenderer);

modes::ClockMode clockMode;
modes::WeatherMode weatherMode;
modes::RocketTrackerMode rocketMode;
modes::TimerMode countdownMode(modes::TimerKind::Countdown);
modes::TimerMode stopwatchMode(modes::TimerKind::Stopwatch);
modes::NotificationsMode notificationsMode;
modes::IDisplayMode* Modes[] = {
    &clockMode, &weatherMode, &rocketMode, &countdownMode, &stopwatchMode,
    &notificationsMode
};
modes::ModeManager modeManager(Modes, sizeof(Modes) / sizeof(Modes[0]));

}  // namespace

extern "C" void sim_tick(std::uint64_t nowMs);

extern "C" {

void sim_init() {
    clockMode.setData({true, 12, 34, 56, true, true, "FRI 01 JAN"});
    weatherMode.setData({true, false, 18, 21, 12,
                         modes::WeatherCondition::Clear, "BARCELONA"});
    rocketMode.setData({true, "ARTEMIS", "TRACKER 1", 154, modes::LaunchStatus::Go});
    countdownMode.setDuration(5 * 60 * 1000, 0);
    stopwatchMode.reset(0);
    sim_tick(0);
}

void sim_tick(std::uint64_t nowMs) {
    modeManager.update(nowMs);
    ui.beginFrame();
    modeManager.render(ui);
    ui.endFrame();
}

const std::uint8_t* sim_framebuffer() { return framebuffer.data(); }
std::size_t sim_framebuffer_size() { return display::Framebuffer::Size; }
std::uint32_t sim_framebuffer_hash() {
    std::uint32_t hash = 2166136261u;
    for (std::size_t i = 0; i < display::Framebuffer::Size; ++i) {
        hash ^= framebuffer.data()[i];
        hash *= 16777619u;
    }
    return hash;
}
int sim_width() { return display::Framebuffer::Width; }
int sim_height() { return display::Framebuffer::Height; }

int sim_select(std::size_t index) { return modeManager.select(index) ? 1 : 0; }
std::size_t sim_active_mode() { return modeManager.activeIndex(); }
const char* sim_active_name() {
    return modeManager.active() ? modeManager.active()->name() : "NONE";
}

void sim_input(int input, std::uint64_t nowMs) {
    modeManager.handleInput(static_cast<modes::InputEvent>(input), nowMs);
}

void sim_set_clock(int hour, int minute, int second) {
    clockMode.setData({true, static_cast<std::uint8_t>(hour),
                       static_cast<std::uint8_t>(minute),
                       static_cast<std::uint8_t>(second), true, true,
                       "FRI 01 JAN"});
}

void sim_set_weather(int temperature, int high, int low, int stale) {
    weatherMode.setData({true, stale != 0, temperature, high, low,
                         modes::WeatherCondition::Clear, "BARCELONA"});
}

void sim_set_rocket(const char* mission, const char* vehicle, int seconds,
                    int status) {
    rocketMode.setData({true, mission, vehicle,
                        static_cast<std::uint64_t>(seconds),
                        static_cast<modes::LaunchStatus>(status)});
}

void sim_set_timer_duration(std::uint64_t milliseconds, std::uint64_t nowMs) {
    countdownMode.setDuration(milliseconds, nowMs);
}

int sim_push_notification(const char* title, const char* message,
                          const char* timestamp, int status) {
    modes::Notification notification;
    std::strncpy(notification.title, title ? title : "", sizeof(notification.title) - 1);
    std::strncpy(notification.message, message ? message : "", sizeof(notification.message) - 1);
    std::strncpy(notification.timestamp, timestamp ? timestamp : "", sizeof(notification.timestamp) - 1);
    notification.severity = static_cast<display::ui::Status>(status);
    return notificationsMode.push(notification) ? 1 : 0;
}

int sim_notification_count() {
    return static_cast<int>(notificationsMode.count());
}

}  // extern "C"
