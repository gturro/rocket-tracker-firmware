#include "DisplayManager.h"
#include "domain/launch/Trajectory.h"

#include <U8g2lib.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>

namespace {

void textAt(U8G2& display, int x, int y, const DisplayText& text, int maxWidth) {
    display.setCursor(x, y);
    const int charWidth = display.getStrWidth("M");
    const int maxChars = charWidth > 0 ? maxWidth / charWidth : 0;
    for (int i = 0; i < maxChars && i < static_cast<int>(sizeof(text.value)) &&
                    text.value[i] != '\0'; ++i) {
        const unsigned char c = static_cast<unsigned char>(text.value[i]);
        if (c == 0xC2 && static_cast<unsigned char>(text.value[i + 1]) == 0xB7) {
            display.write('-');
            ++i;
            continue;
        }
        display.write(c >= 32 && c <= 126 ? c : '?');
    }
}

void textAtRight(U8G2& display, int y, const DisplayText& text) {
    const int textWidth = display.getStrWidth(text.value);

    const int x = std::max(0, display.getDisplayWidth() - textWidth);

    display.setCursor(x, y);
    display.print(text.value);
}

void centered(U8G2& display, int y, const char* text) {
    const int x = std::max(0, (static_cast<int>(display.getDisplayWidth()) -
                               static_cast<int>(display.getStrWidth(text))) / 2);
    display.setCursor(x, y);
    display.print(text);
}

void largeCentered(U8G2& display, int top, int bottom, const char* text) {
    display.setFont(u8g2_font_profont17_tf);
    if (display.getStrWidth(text) > display.getDisplayWidth()) {
        display.setFont(u8g2_font_profont10_tr);
    }
    const int height = display.getAscent() - display.getDescent();
    const int y = top + (bottom - top - height) / 2;
    centered(display, y, text);
    display.setFont(u8g2_font_profont10_tr);
}

const char* statusText(LaunchStatus status) {
    switch (status) {
    case LaunchStatus::Go: return "GO";
    case LaunchStatus::Hold: return "HOLD";
    case LaunchStatus::Abort: return "ABORT";
    default: return "UNKNOWN";
    }
}

int statusWidth(U8G2& display, const DisplayViewModel& view) {
    return view.statusValidated ? display.getStrWidth(statusText(view.status)) + 6 : 0;
}

void statusBadge(U8G2& display, const DisplayViewModel& view, int y) {
    if (!view.statusValidated) return;
    const int width = statusWidth(display, view);
    const int x = display.getDisplayWidth() - width;
    display.drawRFrame(x, y, width, 10, 1);
    display.setCursor(x + 3, y + 1);
    display.print(statusText(view.status));
}

void scheduledDate(const DisplayViewModel& view, char* output, std::size_t capacity) {
    const std::time_t timestamp = static_cast<std::time_t>(view.netUnixSeconds);
    std::tm local = {};
    if (!view.timezoneReady || static_cast<std::int64_t>(timestamp) != view.netUnixSeconds ||
        localtime_r(&timestamp, &local) == nullptr) {
        std::snprintf(output, capacity, "TIME UNAVAILABLE");
        return;
    }
    char date[16] = {};
    if (view.dateFormat == DeviceConfig::DateFormat::Iso) {
        if (std::strftime(date, sizeof(date), "%Y-%m-%d", &local) == 0) {
            std::snprintf(output, capacity, "TIME UNAVAILABLE");
            return;
        }
    } else {
        const int first = view.dateFormat == DeviceConfig::DateFormat::MonthDay
                              ? local.tm_mon + 1 : local.tm_mday;
        const int second = view.dateFormat == DeviceConfig::DateFormat::MonthDay
                               ? local.tm_mday : local.tm_mon + 1;
        std::snprintf(date, sizeof(date), "%02d/%02d", first, second);
    }
    if (view.time24Hour) {
        std::snprintf(output, capacity, "%s %02d:%02d", date, local.tm_hour, local.tm_min);
    } else {
        const int hour = local.tm_hour % 12 == 0 ? 12 : local.tm_hour % 12;
        std::snprintf(output, capacity, "%s %02d:%02d %s", date, hour, local.tm_min,
                      local.tm_hour < 12 ? "am" : "pm");
    }
}

void formatHours(char* output, std::size_t capacity, const char* prefix,
                 std::uint64_t seconds) {
    std::snprintf(output, capacity, "%s%02llu:%02llu:%02llu", prefix,
                  static_cast<unsigned long long>(seconds / 3600),
                  static_cast<unsigned long long>((seconds / 60) % 60),
                  static_cast<unsigned long long>(seconds % 60));
}

bool changed(const DisplayViewModel& a, const DisplayViewModel& b) {
    return a.page != b.page || a.initializing != b.initializing ||
           std::memcmp(&a.diagnosticPageText.wifiValue, &b.diagnosticPageText.wifiValue, sizeof(a.diagnosticPageText.wifiValue)) != 0 ||
           std::memcmp(&a.diagnosticPageText.mqttValue, &b.diagnosticPageText.mqttValue, sizeof(a.diagnosticPageText.mqttValue)) != 0 ||
           std::memcmp(&a.diagnosticPageText.apiValue, &b.diagnosticPageText.apiValue, sizeof(a.diagnosticPageText.apiValue)) != 0 ||
           std::memcmp(&a.diagnosticPageText.clockValue, &b.diagnosticPageText.clockValue, sizeof(a.diagnosticPageText.clockValue)) != 0 ||
           std::memcmp(&a.diagnosticPageText.diagnosticValue, &b.diagnosticPageText.diagnosticValue, sizeof(a.diagnosticPageText.diagnosticValue)) != 0 ||
           std::memcmp(&a.wifiSetupName, &b.wifiSetupName, sizeof(a.wifiSetupName)) != 0 ||
           std::memcmp(&a.wifiSetupPassword, &b.wifiSetupPassword, sizeof(a.wifiSetupPassword)) != 0 ||
           std::memcmp(&a.wifiSetupIp, &b.wifiSetupIp, sizeof(a.wifiSetupIp)) != 0 ||
           std::memcmp(&a.enrollmentCode, &b.enrollmentCode, sizeof(a.enrollmentCode)) != 0 ||
           std::memcmp(&a.enrollmentSite, &b.enrollmentSite, sizeof(a.enrollmentSite)) != 0 ||
           std::memcmp(&a.enrollmentStatus, &b.enrollmentStatus, sizeof(a.enrollmentStatus)) != 0 ||
           a.scheduleValidated != b.scheduleValidated ||
           a.clockSynchronized != b.clockSynchronized || a.timezoneReady != b.timezoneReady ||
           a.timezoneRevision != b.timezoneRevision ||
           a.time24Hour != b.time24Hour || a.dateFormat != b.dateFormat ||
           a.netUnixSeconds != b.netUnixSeconds || a.statusValidated != b.statusValidated ||
           a.status != b.status || a.trajectoryValidated != b.trajectoryValidated ||
           a.trajectoryData != b.trajectoryData ||
           a.flightProgress.simulated != b.flightProgress.simulated ||
           std::memcmp(&a.rocketName, &b.rocketName, sizeof(a.rocketName)) != 0 ||
           std::memcmp(&a.missionName, &b.missionName, sizeof(a.missionName)) != 0 ||
           std::memcmp(&a.location, &b.location, sizeof(a.location)) != 0 ||
           std::memcmp(&a.eventName, &b.eventName, sizeof(a.eventName)) != 0;
}

void drawDiagnostics(U8G2& display, const DisplayViewModel& view) {
    const int width = display.getDisplayWidth();
    display.setFont(u8g2_font_profont11_tr);
    textAt(display, 2, 0, view.diagnosticPageText.title, width);
    textAtRight(display, 0, view.diagnosticPageText.mode);

    display.drawHLine(0, 12, width);

    display.setFont(u8g2_font_profont10_tr);
    textAt(display, 8, 16, view.diagnosticPageText.wifiTitle, width);
    textAt(display, 8, 24, view.diagnosticPageText.clockTitle, width);
    textAt(display, 8, 32, view.diagnosticPageText.apiTitle, width);
    textAt(display, 8, 42, view.diagnosticPageText.mqttTitle, width);

    textAt(display, 100, 16, view.diagnosticPageText.wifiValue, width);
    textAt(display, 100, 24, view.diagnosticPageText.clockValue, width);
    textAt(display, 100, 32, view.diagnosticPageText.apiValue, width);
    textAt(display, 100, 42, view.diagnosticPageText.mqttValue, width);

    display.drawHLine(0, 54, width);

    display.setFont(u8g2_font_4x6_tr);
    textAt(display, 2, 56, view.diagnosticPageText.diagnosticValue, width);
    display.setFont(u8g2_font_profont10_tr);
}

void drawWifiSetup(U8G2& display, const DisplayViewModel& view) {
    const int width = display.getDisplayWidth();
    display.setFont(u8g2_font_profont10_tr);
    centered(display, 0, "WIFI SETUP");
    display.setCursor(0, 12);
    display.print("Connect to:");
    textAt(display, 0, 22, view.wifiSetupName, width);
    display.setCursor(0, 32);
    display.print("Password:");
    textAt(display, 60, 32, view.wifiSetupPassword, width - 60);
    display.setCursor(0, 44);
    display.print("Open in browser:");
    textAt(display, 0, 54, view.wifiSetupIp, width);
}

void drawEnrollment(U8G2& display, const DisplayViewModel& view) {
    const int width = display.getDisplayWidth();
    display.setFont(u8g2_font_profont10_tr);
    centered(display, 2, "DEVICE ENROLLMENT");
    textAt(display, 0, 16, view.enrollmentStatus, width);
    display.setFont(u8g2_font_profont17_tf);
    centered(display, 30, view.enrollmentCode.value);
    display.setFont(u8g2_font_profont10_tr);
    textAt(display, 0, 54, view.enrollmentSite, width);
}

void drawSchedule(U8G2& display, const DisplayViewModel& view) {
    const int width = display.getDisplayWidth();
    char text[48];
    textAt(display, 0, 0, view.rocketName, width);
    textAt(display, 0, 8, view.location, width);
    if (view.clockSynchronized) {
        const std::uint64_t minutes = view.secondsRemaining / 60 +
                                       (view.secondsRemaining % 60 != 0);
        std::snprintf(text, sizeof(text), "%02lluD:%02lluh:%02llum",
                      static_cast<unsigned long long>(minutes / 1440),
                      static_cast<unsigned long long>((minutes / 60) % 24),
                      static_cast<unsigned long long>(minutes % 60));
    } else {
        std::snprintf(text, sizeof(text), "--D:--h:--m");
    }
    largeCentered(display, 16, 56, text);
    scheduledDate(view, text, sizeof(text));
    centered(display, 56, text);
}

void drawCountdown(U8G2& display, const DisplayViewModel& view) {
    const int width = display.getDisplayWidth();
    char text[48];
    textAt(display, 0, 0, view.rocketName, width);
    textAt(display, 0, 8, view.eventName, width);
    if (view.clockSynchronized) {
        formatHours(text, sizeof(text), "T-", view.secondsRemaining);
    } else {
        std::snprintf(text, sizeof(text), "T--:--:--");
    }
    largeCentered(display, 16, 54, text);
    textAt(display, 0, 48, view.missionName, width);
    textAt(display, 0, 56, view.location, width);
    statusBadge(display, view, 54);
}

void drawTrajectory(U8G2& display, const DisplayViewModel& view) {
    const int width = display.getDisplayWidth();
    char text[48];
    textAt(display, 0, 0, view.rocketName, width - statusWidth(display, view));
    textAt(display, 0, 8, view.eventName, width);
    statusBadge(display, view, 54);
    if (view.trajectoryValidated) {
        TrajectoryGraph::draw(display, *view.trajectoryData, view.flightProgress);
    } else {
        centered(display, 24, "TRAJECTORY UNAVAILABLE");
    }
    display.setFont(u8g2_font_profont10_tr);
    display.setFontPosTop();
    if (view.flightProgress.simulated) {
        display.setCursor(0, 56);
        display.print("SIMULATED");
    }
    if (view.flightProgress.active && std::isfinite(view.flightProgress.elapsedSeconds) &&
        view.flightProgress.elapsedSeconds >= 0 &&
        view.flightProgress.elapsedSeconds < 1e12) {
        formatHours(text, sizeof(text), "T+",
                    static_cast<std::uint64_t>(view.flightProgress.elapsedSeconds));
    } else {
        std::snprintf(text, sizeof(text), "T+--:--:--");
    }
    display.setCursor(0, 56);
    display.print(text);
}

void drawPage(U8G2& display, const DisplayViewModel& view) {
    if (view.page == DisplayPage::Diagnostics) {
        drawDiagnostics(display, view);
    } else if (view.page == DisplayPage::WifiSetup) {
        drawWifiSetup(display, view);
    } else if (view.page == DisplayPage::Enrollment) {
        drawEnrollment(display, view);
    } else if (!view.scheduleValidated) {
        centered(display, 24, "SCHEDULE UNAVAILABLE");
    } else if (view.page == DisplayPage::Schedule) {
        drawSchedule(display, view);
    } else if (view.page == DisplayPage::Countdown) {
        drawCountdown(display, view);
    } else if (view.page == DisplayPage::Trajectory) {
        drawTrajectory(display, view);
    }
}

}  // namespace

