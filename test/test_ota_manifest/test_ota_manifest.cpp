#include "../../src/services/OtaManifest.h"

#include <cassert>
#include <cstring>
#include <string>

namespace {
bool parse(const std::string& body, OtaManifest& manifest) {
    return parseOtaManifest(body.data(), body.size(), manifest);
}

std::string makeManifest(const std::string& version, const std::string& url,
                         const std::string& hash) {
    return "{\"version\":" + version + ",\"url\":\"" + url +
           "\",\"sha256\":\"" + hash + "\"}";
}
}

int main() {
    OtaManifest manifest;
    const std::string hash(64, 'a');
    const std::string url = "https://updates.example.com/firmware.bin";
    assert(parse(makeManifest("2", url, hash), manifest));
    assert(manifest.version == 2);
    assert(std::strcmp(manifest.url, url.c_str()) == 0);
    assert(std::strcmp(manifest.sha256, hash.c_str()) == 0);

    for (const char* version : {"0", "-1", "1.5", "\"2\"", "4294967296", "null"}) {
        assert(!parse(makeManifest(version, url, hash), manifest));
    }
    assert(!parse(makeManifest("2", "http://example.com/image", hash), manifest));
    assert(!parse(makeManifest("2", "https://", hash), manifest));
    assert(!parse(makeManifest("2", "https://" + std::string(505, 'a'), hash), manifest));
    assert(!parse(makeManifest("2", "https://a\\u0000.example/image", hash), manifest));
    assert(!parse(makeManifest("2", url, std::string(63, 'a')), manifest));
    assert(!parse(makeManifest("2", url, std::string(63, 'a') + "g"), manifest));
    assert(!parse("{\"version\":2}", manifest));
    assert(!parse("{", manifest));
    assert(parse(makeManifest("4294967295", url, std::string(64, 'F')), manifest));
}
