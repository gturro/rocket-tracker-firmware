#include "../../src/domain/launch/LaunchParser.h"

#include <cassert>
#include <cmath>
#include <string>

namespace {
void replace(std::string& text, const std::string& from, const std::string& to) {
    const auto position = text.find(from);
    assert(position != std::string::npos);
    text.replace(position, from.size(), to);
}

bool parse(const std::string& json, Launch& launch) {
    const char* error = nullptr;
    const bool success = LaunchParser::parse(json.data(), json.size(), launch, error);
    assert(success == (error == nullptr));
    return success;
}
}

int main() {
    const std::string example = R"json({
        "id":"1",
        "rocket":"Falcon 9",
        "mission":"Test Mission",
        "location":"Test",
        "net":"2026-12-15T12:00:00Z",
        "simulated":true,
        "events":[
            {"n":"Launch readiness poll","p":"countdown","t":-2400},
            {"n":"Liftoff","p":"launch","t":0}
        ],
        "trajectory":{
            "rocket":[[0,0],[36,535],[72,1599]],
            "stage":[[153,5800],[191,5742],[500,0]]
        }
    })json";
    Launch launch;
    assert(parse(example, launch));
    assert(launch.netUnixSeconds == 1797336000);
    assert(launch.vehicleEvents.size() == 2);
    assert(launch.vehicleEvents[0].name == "Launch readiness poll");
    assert(launch.vehicleEvents[0].phase == "countdown");
    assert(launch.vehicleEvents[0].durationSeconds == 5);
    assert(launch.simulated && launch.trajectory.separated);
    assert(launch.trajectory.separation.time == 153);
    assert(launch.trajectory.separation.altitude == 5800);
    assert(launch.trajectory.stage.points.back().time == 500);

    std::string invalid = example;
    replace(invalid, "2026-12-15T12:00:00Z", "2026-12-15T12:00:00.25Z");
    replace(invalid, "\"t\":-2400", "\"t\":-2400.125");
    assert(parse(invalid, launch));
    assert(std::abs(launch.netUnixSeconds - 1797336000.25) < 0.0001);
    assert(launch.vehicleEvents[0].offsetSeconds == -2400.125);
    std::string durations = example;
    replace(durations, "\"t\":-2400", "\"t\":-2400,\"d\":2.5");
    replace(durations, "\"t\":0", "\"t\":0,\"d\":0");
    assert(parse(durations, launch));
    assert(launch.vehicleEvents[0].durationSeconds == 2.5);
    assert(launch.vehicleEvents[1].durationSeconds == 0);
    durations = example;
    replace(durations, "\"t\":-2400", "\"t\":-2400,\"d\":null");
    assert(parse(durations, launch) && launch.vehicleEvents[0].durationSeconds == 5);
    for (const char* value : {"-1", "true", "\"5\""}) {
        invalid = example;
        replace(invalid, "\"t\":-2400", std::string("\"t\":-2400,\"d\":") + value);
        assert(!parse(invalid, launch));
    }
    assert(parse(example, launch));
    std::string noStage = example;
    replace(noStage, "\"stage\":[[153,5800],[191,5742],[500,0]]", "\"stage\":[]");
    assert(parse(noStage, launch));
    assert(!launch.trajectory.separated && launch.trajectory.stage.points.empty());
    assert(parse(example, launch));
    std::string separationOnly = example;
    replace(separationOnly, "\"stage\":[[153,5800],[191,5742],[500,0]]",
            "\"stage\":[],\"separation\":[153,5800]");
    assert(parse(separationOnly, launch));
    assert(launch.trajectory.separated && launch.trajectory.separation.time == 153);
    assert(parse(example, launch));
    invalid = example;
    replace(invalid, "2026-12-15T12:00:00Z", "2026-02-29T12:00:00Z");
    assert(!parse(invalid, launch));
    invalid = example;
    replace(invalid, "[153,5800],[191,5742]", "[153,5800],[153,5742]");
    assert(!parse(invalid, launch));
    invalid = example;
    replace(invalid, "\"t\":-2400", "\"t\":false");
    assert(!parse(invalid, launch));
    invalid = example;
    replace(invalid, "\"stage\":[[153,5800]", "\"stage\":[[-1,5800]");
    assert(!parse(invalid, launch));
    assert(launch.netUnixSeconds == 1797336000);
}
