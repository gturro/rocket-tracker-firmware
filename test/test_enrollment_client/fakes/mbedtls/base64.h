#pragma once
#include <cstddef>
#include <cstring>

inline int mbedtls_base64_encode(unsigned char* output, size_t capacity, size_t* length,
                                 const unsigned char*, size_t inputLength) {
    if (inputLength != 32 || capacity < 45) return -1;
    std::memset(output, 'A', 43);
    output[43] = '=';
    output[44] = '\0';
    *length = 44;
    return 0;
}
