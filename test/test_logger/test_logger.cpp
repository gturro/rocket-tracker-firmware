#include "utils/EspLogSink.h"
#include <esp_log.h>
#include <freertos/queue.h>

#include <cassert>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct FakeQueue {
    std::mutex mutex;
    std::size_t capacity;
    std::size_t itemSize;
    std::deque<std::vector<unsigned char>> entries;
};

namespace {
struct Record {
    FakeEspLevel level;
    std::string tag;
    std::string message;
};
std::vector<Record> logs;
FakeQueue fakeQueue;
bool failCreate = false;
}

QueueHandle_t xQueueCreate(UBaseType_t length, std::size_t itemSize) {
    if (failCreate) return nullptr;
    fakeQueue.capacity = length;
    fakeQueue.itemSize = itemSize;
    return &fakeQueue;
}

BaseType_t xQueueSend(QueueHandle_t queue, const void* item, unsigned timeout) {
    assert(timeout == 0);
    std::lock_guard<std::mutex> lock(queue->mutex);
    if (queue->entries.size() == queue->capacity) return 0;
    const auto* bytes = static_cast<const unsigned char*>(item);
    queue->entries.emplace_back(bytes, bytes + queue->itemSize);
    return pdTRUE;
}

BaseType_t xQueueReceive(QueueHandle_t queue, void* item, unsigned timeout) {
    assert(timeout == 0);
    std::lock_guard<std::mutex> lock(queue->mutex);
    if (queue->entries.empty()) return 0;
    std::memcpy(item, queue->entries.front().data(), queue->itemSize);
    queue->entries.pop_front();
    return pdTRUE;
}

void fakeEspLog(FakeEspLevel level, const char* tag, const char* format, ...) {
    char message[300];
    va_list args;
    va_start(args, format);
    std::vsnprintf(message, sizeof(message), format, args);
    va_end(args);
    logs.push_back({level, tag, message});
}

int main() {
    Logger logger(espLogSink);
    logger.log(Logger::Level::Info, "before initialization");
    failCreate = true;
    assert(!beginEspLogQueue());
    failCreate = false;
    assert(beginEspLogQueue());
    assert(beginEspLogQueue());
    drainEspLogQueue();
    assert(logs.size() == 1 && logs[0].message == "Log queue dropped 1 messages");
    logs.clear();

    logger.log(Logger::Level::Debug, "debug");
    logger.log(Logger::Level::Info, "info");
    logger.log(Logger::Level::Warning, "warning");
    logger.log(Logger::Level::Error, "error");
    char mutableMessage[] = "100% complete\nnext\tline";
    logger.log(Logger::Level::Info, mutableMessage);
    mutableMessage[0] = 'X';
    const std::string longMessage(150, 'x');
    logger.log(Logger::Level::Info, longMessage.c_str());
    logger.log(Logger::Level::Info, nullptr);
    logger.logf(Logger::Level::Info, "MQTT", "event %d", 42);
    assert(logs.empty());
    drainEspLogQueue();
    assert(logs.size() == 7);
    assert(logs[0].level == FakeEspLevel::Debug && logs[0].message == "debug");
    assert(logs[1].level == FakeEspLevel::Info && logs[1].message == "info");
    assert(logs[2].level == FakeEspLevel::Warning && logs[2].message == "warning");
    assert(logs[3].level == FakeEspLevel::Error && logs[3].message == "error");
    assert(logs[4].message == "100% complete?next?line");
    assert(logs[5].message == std::string(128, 'x'));
    assert(logs[6].tag == "MQTT" && logs[6].message == "event 42");

    logs.clear();
    const std::string oversized(300, 'y');
    logger.logf(Logger::Level::Info, "MQTT", "%s", oversized.c_str());
    drainEspLogQueue();
    assert(logs.size() == 2);
    assert(logs[0].message == std::string(128, 'y'));
    assert(logs[1].message == "Log message truncated");

    logs.clear();
    auto producer = [&logger] {
        for (int i = 0; i < 16; ++i) {
            logger.logf(Logger::Level::Info, "MQTT", "event %d", i);
        }
    };
    std::thread first(producer);
    std::thread second(producer);
    first.join();
    second.join();
    drainEspLogQueue();
    assert(logs.size() == 17);
    assert(logs.back().level == FakeEspLevel::Warning);
    assert(logs.back().message == "Log queue dropped 16 messages");
    logs.clear();
    drainEspLogQueue();
    assert(logs.empty());
}
