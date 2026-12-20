#pragma once

#include <cstddef>

// The sink determines thread safety. Log only non-sensitive text and numeric
// diagnostics, never configuration, credentials, payloads, or other user data.
class Logger {
public:
    static constexpr std::size_t MaxMessageLength = 128;
    enum class Level { Debug, Info, Warning, Error };
    using Sink = void (*)(Level level, const char* tag, const char* message);

    explicit Logger(Sink sink);
    void log(Level level, const char* message) const;
    void log(Level level, const char* tag, const char* message) const;
    void logf(Level level, const char* tag, const char* format, ...) const
        __attribute__((format(printf, 4, 5)));

private:
    Sink sink_;
};
