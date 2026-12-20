#pragma once

#include "Launch.h"
#include <cstddef>

namespace Trajectory {
constexpr std::size_t MaxPoints = 128;
bool valid(const TrajectoryData& data);
}
