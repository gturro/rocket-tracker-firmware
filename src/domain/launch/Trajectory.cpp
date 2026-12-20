#include "Trajectory.h"

#include <cmath>

namespace {
bool validPoint(const FlightPoint& point) {
    return std::isfinite(point.time) && std::isfinite(point.altitude) &&
           point.time >= 0 && point.altitude >= 0;
}

bool validPath(const FlightPath& path) {
    if (path.points.size() > Trajectory::MaxPoints) return false;
    for (std::size_t i = 0; i < path.points.size(); ++i) {
        if (!validPoint(path.points[i]) ||
            (i > 0 && path.points[i].time <= path.points[i - 1].time)) {
            return false;
        }
    }
    return true;
}
}

bool Trajectory::valid(const TrajectoryData& data) {
    if (!validPath(data.rocket) || !validPath(data.stage)) return false;
    if (!data.separated) return data.stage.points.empty();
    if (!validPoint(data.separation)) return false;
    if (data.stage.points.empty()) return true;
    const FlightPoint first = data.stage.points[0];
    return first.time > data.separation.time ||
           (first.time == data.separation.time &&
            first.altitude == data.separation.altitude);
}
