#pragma once

#include <cstdint>

namespace RetryBackoff {
constexpr std::uint32_t kInitialMs = 5000;
constexpr std::uint32_t kMaximumMs = 30UL * 60UL * 1000UL;

inline std::uint32_t delay(std::uint32_t failures, std::uint32_t initialMs = kInitialMs) {
    std::uint32_t result = initialMs < kMaximumMs ? initialMs : kMaximumMs;
    while (failures > 1 && result < kMaximumMs) {
        result = result > kMaximumMs / 2 ? kMaximumMs : result * 2;
        --failures;
    }
    return result;
}
}
