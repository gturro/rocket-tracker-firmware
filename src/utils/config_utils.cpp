#include "config_utils.h"
#include <cstring>

bool isConfiguredValue(const char* value) {
    return value != nullptr &&
           value[0] != '\0' &&
           std::strcmp(value, "CHANGE_ME") != 0;
}