#pragma once

#include <Arduino.h>
#include <WiFiClientSecure.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

class ApiClient {
public:
    static constexpr size_t kMaxResponseBytes = 4096;
    static constexpr size_t kMaxDeviceIdLength = 96;

    enum class Operation : uint8_t {
        NextLaunch,
        RocketConfigurations,
        Heartbeat,
        DeviceConfig
    };

    struct Result {
        Operation operation;
        int httpStatus;
        bool transportError;
        bool responseTooLarge;
        size_t bodyLength;
    };

    ApiClient() = default;
    ApiClient(const ApiClient&) = delete;
    ApiClient& operator=(const ApiClient&) = delete;

    // The network client and token must remain valid while the worker is running.
    bool begin(WiFiClientSecure& networkClient,
               const char* baseUrl,
               const char* token,
               uint32_t timeoutMs = 3000);
    bool requestNextLaunch();
    bool requestRocketConfigurations();
    bool requestDeviceConfig();
    bool postHeartbeat(const char* deviceId);
    using ResultHandler = void (*)(void* context, const Result& result, const char* body);
    // The handler must not retain body or call back into this client.
    bool consumeResult(Operation operation, ResultHandler handler, void* context);
    bool isBusy() const;

private:
    struct Request {
        Operation operation;
        char deviceId[kMaxDeviceIdLength + 1];
    };

    static constexpr size_t kMaxBaseUrlLength = 192;
    static constexpr uint32_t kMaxTimeoutMs = 10000;
    static constexpr uint32_t kTaskStackBytes = 6144;

    static void taskEntry(void* context);
    void run();
    void execute(const Request& request);
    bool enqueue(Operation operation, const char* deviceId = nullptr);

    WiFiClientSecure* networkClient_ = nullptr;
    const char* token_ = nullptr;
    char baseUrl_[kMaxBaseUrlLength] = {};
    uint32_t timeoutMs_ = 0;
    QueueHandle_t requestQueue_ = nullptr;
    SemaphoreHandle_t resultMutex_ = nullptr;
    TaskHandle_t task_ = nullptr;

    bool busy_ = false;
    bool resultAvailable_ = false;
    Result result_ = {};
    char responseBody_[kMaxResponseBytes + 1] = {};
};
