#pragma once

#include <cstdint>

#include "../../config/DeviceConfig.h"
#include "TrajectoryGraph.h"

class U8G2;

enum class DisplayPage {
    Diagnostics,
    WifiSetup,
    Enrollment,
    Schedule,
    Countdown,
    Trajectory
};

// Fixed-width text is bounded even when it is not NUL-terminated.
struct DisplayText {
    char value[31] = {};
};

struct DiagnosticPageText {
    DisplayText title;
    DisplayText mode;
    DisplayText wifiTitle;
    DisplayText mqttTitle;
    DisplayText apiTitle;
    DisplayText clockTitle;
    DisplayText wifiValue;
    DisplayText mqttValue;
    DisplayText apiValue;
    DisplayText clockValue;
    DisplayText diagnosticValue;
    DisplayText diagnosticActionValue;
};

struct DisplayViewModel {

    DisplayPage page = DisplayPage::Schedule;
    bool initializing = false;
    DiagnosticPageText diagnosticPageText;
    DisplayText wifiSetupName;
    DisplayText wifiSetupPassword;
    DisplayText wifiSetupIp;
    DisplayText enrollmentCode;
    DisplayText enrollmentSite;
    DisplayText enrollmentStatus;
    bool scheduleValidated = false;
    DisplayText rocketName;
    DisplayText missionName;
    DisplayText location;
    DisplayText eventName;
    std::int64_t netUnixSeconds = 0;
    bool timezoneReady = false;
    std::uint32_t timezoneRevision = 0;
    bool time24Hour = false;
    DeviceConfig::DateFormat dateFormat = DeviceConfig::DateFormat::DayMonth;
    bool clockSynchronized = false;
    std::uint64_t secondsRemaining = 0;

    bool statusValidated = false;
    LaunchStatus status = LaunchStatus::Go;

    bool trajectoryValidated = false;
    const TrajectoryData* trajectoryData = nullptr;
    FlightProgress flightProgress;
};

enum class DisplayUpdateResult {
    NotInitialized,
    Throttled,
    InvalidTrajectory,
    Rendered
};

class DisplayManager {
public:
    // Initialize I2C first; the caller owns the 128x64 driver. A successful
    // driver begin does not establish that an OLED is physically responding.
    explicit DisplayManager(U8G2& display,
                            std::uint32_t minimumRefreshMs = 1000);
    bool begin(std::uint8_t address = 0x3c);
    // Call again with the latest view after throttling; no model is retained.
    // Invalid trajectory data is rejected without changing the display.
    // nowMs is a wrapping monotonic millisecond counter.
    DisplayUpdateResult update(const DisplayViewModel& view,
                               std::uint32_t nowMs);
private:
    U8G2& display_;
    std::uint32_t minimumRefreshMs_;
    std::uint32_t lastRefreshMs_ = 0;
    bool initialized_ = false;
    bool hasRefreshed_ = false;
    DisplayViewModel lastView_;
};