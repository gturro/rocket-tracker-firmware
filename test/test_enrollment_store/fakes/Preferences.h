#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

class Preferences {
public:
    inline static std::vector<std::uint8_t> record;
    inline static bool failWrite = false;
    inline static bool failOpen = false;
    bool begin(const char*, bool) { return !failOpen; }
    void end() {}
    bool isKey(const char*) const { return !record.empty(); }
    std::size_t getBytesLength(const char*) const { return record.size(); }
    std::size_t getBytes(const char*, void* data, std::size_t length) const {
        if (length != record.size()) return 0;
        std::memcpy(data, record.data(), length);
        return length;
    }
    std::size_t putBytes(const char*, const void* data, std::size_t length) {
        if (failWrite) return 0;
        const auto* bytes = static_cast<const std::uint8_t*>(data);
        record.assign(bytes, bytes + length);
        return length;
    }
    bool remove(const char*) {
        record.clear();
        return true;
    }
};
