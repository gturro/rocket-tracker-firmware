#pragma once

#include <Arduino.h>

class DNSServer {
public:
    inline static bool startResult = true;
    template <typename T> bool start(int, const char*, const T&) { return startResult; }
    void stop() {}
    void processNextRequest() {}
};