DisplayManager::DisplayManager(U8G2& display, std::uint32_t minimumRefreshMs)
    : display_(display), minimumRefreshMs_(minimumRefreshMs) {}

bool DisplayManager::begin(std::uint8_t address) {
    display_.setI2CAddress(static_cast<std::uint8_t>(address << 1));
    initialized_ = display_.begin();
    hasRefreshed_ = false;
    return initialized_;
}

DisplayUpdateResult DisplayManager::update(const DisplayViewModel& view,
                                           std::uint32_t nowMs) {
    if (!initialized_) return DisplayUpdateResult::NotInitialized;

    const std::uint32_t interval = std::max<std::uint32_t>(minimumRefreshMs_,
        view.page == DisplayPage::Schedule ? 60000u : 1000u);
    if (hasRefreshed_ && !changed(view, lastView_) &&
        static_cast<std::uint32_t>(nowMs - lastRefreshMs_) < interval) {
        return DisplayUpdateResult::Throttled;
    }
    if (view.page == DisplayPage::Trajectory && view.trajectoryValidated &&
        (!view.trajectoryData || !Trajectory::valid(*view.trajectoryData))) {
        return DisplayUpdateResult::InvalidTrajectory;
    }

    display_.clearBuffer();
    display_.setDrawColor(1);
    display_.setFont(u8g2_font_profont10_tr);
    display_.setFontPosTop();
    drawPage(display_, view);

    display_.sendBuffer();
    lastRefreshMs_ = nowMs;
    lastView_ = view;
    hasRefreshed_ = true;
    return DisplayUpdateResult::Rendered;
}