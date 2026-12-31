#pragma once

#include <algorithm>
#include <cstring>
#include <string>

class WiFiClientSecure {
public:
    void setCACert(const char*) {}
    size_t readBytes(char* buffer, size_t length) {
        const size_t count = std::min(length, response.size());
        std::memcpy(buffer, response.data(), count);
        return count;
    }
    std::string response;
};
