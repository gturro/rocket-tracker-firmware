#include "Logger.h"

#include <cstddef>
#include <cstdarg>
#include <cstdio>

Logger::Logger(Sink sink) : sink_(sink) {}

void Logger::log(Level level, const char* message) const {
    log(level, "Application", message);
}

void Logger::log(Level level, const char* tag, const char* message) const {
    if (!sink_ || !tag || !message) {
        return;
    }

    // Bound the message and replace control characters to prevent log injection.
    char safeTag[17];
    std::size_t tagLength = 0;
    while (tagLength < sizeof(safeTag) - 1 && tag[tagLength]) {
        const unsigned char c = static_cast<unsigned char>(tag[tagLength]);
        safeTag[tagLength++] = (c >= 32 && c < 127) ? static_cast<char>(c) : '?';
    }
    safeTag[tagLength] = '\0';
    char line[MaxMessageLength + 1];
    std::size_t length = 0;
    for (std::size_t i = 0; i < MaxMessageLength && message[i]; ++i) {
        const unsigned char c = static_cast<unsigned char>(message[i]);
        line[length++] = (c >= 32 && c < 127) ? static_cast<char>(c) : '?';
    }
    line[length] = '\0';
    sink_(level, safeTag, line);
}

void Logger::logf(Level level, const char* tag, const char* format, ...) const {
    if (!sink_ || !tag || !format) return;
    char line[MaxMessageLength + 1];
    va_list args;
    va_start(args, format);
    const int result = std::vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    if (result < 0) {
        log(Level::Error, tag, "Log message formatting failed");
        return;
    }
    log(level, tag, line);
    if (static_cast<std::size_t>(result) >= sizeof(line)) {
        log(Level::Warning, tag, "Log message truncated");
    }
}
