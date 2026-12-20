#include "LaunchParser.h"
#include "Trajectory.h"

#include <ArduinoJson.h>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <utility>

namespace {
constexpr std::size_t kMaxEvents = 128;

bool parseTime(const char* text, double& result) {
    if (!text || std::strlen(text) < 20) return false;
    for (int i = 0; i < 19; ++i) {
        const char c = text[i];
        if (i == 4 || i == 7) { if (c != '-') return false; }
        else if (i == 10) { if (c != 'T') return false; }
        else if (i == 13 || i == 16) { if (c != ':') return false; }
        else if (c < '0' || c > '9') return false;
    }
    const char* tail = text + 19;
    double fraction = 0;
    if (*tail == '.') {
        ++tail;
        if (*tail < '0' || *tail > '9') return false;
        double place = 0.1;
        while (*tail >= '0' && *tail <= '9') {
            fraction += (*tail++ - '0') * place;
            place *= 0.1;
        }
    }
    if (tail[0] != 'Z' || tail[1] != '\0') return false;
    auto digits = [text](int pos, int count) {
        int n = 0;
        for (int i = 0; i < count; ++i) n = n * 10 + text[pos + i] - '0';
        return n;
    };
    const int year = digits(0, 4), month = digits(5, 2), day = digits(8, 2);
    const int hour = digits(11, 2), minute = digits(14, 2), second = digits(17, 2);
    if (year < 1970 || month < 1 || month > 12 || day < 1 ||
        hour > 23 || minute > 59 || second > 59) return false;
    auto leap = [](int y) { return y % 4 == 0 && (y % 100 != 0 || y % 400 == 0); };
    const int monthDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const int daysInMonth = monthDays[month - 1] + (month == 2 && leap(year) ? 1 : 0);
    if (day > daysInMonth) return false;
    std::int64_t days = 0;
    for (int y = 1970; y < year; ++y) days += leap(y) ? 366 : 365;
    for (int m = 1; m < month; ++m)
        days += monthDays[m - 1] + (m == 2 && leap(year) ? 1 : 0);
    result = static_cast<double>(((days + day - 1) * 24 + hour) * 3600 +
                                 minute * 60 + second) + fraction;
    return true;
}

bool numeric(JsonVariantConst value) {
    return !value.is<bool>() && (value.is<double>() || value.is<long long>() ||
        value.is<unsigned long long>());
}

bool parsePoint(JsonVariantConst value, FlightPoint& output) {
    JsonArrayConst point = value.as<JsonArrayConst>();
    if (point.isNull() || point.size() != 2 || !numeric(point[0]) || !numeric(point[1])) return false;
    const double time = point[0].as<double>(), altitude = point[1].as<double>();
    if (!std::isfinite(time) || !std::isfinite(altitude) || time < 0 || altitude < 0 ||
        time > std::numeric_limits<float>::max() || altitude > std::numeric_limits<float>::max()) return false;
    output = {static_cast<float>(time), static_cast<float>(altitude)};
    return true;
}

bool parsePath(JsonVariantConst value, FlightPath& output) {
    JsonArrayConst array = value.as<JsonArrayConst>();
    if (array.isNull() || array.size() > Trajectory::MaxPoints) return false;
    for (JsonVariantConst entry : array) {
        FlightPoint parsed{};
        if (!parsePoint(entry, parsed)) return false;
        if (!output.points.empty() && parsed.time <= output.points.back().time) return false;
        output.points.push_back(parsed);
    }
    return true;
}
}

bool LaunchParser::parse(const char* body, std::size_t length, Launch& launch, const char*& error) {
    JsonDocument document;
    if (!body || deserializeJson(document, body, length)) { error = "Invalid launch JSON"; return false; }
    JsonObjectConst root = document.as<JsonObjectConst>();
    if (root.isNull() || !root["id"].is<const char*>() || !root["rocket"].is<const char*>() ||
        !root["mission"].is<const char*>() || !root["net"].is<const char*>() ||
        !root["simulated"].is<bool>()) {
        error = "Invalid launch fields"; return false;
    }
    Launch parsed{};
    parsed.launchId = root["id"].as<const char*>();
    parsed.rocketName = root["rocket"].as<const char*>();
    parsed.missionName = root["mission"].as<const char*>();
    parsed.net = root["net"].as<const char*>();
    parsed.location = root["location"].as<const char*>();

    if (parsed.launchId.empty() || parsed.rocketName.empty() ||
        !parseTime(parsed.net.c_str(), parsed.netUnixSeconds)) {
        error = "Invalid launch identity or NET"; return false;
    }
    parsed.simulated = root["simulated"].as<bool>();
    JsonArrayConst events = root["events"].as<JsonArrayConst>();
    if (events.isNull() || events.size() == 0 || events.size() > kMaxEvents) { error = "Invalid launch events"; return false; }
    for (JsonVariantConst entry : events) {
        JsonObjectConst event = entry.as<JsonObjectConst>();
        if (event.isNull() || !event["n"].is<const char*>() ||
            !event["p"].is<const char*>() || !numeric(event["t"])) {
            error = "Invalid launch event"; return false;
        }
        const double offset = event["t"].as<double>();
        if (!std::isfinite(offset) || std::abs(offset) > 999999999.0) {
            error = "Invalid event offset"; return false;
        }
        double duration = 5.0;
        if (!event["d"].isNull()) {
            if (!numeric(event["d"])) { error = "Invalid event duration"; return false; }
            duration = event["d"].as<double>();
            if (!std::isfinite(duration) || duration < 0) {
                error = "Invalid event duration"; return false;
            }
        }
        parsed.vehicleEvents.push_back({
            event["n"].as<const char*>(), event["p"].as<const char*>(), duration, offset,
        });
    }
    JsonObjectConst trajectory = root["trajectory"].as<JsonObjectConst>();
    if (trajectory.isNull() || !parsePath(trajectory["rocket"], parsed.trajectory.rocket) ||
        !parsePath(trajectory["stage"], parsed.trajectory.stage) || parsed.trajectory.rocket.points.empty()) {
        error = "Invalid trajectory"; return false;
    }
    if (!trajectory["separation"].isNull()) {
        if (!parsePoint(trajectory["separation"], parsed.trajectory.separation)) {
            error = "Invalid trajectory separation"; return false;
        }
        parsed.trajectory.separated = true;
    }
    if (!parsed.trajectory.stage.points.empty()) {
        if (!parsed.trajectory.separated) {
            parsed.trajectory.separated = true;
            parsed.trajectory.separation = parsed.trajectory.stage.points.front();
        }
    }
    launch = std::move(parsed);
    error = nullptr;
    return true;
}