#pragma once

#include "Launch.h"
#include <cstddef>

class LaunchParser {
public:
    static bool parse(const char* body, std::size_t length, Launch& launch, const char*& error);
};
