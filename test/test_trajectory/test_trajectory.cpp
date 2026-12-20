#include "../../src/hardware/display/DisplayManager.h"
#include "../../src/domain/launch/Trajectory.h"
#include <U8g2lib.h>

#include <cassert>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <limits>

namespace {
bool hasPixel(const U8G2& display, int x, int y) {
    for (const auto& pixel : display.pixels) {
        if (pixel.x == x && pixel.y == y) return true;
    }
    return false;
}

const U8G2::PrintedText& printed(const U8G2& display, const char* text) {
    for (const auto& entry : display.printed) {
        if (entry.value == text) return entry;
    }
    assert(false);
    std::abort();
}
}

int main() {
    assert(setenv("TZ", "CET-1CEST,M3.5.0/2,M10.5.0/3", 1) == 0);
    tzset();
    U8G2 driver;
    DisplayManager display(driver, 250);
    DisplayViewModel view;
    assert(display.update(view, 0) == DisplayUpdateResult::NotInitialized);
    driver.beginResult = false;
    assert(!display.begin());
    assert(display.update(view, 0) == DisplayUpdateResult::NotInitialized);
    driver.beginResult = true;
    assert(display.begin(0x3d));
    assert(driver.address == 0x7a);
    assert(display.update(view, 1000) == DisplayUpdateResult::Rendered);
    assert(driver.text.find("SCHEDULE UNAVAILABLE") != std::string::npos);

    view.page = DisplayPage::Diagnostics;
    view.initializing = true;
    std::strcpy(view.wifiDiagnostic.value, "WIFI: SEARCHING");
    std::strcpy(view.mqttDiagnostic.value, "MQTT: WAIT WIFI");
    std::strcpy(view.apiDiagnostic.value, "API: WAITING");
    std::strcpy(view.clockDiagnostic.value, "CLOCK: WAIT WIFI");
    std::strcpy(view.diagnosticAction.value, "RETRYING...");
    assert(display.update(view, 1000) == DisplayUpdateResult::Rendered);
    assert(driver.text.find("INITIALIZING") != std::string::npos);
    assert(driver.text.find("WIFI: SEARCHING") != std::string::npos);
    assert(driver.text.find("MQTT: WAIT WIFI") != std::string::npos);
    view.initializing = false;
    std::strcpy(view.apiDiagnostic.value, "API: SAME LAUNCH");
    std::strcpy(view.diagnosticMessage.value, "SAME LAUNCH ID");
    assert(display.update(view, 1000) == DisplayUpdateResult::Rendered);
    assert(driver.text.find("LAUNCH RETRY") != std::string::npos);
    assert(driver.text.find("SAME LAUNCH ID") != std::string::npos);
    assert(driver.text.find("RETRYING...") != std::string::npos);

    view.page = DisplayPage::Schedule;
    view.scheduleValidated = true;
    view.clockSynchronized = true;
    view.timezoneReady = true;
    view.netUnixSeconds = 1797336000;
    view.secondsRemaining = 86400 + 7200 + 180;
    std::strcpy(view.rocketName.value, "Falcon 9");
    std::strcpy(view.location.value, "LOCATION TBD");
    assert(display.update(view, 1001) == DisplayUpdateResult::Rendered);
    assert(driver.text.find("Falcon 9") != std::string::npos);
    assert(driver.text.find("LOCATION TBD") != std::string::npos);
    const auto& scheduled = printed(driver, "01D:02h:03m");
    assert(scheduled.font == u8g2_font_profont17_tf);
    driver.setFont(scheduled.font);
    assert(scheduled.position.x == (128 - driver.getStrWidth("01D:02h:03m")) / 2);
    assert(scheduled.position.y == 28);
    assert(printed(driver, "15/12 01:00 pm").position.y == 56);
    --view.secondsRemaining;
    assert(display.update(view, 61000) == DisplayUpdateResult::Throttled);
    assert(display.update(view, 61001) == DisplayUpdateResult::Rendered);

    view.netUnixSeconds = 1784116800;
    view.secondsRemaining = 100000ULL * 86400 + 7200 + 180;
    assert(display.update(view, 61002) == DisplayUpdateResult::Rendered);
    printed(driver, "15/07 02:00 pm");
    const auto& longSchedule = printed(driver, "100000D:02h:03m");
    assert(longSchedule.font == u8g2_font_profont10_tr);
    driver.setFont(longSchedule.font);
    assert(longSchedule.position.x == (128 - driver.getStrWidth("100000D:02h:03m")) / 2);
    assert(longSchedule.position.y == 30);
    view.secondsRemaining = 86400 + 7200 + 180;
    view.netUnixSeconds = 1774744200;
    assert(display.update(view, 61003) == DisplayUpdateResult::Rendered);
    printed(driver, "29/03 01:30 am");
    view.netUnixSeconds = 1774747800;
    assert(display.update(view, 61004) == DisplayUpdateResult::Rendered);
    printed(driver, "29/03 03:30 am");
    view.clockSynchronized = false;
    view.timezoneReady = false;
    assert(display.update(view, 61005) == DisplayUpdateResult::Rendered);
    printed(driver, "--D:--h:--m");
    printed(driver, "TIME UNAVAILABLE");

    view.page = DisplayPage::Countdown;
    view.clockSynchronized = true;
    view.statusValidated = true;
    view.status = LaunchStatus::Hold;
    view.secondsRemaining = 3661;
    std::strcpy(view.eventName.value, "Fueling");
    assert(display.update(view, 61006) == DisplayUpdateResult::Rendered);
    assert(driver.text.find("Fueling") != std::string::npos);
    const auto& countdown = printed(driver, "T-01:01:01");
    assert(countdown.font == u8g2_font_profont17_tf);
    driver.setFont(countdown.font);
    assert(countdown.position.x == (128 - driver.getStrWidth("T-01:01:01")) / 2);
    assert(countdown.position.y == 27);
    assert(printed(driver, "HOLD").position.y == 55);
    assert(driver.frame.y0 == 54);
    --view.secondsRemaining;
    assert(display.update(view, 62005) == DisplayUpdateResult::Throttled);
    assert(display.update(view, 62006) == DisplayUpdateResult::Rendered);
    printed(driver, "T-01:01:00");
    view.status = LaunchStatus::Go;
    assert(display.update(view, 62007) == DisplayUpdateResult::Rendered);
    printed(driver, "GO");
    TrajectoryData shown;
    shown.rocket.points = {{0, 0}, {40, 6600}, {90, 12400}};
    shown.stage.points = {{40, 6600}, {85, 0}};
    shown.separated = true;
    shown.separation = {40, 6600};
    view.page = DisplayPage::Trajectory;
    view.trajectoryValidated = true;
    view.trajectoryData = &shown;
    view.flightProgress = {true, 0, true};
    view.status = LaunchStatus::Abort;
    std::strcpy(view.eventName.value, "Liftoff");
    assert(display.update(view, 62008) == DisplayUpdateResult::Rendered);
    assert(driver.text.find("Liftoff") != std::string::npos);
    assert(printed(driver, "ABORT").position.y == 1);
    assert(printed(driver, "SIMULATED").position.y == 56);
    assert(printed(driver, "T+00:00:00").position.y == 56);
    assert(!driver.lines.empty());
    assert(driver.filledCircles.size() == 1);
    assert(driver.filledCircles[0].x == 0 && driver.filledCircles[0].y == 53);
    assert(driver.circles.empty());
    view.flightProgress.elapsedSeconds = 40;
    assert(display.update(view, 63008) == DisplayUpdateResult::Rendered);
    printed(driver, "T+00:00:40");
    assert(driver.filledCircles.size() == 1);
    assert(driver.filledCircles[0].x == 56 && driver.filledCircles[0].y == 27);
    assert(driver.circles.size() == 1);
    assert(driver.circles[0].x == 56 && driver.circles[0].y == 27);
    const int flushes = driver.flushes;
    shown.rocket.points[1].time = 0;
    assert(display.update(view, 64008) == DisplayUpdateResult::InvalidTrajectory);
    assert(driver.flushes == flushes);

    driver.clearBuffer();
    TrajectoryData data;
    TrajectoryGraph::draw(driver, data);
    assert(driver.text.find("NO FLIGHT DATA") != std::string::npos);

    driver.clearBuffer();
    data.rocket.points = {{0, 0}, {40, 6600}, {90, 12400}};
    data.stage.points = {{45, 6550}, {85, 0}};
    data.separated = true;
    data.separation = {40, 6600};
    assert(Trajectory::valid(data));
    TrajectoryGraph::draw(driver, data);
    assert(driver.lines.back().x1 == 127 && driver.lines.back().y1 == 19);
    assert(hasPixel(driver, 56, 27));
    assert(driver.circles.size() == 1);
    assert(driver.circles[0].x == 56 && driver.circles[0].y == 27);

    driver.clearBuffer();
    FlightProgress progress;
    progress.active = true;
    progress.simulated = true;
    progress.elapsedSeconds = 0;
    TrajectoryGraph::draw(driver, data, progress);
    assert(driver.circles.empty());
    assert(driver.filledCircles.size() == 1);
    assert(driver.filledCircles[0].x == 0 && driver.filledCircles[0].y == 53);

    driver.clearBuffer();
    progress.elapsedSeconds = 40;
    TrajectoryGraph::draw(driver, data, progress);
    assert(driver.circles.size() == 1);
    assert(driver.circles[0].x == 56 && driver.circles[0].y == 27);
    assert(driver.filledCircles.size() == 1);
    assert(driver.filledCircles[0].x == 56 && driver.filledCircles[0].y == 27);

    data.separated = false;
    assert(!Trajectory::valid(data));
    data = {};
    data.rocket.points = {{0, 0}, {0, 1}};
    assert(!Trajectory::valid(data));
    data.rocket.points = {{0, std::numeric_limits<float>::quiet_NaN()}};
    assert(!Trajectory::valid(data));

    data = {};
    data.rocket.points = {{0, 0}, {36, 535}, {153, 5800}, {720, 20000}};
    data.stage.points = {{153, 5800}, {500, 0}};
    data.separated = true;
    data.separation = {153, 5800};
    progress.elapsedSeconds = 36;
    driver.clearBuffer();
    TrajectoryGraph::draw(driver, data, progress);
    assert(driver.filledCircles[0].x == 6);
    assert(53 - driver.filledCircles[0].y > driver.filledCircles[0].x);
    progress.elapsedSeconds = 153;
    driver.clearBuffer();
    TrajectoryGraph::draw(driver, data, progress);
    assert(driver.circles.size() == 1 && driver.circles[0].x == 27);
}
