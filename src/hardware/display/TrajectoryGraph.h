#pragma once

#include "domain/launch/Launch.h"

class U8G2;

struct FlightProgress {
    bool active = false;
    double elapsedSeconds = 0;
    bool simulated = false;
};

// Times must be strictly increasing and points must have finite, non-negative
// coordinates.
class TrajectoryGraph {
public:
    // The caller must validate the data before drawing.
    static void draw(U8G2& display, const TrajectoryData& data,
                     const FlightProgress& progress = {});
};
