#include "EspLogSink.h"

#include <Arduino.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include <atomic>
#include <cstdio>

namespace {
constexpr const char* kTag = "Application";
constexpr UBaseType_t kQueueLength = 16;
constexpr std::size_t kMaxTagLength = 16;
constexpr std::size_t kMaxMessageLength = Logger::MaxMessageLength;

struct LogEntry {
    Logger::Level level;
    char tag[kMaxTagLength + 1];
    char message[kMaxMessageLength + 1];
};

QueueHandle_t queue = nullptr;
std::atomic<unsigned> dropped{0};
std::atomic<unsigned> formatErrors{0};
std::atomic<unsigned> truncated{0};

bool enabled(Logger::Level level) {
    switch (level) {
    case Logger::Level::Debug: return ARDUHAL_LOG_LEVEL >= 4;
    case Logger::Level::Info: return ARDUHAL_LOG_LEVEL >= 3;
    case Logger::Level::Warning: return ARDUHAL_LOG_LEVEL >= 2;
    case Logger::Level::Error: return ARDUHAL_LOG_LEVEL >= 1;
    }
    return false;
}

void sanitize(char* text) {
    for (; *text; ++text) {
        const unsigned char c = static_cast<unsigned char>(*text);
        if (c < 32 || c >= 127) *text = '?';
    }
}

void emit(Logger::Level level, const char* tag, const char* message) {
    switch (level) {
    case Logger::Level::Debug: ESP_LOGD(tag, "%s", message); break;
    case Logger::Level::Info: ESP_LOGI(tag, "%s", message); break;
    case Logger::Level::Warning: ESP_LOGW(tag, "%s", message); break;
    case Logger::Level::Error: ESP_LOGE(tag, "%s", message); break;
    }
}
}

bool beginEspLogQueue() {
    if (queue != nullptr) return true;
    queue = xQueueCreate(kQueueLength, sizeof(LogEntry));
    return queue != nullptr;
}

void espLogSink(Logger::Level level, const char* tag, const char* message) {
    if (!enabled(level)) return;
    if (queue == nullptr) {
        dropped.fetch_add(1, std::memory_order_relaxed);
        return;
    }

    LogEntry entry = {};
    entry.level = level;
    const int tagResult = std::snprintf(entry.tag, sizeof(entry.tag), "%s", tag);
    const int result = std::snprintf(entry.message, sizeof(entry.message), "%s", message);
    if (tagResult < 0 || result < 0) {
        formatErrors.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    sanitize(entry.tag);
    sanitize(entry.message);
    if (xQueueSend(queue, &entry, 0) != pdTRUE) {
        dropped.fetch_add(1, std::memory_order_relaxed);
    } else if (static_cast<std::size_t>(result) >= sizeof(entry.message) ||
               static_cast<std::size_t>(tagResult) >= sizeof(entry.tag)) {
        truncated.fetch_add(1, std::memory_order_relaxed);
    }
}

void drainEspLogQueue() {
    if (queue == nullptr) return;
    LogEntry entry;
    for (UBaseType_t i = 0; i < kQueueLength && xQueueReceive(queue, &entry, 0) == pdTRUE; ++i) {
        emit(entry.level, entry.tag, entry.message);
    }
    const unsigned lost = dropped.exchange(0, std::memory_order_relaxed);
    if (lost != 0) {
        ESP_LOGW(kTag, "Log queue dropped %u messages", lost);
    }
    const unsigned errors = formatErrors.exchange(0, std::memory_order_relaxed);
    if (errors != 0) {
        ESP_LOGW(kTag, "Failed to format %u log messages", errors);
    }
    const unsigned shortened = truncated.exchange(0, std::memory_order_relaxed);
    if (shortened != 0) {
        ESP_LOGW(kTag, "Truncated %u log messages", shortened);
    }
}
