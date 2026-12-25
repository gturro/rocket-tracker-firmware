#pragma once

#include <cstdint>
#include <string>

class String : public std::string {
public:
    using std::string::string;
    String() = default;
    String(const std::string& value) : std::string(value) {}
    String(int value) : std::string(std::to_string(value)) {}
    void replace(const char* from, const char* to) {
        std::size_t pos = 0;
        while ((pos = find(from, pos)) != npos) {
            std::string::replace(pos, std::string(from).size(), to);
            pos += std::string(to).size();
        }
    }
    String substring(std::size_t start) const { return substr(start); }
};

std::uint32_t millis();
