#include "fakes/FakeOta.h"
#include "fakes/config.h"
#include "../../src/services/OtaUpdater.h"
#include "../../src/utils/Logger.h"

#include <cassert>

namespace {
void sink(Logger::Level, const char*, const char*) {}
const Logger logger(sink);

std::string manifest(int version) {
    return "{\"version\":" + std::to_string(version) +
           ",\"url\":\"https://updates.example.com/api/v1/ota/firmware/" + std::to_string(version) +
           "\",\"sha256\":\"" +
           std::string(64, 'a') + "\"}";
}
void reset() {
    fake::responses.clear();
    fake::requests = 0;
    fake::taskFailure = false;
    fake::beginOk = true;
    fake::hashOk = true;
    fake::endOk = true;
    fake::writeLimit = static_cast<std::size_t>(-1);
    fake::begins = fake::aborts = fake::ends = fake::restarts = 0;
    fake::hash.clear();
    fake::authorizations.clear();
    fake::urls.clear();
}
}

int main() {
    reset();
    OtaUpdater disabled(logger);
    disabled.begin(false, TEST_API_TOKEN);
    disabled.update(0, true);
    assert(fake::requests == 0);

    OtaUpdater current(logger);
    current.begin(true, TEST_API_TOKEN);
    current.update(0, false);
    assert(fake::requests == 0);
    fake::responses = {{200, manifest(1)}, {200, manifest(1)}};
    current.update(100, true);
    assert(fake::requests == 1 && fake::begins == 0);
    current.update(3600099, true);
    assert(fake::requests == 1);
    current.update(3600100, true);
    assert(fake::requests == 2);

    reset();
    OtaUpdater wrongOrigin(logger);
    wrongOrigin.begin(true, TEST_API_TOKEN);
    std::string hostileManifest = manifest(2);
    hostileManifest.replace(hostileManifest.find("updates.example.com"), 19, "other.example.com");
    fake::responses = {{200, hostileManifest}};
    wrongOrigin.update(0, true);
    assert(fake::requests == 1 && fake::begins == 0);
    assert(fake::authorizations.size() == 1);

    reset();
    OtaUpdater invalid(logger);
    invalid.begin(true, TEST_API_TOKEN);
    fake::responses = {{200, manifest(2), -2, "chunked"}, {200, manifest(1)}};
    invalid.update(0, true);
    assert(fake::requests == 1 && fake::begins == 0);
    invalid.update(3599999, true);
    assert(fake::requests == 1);
    invalid.update(3600000, true);
    assert(fake::requests == 2);

    reset();
    OtaUpdater noHash(logger);
    noHash.begin(true, TEST_API_TOKEN);
    fake::responses = {{200, manifest(2)}, {200, "image"}};
    fake::hashOk = false;
    noHash.update(0, true);
    assert(fake::begins == 1 && fake::aborts == 1);
    assert(fake::ends == 0 && fake::restarts == 0);

    reset();
    OtaUpdater incomplete(logger);
    incomplete.begin(true, TEST_API_TOKEN);
    fake::responses = {{200, manifest(2)}, {200, "image", 9}};
    incomplete.update(0, true);
    assert(fake::begins == 1 && fake::aborts == 1);
    assert(fake::ends == 0 && fake::restarts == 0);

    reset();
    OtaUpdater mismatch(logger);
    mismatch.begin(true, TEST_API_TOKEN);
    fake::responses = {{200, manifest(2)}, {200, "image"}};
    fake::endOk = false;
    mismatch.update(0, true);
    assert(fake::ends == 1 && fake::restarts == 0);
    assert(fake::hash == std::string(64, 'a'));

    reset();
    OtaUpdater success(logger);
    success.begin(true, TEST_API_TOKEN);
    fake::responses = {{200, manifest(2)}, {200, "image"}};
    success.update(0, true);
    assert(fake::requests == 2 && fake::ends == 1 && fake::restarts == 1);
    assert(fake::authorizations.size() == 2);
    for (const auto& value : fake::authorizations) {
        assert(value == std::string("Bearer ") + TEST_API_TOKEN);
    }
    // The unprefixed URL from the backend is downloaded through the proxy prefix.
    assert(fake::urls.back() == "https://updates.example.com/proxy/api/v1/ota/firmware/2");
}
