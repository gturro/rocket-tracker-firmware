#pragma once

#include <stddef.h>
#include <stdint.h>

class FactoryIdentity {
public:
    bool load();
    bool isAvailable() const { return available_; }
    const char* factoryId() const { return factoryId_; }
    bool sign(const uint8_t* message, size_t messageLength,
              char* proof, size_t proofCapacity) const;

private:
    char factoryId_[129] = {};
    uint8_t privateKey_[32] = {};
    bool available_ = false;
};
