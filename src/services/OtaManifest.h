#pragma once

#include <cstddef>
#include <cstdint>

struct OtaManifest {
    std::uint32_t version = 0;
    char url[513] = {};
    char sha256[65] = {};
};

bool parseOtaManifest(const char* body, std::size_t length, OtaManifest& manifest);
