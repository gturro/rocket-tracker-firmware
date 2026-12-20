#pragma once

#include <string>
#include <vector>

enum class LaunchStatus { Unknown, Go, Hold, Abort };
enum class LaunchPhase { Schedule, Countdown, Trajectory };

struct FlightPoint {
    float time;      // Seconds since launch
    float altitude;  // Meters
};

struct FlightPath {
    std::vector<FlightPoint> points;
};

struct TrajectoryData {
    FlightPath rocket;
    FlightPath stage;
    bool separated = false;
    FlightPoint separation = {0, 0};
};

struct VehicleEvent {
    std::string name;
    std::string phase;
    double durationSeconds = 5.0;
    double offsetSeconds;
};

struct Launch {
    std::string launchId;
    std::string rocketName;
    std::string missionName;
    std::string net;
    std::string location;
    double netUnixSeconds = 0;
    bool simulated = false;

    std::vector<VehicleEvent> vehicleEvents;
    TrajectoryData trajectory;
};
