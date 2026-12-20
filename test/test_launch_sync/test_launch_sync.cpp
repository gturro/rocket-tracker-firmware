#include "../../src/domain/launch/LaunchSync.h"
#include "../../src/utils/Logger.h"
#include "../../src/app/StartupGate.h"

#include <cassert>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {
std::string response;
bool available = true;
bool busy = false;
bool acceptRequest = true;
int httpStatus = 200;
bool transportError = false;
bool responseTooLarge = false;
int requests = 0;
std::string mqttPayload;
std::vector<std::string> messages;
void sink(Logger::Level, const char*, const char* message) { messages.emplace_back(message); }
bool close(double a, double b) { return std::abs(a - b) < 0.001; }
bool logged(const char* text) {
    for (const auto& message : messages) {
        if (message.find(text) != std::string::npos) return true;
    }
    return false;
}
}

bool ApiClient::consumeResult(Operation operation, ResultHandler handler, void* context) {
    if (!available || operation != Operation::NextLaunch) return false;
    Result result = {Operation::NextLaunch, httpStatus, transportError,
                     responseTooLarge, response.size()};
    handler(context, result, response.c_str());
    available = false;
    return true;
}
bool ApiClient::isBusy() const { return busy; }
bool ApiClient::requestNextLaunch() {
    if (!acceptRequest) return false;
    ++requests;
    return true;
}
MqttClient::MqttClient(const Logger& logger) : logger_(logger) {}
MqttClient::~MqttClient() = default;
bool MqttClient::pollMessage(Message& message) {
    if (mqttPayload.empty()) return false;
    assert(mqttPayload.size() <= kMaxPayloadBytes);
    message.payloadLength = mqttPayload.size();
    std::memcpy(message.payload, mqttPayload.data(), message.payloadLength);
    mqttPayload.clear();
    return true;
}
int main(int argc, char** argv) {
    StartupGate startup;
    startup.update(false, true, true, true);
    assert(!startup.mqttTested() && !startup.ready());
    startup.update(true, false, true, true);
    assert(!startup.mqttTested() && !startup.ready());
    startup.update(true, true, false, false);
    assert(startup.mqttTested() && !startup.ready());
    startup.update(false, false, true, true);
    assert(!startup.mqttTested() && !startup.ready());
    startup.update(true, true, false, true);
    assert(!startup.ready());
    startup.update(true, false, true, false);
    assert(!startup.ready());
    startup.update(true, false, true, true);
    assert(startup.ready());
    startup.update(false, false, false, false);
    assert(startup.ready());

    if (argc == 2) {
        std::ifstream input(argv[1]);
        assert(input);
        response.assign(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
    } else {
        assert(argc == 1);
        response = R"json({"id":"initial","rocket":"Test","mission":"Test","location":"Test",
            "net":"2026-12-15T12:00:00Z","simulated":true,
            "events":[{"n":"Start","p":"countdown","t":-100}],
            "trajectory":{"rocket":[[0,0],[500,1000]],"stage":[]}})json";
    }
    Logger logger(sink);
    ApiClient api;
    MqttClient mqtt(logger);
    LaunchSync sync(logger);
    sync.setRetryIntervalMs(14000);
    const double net = 1797336000;

    sync.update(api, mqtt, 1000, true, net - 100, false);
    assert(sync.hasLaunch() && !sync.hasEventsStarted());
    assert(logged("Next launch response: HTTP 200"));
    assert(logged("Launch activated:"));
    sync.update(api, mqtt, 2000, true, net - 99, true);
    assert(close(sync.elapsedSeconds(2000), -99));
    assert(sync.hasEventsStarted() && sync.shouldMqttBeConnected());
    assert(logged("Clock synchronized") && logged("Launch events started"));
    assert(sync.handleMqttMessage("HOLD", 2000) == LaunchSync::MissionControlEvent::Hold);
    sync.update(api, mqtt, 12000, true, net - 89, true);
    assert(close(sync.elapsedSeconds(12000), -99));
    assert(sync.handleMqttMessage("GO +bad", 12000) == LaunchSync::MissionControlEvent::None);
    assert(sync.isMissionHeld());
    assert(sync.handleMqttMessage("GO +5s", 12000) == LaunchSync::MissionControlEvent::Go);
    assert(close(sync.elapsedSeconds(12000), -104));
    sync.update(api, mqtt, 17000, true, net - 84, true);
    assert(close(sync.elapsedSeconds(17000), -99));
    assert(sync.handleMqttMessage("ABORT", 17000) == LaunchSync::MissionControlEvent::Abort);
    assert(sync.isLaunchAborted() && !sync.shouldMqttBeConnected());
    assert(logged("Mission control: HOLD") && logged("Mission control: GO"));
    assert(logged("Launch aborted; next launch pending"));
    sync.update(api, mqtt, 17000, true, net - 84, true);
    assert(requests == 1);
    assert(sync.requestInFlight());
    assert(logged("Next launch request queued after conclusion"));
    available = true;
    sync.update(api, mqtt, 18000, true, net - 83, true);
    assert(sync.isLaunchAborted() && requests == 1);
    assert(!sync.requestInFlight());
    assert(sync.requestFailure() == LaunchSync::RequestFailure::SameLaunch);
    assert(sync.waitingForNextRequest());
    assert(logged("Server returned concluded launch"));
    assert(logged("retry interval=14000 ms"));
    const std::size_t countAfterCooldown = messages.size();
    sync.update(api, mqtt, 19000, true, net - 82, true);
    assert(messages.size() == countAfterCooldown);
    assert(close(sync.elapsedSeconds(19000), -99));
    sync.update(api, mqtt, 32000, true, net - 69, true);
    assert(sync.isLaunchAborted() && requests == 2);
    assert(sync.requestInFlight());
    assert(!sync.waitingForNextRequest());
    assert(sync.requestFailure() == LaunchSync::RequestFailure::SameLaunch);

    httpStatus = 503;
    available = true;
    sync.update(api, mqtt, 33000, true, net - 68, true);
    assert(logged("Next launch response: HTTP 503"));
    assert(logged("Launch request failed"));
    assert(sync.requestFailure() == LaunchSync::RequestFailure::Http);
    assert(sync.lastHttpStatus() == 503 && !sync.requestInFlight());

    messages.clear();
    available = false;
    requests = 0;
    LaunchSync waiting(logger);
    waiting.update(api, mqtt, 0, false, net, false);
    assert(logged("Wi-Fi disconnected"));
    const std::size_t countAfterOffline = messages.size();
    waiting.update(api, mqtt, 1, false, net, false);
    assert(messages.size() == countAfterOffline);
    busy = true;
    waiting.update(api, mqtt, 2, true, net, false);
    assert(logged("API busy or unavailable"));
    busy = false;
    acceptRequest = false;
    waiting.update(api, mqtt, 3, true, net, false);
    assert(logged("could not be queued"));
    acceptRequest = true;
    waiting.update(api, mqtt, 4, true, net, false);
    assert(requests == 0);
    waiting.update(api, mqtt, 5002, true, net, false);
    assert(requests == 0);
    waiting.update(api, mqtt, 5003, true, net, false);
    assert(logged("Initial launch request queued") && requests == 1);

    messages.clear();
    httpStatus = 200;
    available = true;
    LaunchSync flying(logger);
    flying.update(api, mqtt, 1000, true, net - 1, true);
    assert(flying.hasEventsStarted());
    flying.update(api, mqtt, 122000, true, net + 120, true);
    assert(close(flying.elapsedSeconds(122000), 120));
    assert(flying.phase(122000) == LaunchPhase::Trajectory);
    mqttPayload = "HOLD";
    flying.update(api, mqtt, 122000, true, net + 120, true);
    assert(flying.isMissionHeld() && flying.launchStatus() == LaunchStatus::Hold);
    assert(close(flying.elapsedSeconds(122000), 0));
    assert(flying.phase(122000) == LaunchPhase::Countdown);
    assert(logged("In-flight HOLD reset to T-0"));
    flying.update(api, mqtt, 132000, true, net + 130, true);
    assert(close(flying.elapsedSeconds(132000), 0));
    assert(flying.shouldMqttBeConnected() && !flying.isLaunchConcluded());
    assert(flying.handleMqttMessage("HOLD", 132000) == LaunchSync::MissionControlEvent::Hold);
    assert(flying.handleMqttMessage("GO +bad", 132000) == LaunchSync::MissionControlEvent::None);
    assert(flying.isMissionHeld());
    mqttPayload = "GO +30";
    flying.update(api, mqtt, 132000, true, net + 130, true);
    assert(!flying.isMissionHeld() && flying.launchStatus() == LaunchStatus::Go);
    assert(close(flying.elapsedSeconds(132000), -30));
    assert(flying.phase(132000) == LaunchPhase::Countdown);
    flying.update(api, mqtt, 157000, true, net + 155, true);
    assert(close(flying.elapsedSeconds(157000), -5));
    flying.update(api, mqtt, 162000, true, net + 160, true);
    assert(close(flying.elapsedSeconds(162000), 0));
    assert(flying.phase(162000) == LaunchPhase::Trajectory);
    mqttPayload = "GO +5";
    flying.update(api, mqtt, 163000, true, net + 161, true);
    assert(flying.accumulatedGoDelaySeconds() == 30);
    assert(logged("Ignoring GO after liftoff"));
    mqttPayload = "ABORT";
    flying.update(api, mqtt, 164000, true, net + 162, true);
    assert(flying.isLaunchAborted() && flying.launchStatus() == LaunchStatus::Abort);
    assert(close(flying.elapsedSeconds(164000), 2));
    flying.update(api, mqtt, 174000, true, net + 172, true);
    assert(close(flying.elapsedSeconds(174000), 2));
    assert(flying.handleMqttMessage("HOLD", 174000) == LaunchSync::MissionControlEvent::None);

    available = true;
    LaunchSync resumeImmediately(logger);
    resumeImmediately.update(api, mqtt, 1000, true, net + 60, true);
    assert(resumeImmediately.handleMqttMessage("HOLD", 1000) == LaunchSync::MissionControlEvent::Hold);
    assert(resumeImmediately.phase(1000) == LaunchPhase::Countdown);
    resumeImmediately.update(api, mqtt, 6000, true, net + 65, true);
    assert(resumeImmediately.handleMqttMessage("GO", 6000) == LaunchSync::MissionControlEvent::Go);
    assert(close(resumeImmediately.elapsedSeconds(6000), 0));
    assert(resumeImmediately.phase(6000) == LaunchPhase::Trajectory);
    resumeImmediately.update(api, mqtt, 9000, true, net + 68, true);
    assert(close(resumeImmediately.elapsedSeconds(9000), 3));
    assert(resumeImmediately.handleMqttMessage("HOLD", 9000) == LaunchSync::MissionControlEvent::Hold);
    assert(close(resumeImmediately.elapsedSeconds(9000), 0));
    assert(resumeImmediately.handleMqttMessage("GO", 9000) == LaunchSync::MissionControlEvent::Go);
    assert(close(resumeImmediately.elapsedSeconds(9000), 0));

    messages.clear();
    httpStatus = 200;
    available = true;
    LaunchSync completed(logger);
    completed.setRetryIntervalMs(14000);
    completed.update(api, mqtt, 1000, true, net + 10000, true);
    assert(completed.isLaunchConcluded());
    assert(completed.handleMqttMessage("HOLD", 1000) == LaunchSync::MissionControlEvent::None);
    assert(logged("Launch events finished"));
    assert(logged("Launch concluded; next launch pending"));

    response = "invalid JSON";
    available = true;
    completed.update(api, mqtt, 2000, true, net + 10001, true);
    assert(logged("Invalid launch JSON") && completed.isLaunchConcluded());
    assert(completed.requestFailure() == LaunchSync::RequestFailure::InvalidData);
    completed.update(api, mqtt, 16000, true, net + 10015, true);
    const std::string nextId = completed.launch().launchId == "next" ? "another" : "next";
    response = "{\"id\":\"" + nextId + "\",\"rocket\":\"Test\",\"mission\":\"Test\",\"location\":\"Test\","
               "\"net\":\"2026-12-15T12:00:00Z\",\"simulated\":true,"
               "\"events\":[{\"n\":\"Start\",\"p\":\"countdown\",\"t\":-2400}],"
               "\"trajectory\":{\"rocket\":[[0,0],[500,1000]],\"stage\":[]}}";
    available = true;
    messages.clear();
    completed.update(api, mqtt, 17000, true, net - 100, true);
    assert(!completed.isLaunchConcluded() && completed.launch().launchId == nextId);
    assert(completed.requestFailure() == LaunchSync::RequestFailure::None);
    assert(logged("Next launch response: HTTP 200") && logged("Launch activated:"));

    response = R"json({"id":"events","rocket":"Test","mission":"Test","location":"Test",
        "net":"2026-12-15T12:00:00Z","simulated":true,
        "events":[{"n":"Liftoff","p":"flight","t":0},
                  {"n":"Early","p":"countdown","t":-30},
                  {"n":"Late","p":"countdown","t":-10,"d":10},
                  {"n":"Middle","p":"countdown","t":-20}],
        "trajectory":{"rocket":[[0,0],[500,1000]],"stage":[]}})json";
    available = true;
    LaunchSync events(logger);
    events.update(api, mqtt, 1000, true, net - 31, true);
    assert(!events.hasEventsStarted() && events.currentEvent(1000) == nullptr);
    assert(events.phase(1000) == LaunchPhase::Schedule);
    events.update(api, mqtt, 2000, true, net - 30, true);
    assert(events.hasEventsStarted() && events.currentEvent(2000)->name == "Early");
    assert(events.phase(2000) == LaunchPhase::Countdown);
    assert(events.currentEvent(6999)->name == "Early");
    assert(events.currentEvent(7000)->name == "Early");
    events.update(api, mqtt, 12000, true, net - 20, true);
    assert(events.currentEvent(12000)->name == "Middle");
    assert(events.handleMqttMessage("HOLD", 12000) == LaunchSync::MissionControlEvent::Hold);
    events.update(api, mqtt, 32000, true, net, true);
    assert(events.currentEvent(32000)->name == "Middle");
    assert(events.handleMqttMessage("GO", 32000) == LaunchSync::MissionControlEvent::Go);
    events.update(api, mqtt, 42000, true, net + 10, true);
    assert(events.currentEvent(42000)->name == "Late");
    events.update(api, mqtt, 52000, true, net + 20, true);
    assert(events.currentEvent(52000)->name == "Liftoff");
    assert(events.phase(52000) == LaunchPhase::Trajectory);
    assert(events.handleMqttMessage("HOLD", 52000) == LaunchSync::MissionControlEvent::Hold);
    assert(events.phase(52000) == LaunchPhase::Countdown);
    assert(events.currentEvent(52000)->name == "Late");
    assert(events.handleMqttMessage("GO +5", 52000) == LaunchSync::MissionControlEvent::Go);
    assert(close(events.elapsedSeconds(52000), -5));
    assert(events.currentEvent(52000)->name == "Late");

    response = R"json({"id":"duration","rocket":"Test","mission":"Test","location":"Test",
        "net":"2026-12-15T12:00:00Z","simulated":true,
        "events":[{"n":"Liftoff","p":"flight","t":0},
                  {"n":"Long","p":"flight","t":6,"d":20},
                  {"n":"Short","p":"flight","t":8,"d":2},
                  {"n":"Default","p":"flight","t":15},
                  {"n":"Last","p":"flight","t":30}],
        "trajectory":{"rocket":[[0,0],[10,100]],"stage":[]}})json";
    available = true;
    LaunchSync durationEvents(logger);
    durationEvents.update(api, mqtt, 0, true, net, true);
    assert(durationEvents.currentEvent(0)->name == "Liftoff");
    assert(durationEvents.currentEvent(5999)->name == "Liftoff");
    assert(durationEvents.currentEvent(6000)->name == "Long");
    assert(durationEvents.currentEvent(8000)->name == "Short");
    assert(durationEvents.currentEvent(10000) == nullptr);
    assert(durationEvents.currentEvent(15000)->name == "Default");
    assert(durationEvents.currentEvent(19999)->name == "Default");
    assert(durationEvents.currentEvent(20000) == nullptr);
    durationEvents.update(api, mqtt, 30000, true, net + 30, true);
    assert(durationEvents.currentEvent(30000)->name == "Last");
    durationEvents.update(api, mqtt, 34999, true, net + 34.999, true);
    assert(!durationEvents.isLaunchConcluded());
    durationEvents.update(api, mqtt, 35000, true, net + 35, true);
    assert(durationEvents.isLaunchConcluded());

    LaunchSync failures(logger);
    failures.setRetryIntervalMs(14999);
    available = false;
    failures.update(api, mqtt, 0, true, net, true);
    assert(failures.requestInFlight());
    transportError = true;
    available = true;
    failures.update(api, mqtt, 1, true, net, true);
    assert(failures.requestFailure() == LaunchSync::RequestFailure::Transport);
    assert(!failures.requestInFlight());
    transportError = false;
    failures.update(api, mqtt, 15000, true, net, true);
    assert(failures.requestInFlight());
    responseTooLarge = true;
    available = true;
    failures.update(api, mqtt, 15001, true, net, true);
    assert(failures.requestFailure() == LaunchSync::RequestFailure::TooLarge);
    assert(!failures.requestInFlight());
    responseTooLarge = false;
    failures.update(api, mqtt, 44999, true, net, true);
    assert(failures.requestInFlight());
    available = true;
    failures.update(api, mqtt, 45000, true, net - 31, true);
    assert(failures.hasLaunch());
    assert(failures.requestFailure() == LaunchSync::RequestFailure::None);

    LaunchSync retryTiming(logger);
    available = false;
    const std::uint32_t start = UINT32_MAX - 1000;
    const int requestsBefore = requests;
    retryTiming.update(api, mqtt, start, true, net, true);
    assert(requests == requestsBefore + 1);
    httpStatus = 503;
    available = true;
    retryTiming.update(api, mqtt, start + 10, true, net, true);
    assert(retryTiming.requestFailure() == LaunchSync::RequestFailure::Http);
    retryTiming.update(api, mqtt, start + 5009, true, net, true);
    assert(requests == requestsBefore + 1);
    retryTiming.update(api, mqtt, start + 5010, true, net, true);
    assert(requests == requestsBefore + 2 && retryTiming.requestInFlight());
    std::uint32_t now = start + 5010;
    for (std::uint32_t interval : {10000u, 20000u, 40000u, 80000u, 160000u,
                                   320000u, 640000u, 1280000u, 1800000u, 1800000u}) {
        available = true;
        retryTiming.update(api, mqtt, ++now, true, net, true);
        const int beforeRetry = requests;
        retryTiming.update(api, mqtt, now + interval - 1, true, net, true);
        assert(requests == beforeRetry);
        now += interval;
        retryTiming.update(api, mqtt, now, true, net, true);
        assert(requests == beforeRetry + 1);
    }
}
