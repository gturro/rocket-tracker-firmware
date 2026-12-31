#include "connectivity/api/ApiClient.h"
#include "services/Heartbeat.h"
#include "utils/Logger.h"

#include <cassert>
#include <cstdint>
#include <string>
#include <vector>

namespace {
bool busy = false;
bool queueAccepted = true;
bool configQueueAccepted = true;
bool resultAvailable = false;
ApiClient::Result result{};
int attempts = 0;
int configAttempts = 0;
std::string queuedId;
std::string responseBody;
std::vector<std::string> logs;

void sink(Logger::Level, const char*, const char* message) {
    logs.emplace_back(message);
}

bool logged(const char* text) {
    for (const auto& line : logs) {
        if (line.find(text) != std::string::npos) return true;
    }
    return false;
}
}

bool ApiClient::consumeResult(Operation operation, ResultHandler handler, void* context) {
    if (!resultAvailable || result.operation != operation) return false;
    handler(context, result, responseBody.c_str());
    resultAvailable = false;
    busy = false;
    return true;
}

bool ApiClient::isBusy() const { return busy; }

bool ApiClient::requestDeviceConfig() {
    ++configAttempts;
    if (!configQueueAccepted) return false;
    busy = true;
    return true;
}

bool ApiClient::postHeartbeat(const char* deviceId) {
    ++attempts;
    if (!queueAccepted) return false;
    queuedId = deviceId;
    busy = true;
    return true;
}

int main() {
    Logger logger(sink);
    ApiClient api;
    Heartbeat heartbeat(logger, "device-a");
    heartbeat.update(api, 0, false);
    assert(attempts == 0);
    busy = true;
    heartbeat.update(api, 1, true);
    assert(attempts == 0);
    busy = false;
    heartbeat.update(api, 2, true);
    assert(attempts == 1 && queuedId == "device-a");

    result = {ApiClient::Operation::NextLaunch, 200, false, false, 0};
    resultAvailable = true;
    heartbeat.update(api, 3, true);
    assert(resultAvailable && busy);
    result = {ApiClient::Operation::Heartbeat, 204, false, false, 0};
    heartbeat.update(api, 4, false);
    assert(!resultAvailable && logged("Heartbeat accepted"));

    heartbeat.update(api, 300001, true);
    assert(attempts == 1);
    heartbeat.update(api, 300002, false);
    assert(attempts == 1);
    heartbeat.update(api, 310000, true);
    assert(attempts == 2);
    result = {ApiClient::Operation::Heartbeat, 403, false, false, 0};
    resultAvailable = true;
    heartbeat.update(api, 310001, true);
    assert(logged("Heartbeat failed") && logged("403"));
    heartbeat.update(api, 315000, true);
    assert(attempts == 2);

    queueAccepted = false;
    heartbeat.update(api, 315001, true);
    assert(attempts == 3 && logged("could not be queued"));
    heartbeat.update(api, 325000, true);
    assert(attempts == 3);
    queueAccepted = true;
    heartbeat.update(api, 325001, true);
    assert(attempts == 4);
    result = {ApiClient::Operation::Heartbeat, 204, false, false, 0};
    resultAvailable = true;
    heartbeat.update(api, 325002, true);
    heartbeat.update(api, 625001, true);
    assert(attempts == 5);
    result = {ApiClient::Operation::Heartbeat, 403, false, false, 0};
    resultAvailable = true;
    heartbeat.update(api, 625002, true);
    heartbeat.update(api, 630001, true);
    assert(attempts == 5);
    heartbeat.update(api, 630002, true);
    assert(attempts == 6);

    result = {ApiClient::Operation::Heartbeat, 200, false, false, 15};
    responseBody = "{\"config\":true}";
    resultAvailable = true;
    heartbeat.update(api, 630003, true);
    assert(configAttempts == 1 && busy && logged("Fetching device config"));
    result = {ApiClient::Operation::DeviceConfig, 200, false, false, 0};
    resultAvailable = true;
    assert(api.consumeResult(ApiClient::Operation::DeviceConfig,
                             [](void*, const ApiClient::Result&, const char*) {},
                             nullptr));

    busy = false;
    Heartbeat unconfigured(logger, "CHANGE_ME");
    unconfigured.update(api, 0, true);
    unconfigured.update(api, 1, true);
    assert(attempts == 6 && logged("Configure a valid API_DEVICE_ID"));
    std::string longId(97, 'a');
    Heartbeat tooLong(logger, longId.c_str());
    tooLong.update(api, 0, true);
    assert(attempts == 6);

    Heartbeat rollover(logger, "device-b");
    const std::uint32_t start = UINT32_MAX - 1000;
    rollover.update(api, start, true);
    assert(attempts == 7);
    busy = false;
    rollover.update(api, start + 299999, true);
    assert(attempts == 7);
    rollover.update(api, start + 300000, true);
    assert(attempts == 8);

    busy = false;
    Heartbeat afterEnrollment(logger, "device-c");
    afterEnrollment.requestConfigFetch();
    afterEnrollment.update(api, 0, false);
    assert(configAttempts == 1 && attempts == 8);
    busy = true;
    afterEnrollment.update(api, 1, true);
    assert(configAttempts == 1 && attempts == 8);
    busy = false;
    configQueueAccepted = false;
    afterEnrollment.update(api, 2, true);
    assert(configAttempts == 2 && attempts == 8 && !busy);
    configQueueAccepted = true;
    afterEnrollment.update(api, 3, true);
    assert(configAttempts == 3 && attempts == 8 && busy);
    result = {ApiClient::Operation::DeviceConfig, 200, false, false, 0};
    resultAvailable = true;
    assert(api.consumeResult(ApiClient::Operation::DeviceConfig,
                             [](void*, const ApiClient::Result&, const char*) {},
                             nullptr));
    afterEnrollment.update(api, 4, true);
    assert(configAttempts == 3 && attempts == 9);
}
