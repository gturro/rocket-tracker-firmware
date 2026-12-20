#include "app/StartupGate.h"
#include "domain/launch/LaunchSync.h"
#include "hardware/display/DisplayManager.h"
#include "utils/Logger.h"

#include <U8g2lib.h>
#include <cassert>
#include <cstring>

namespace {
bool resultAvailable = false;
int httpStatus = 200;
int requests = 0;
int polls = 0;
const char* response = R"json({
    "id":"launch", "rocket":"Test", "mission":"Mission", "location":"Test",
    "net":"2026-12-15T12:00:00Z", "simulated":true,
    "events":[{"n":"Liftoff","p":"flight","t":0},
              {"n":"Max Q","p":"flight","t":50,"d":15}],
    "trajectory":{"rocket":[[0,0],[120,1200]],
                  "stage":[[50,500],[120,0]]}
})json";
void sink(Logger::Level, const char*, const char*) {}
}

bool ApiClient::consumeResult(Operation operation, ResultHandler handler, void* context) {
    if (!resultAvailable || operation != Operation::NextLaunch) return false;
    const size_t length = std::strlen(response);
    Result result = {Operation::NextLaunch, httpStatus, false, false, length};
    handler(context, result, response);
    resultAvailable = false;
    return true;
}
bool ApiClient::isBusy() const { return false; }
bool ApiClient::requestNextLaunch() { ++requests; return true; }
MqttClient::MqttClient(const Logger& logger) : logger_(logger) {}
MqttClient::~MqttClient() = default;
bool MqttClient::pollMessage(Message&) { ++polls; return false; }

int main() {
    constexpr double net = 1797336000;
    Logger logger(sink);
    ApiClient api;
    MqttClient mqtt(logger);
    LaunchSync launch(logger);
    launch.setRetryIntervalMs(14000);
    StartupGate startup;

    using Stage = StartupGate::Stage;
    assert(startup.stage(false, false, false) == Stage::Wifi);
    assert(startup.stage(true, false, false) == Stage::Clock);
    assert(startup.stage(true, false, true) == Stage::Clock);
    assert(requests == 0);
    assert(startup.stage(true, true, false) == Stage::Api);
    startup.update(true, false, true, false);
    launch.update(api, mqtt, 0, true, net + 60, true, false);
    assert(requests == 1 && !startup.shouldProbeMqtt(launch.hasLaunch()));
    assert(polls == 0);

    httpStatus = 503;
    resultAvailable = true;
    launch.update(api, mqtt, 1000, true, net + 61, true, false);
    assert(launch.requestFailure() == LaunchSync::RequestFailure::Http);
    assert(startup.stage(true, true, false) == Stage::Api);
    assert(!startup.shouldProbeMqtt(launch.hasLaunch()));
    launch.update(api, mqtt, 15000, true, net + 75, true, false);
    assert(requests == 2);

    httpStatus = 200;
    resultAvailable = true;
    launch.update(api, mqtt, 16000, true, net + 60, true, false);
    assert(launch.hasLaunch() && startup.shouldProbeMqtt(launch.hasLaunch()));
    assert(startup.stage(true, true, true) == Stage::Mqtt);
    startup.update(true, false, true, true);
    assert(!startup.ready());
    assert(startup.stage(true, true, true) == Stage::Mqtt);

    launch.update(api, mqtt, 17000, true, net + 60, true, false);
    assert(launch.elapsedSeconds(17000) == 60);
    assert(launch.currentEvent(17000)->name == "Max Q");
    assert(launch.phase(17000) == LaunchPhase::Trajectory);
    assert(polls == 0);

    U8G2 driver;
    DisplayManager display(driver, 250);
    assert(display.begin());
    DisplayViewModel view;
    view.page = DisplayPage::Trajectory;
    view.scheduleValidated = true;
    view.clockSynchronized = true;
    view.trajectoryValidated = true;
    view.trajectoryData = &launch.launch().trajectory;
    view.flightProgress = {true, launch.elapsedSeconds(17000), launch.launch().simulated};
    std::strcpy(view.eventName.value, launch.currentEvent(17000)->name.c_str());
    assert(display.update(view, 17000) == DisplayUpdateResult::Rendered);
    assert(driver.text.find("Max Q") != std::string::npos);
    assert(driver.text.find("T+00:01:00") != std::string::npos);
    assert(driver.filledCircles.size() == 1 && driver.filledCircles[0].x == 64);
    assert(driver.circles.size() == 1);

    startup.update(true, true, true, true);
    assert(startup.ready() && !startup.shouldProbeMqtt(launch.hasLaunch()));
    assert(startup.stage(false, false, false) == Stage::Ready);
    launch.update(api, mqtt, 18000, true, net + 61, true);
    assert(polls == 1 && launch.elapsedSeconds(18000) == 61);

    StartupGate reconnect;
    reconnect.update(true, true, false, true);
    reconnect.update(false, false, false, true);
    assert(!reconnect.mqttTested() && reconnect.shouldProbeMqtt(true));
    assert(reconnect.stage(false, true, true) == Stage::Wifi);
    assert(reconnect.stage(true, true, true) == Stage::Mqtt);

    StartupGate concluded;
    concluded.update(true, true, true, false);
    assert(concluded.stage(true, true, false) == Stage::Api);
    assert(concluded.stage(true, true, true) == Stage::Ready);
}
