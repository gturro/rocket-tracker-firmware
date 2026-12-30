#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <strings.h>

class String {
public:
    String(const std::string& value = {}) : value_(value) {}
    String(const char* value) : value_(value) {}
    std::size_t length() const { return value_.length(); }
    bool equalsIgnoreCase(const char* other) const { return strcasecmp(value_.c_str(), other) == 0; }
    String operator+(const char* other) const { return value_ + other; }
    const std::string& value() const { return value_; }
private:
    std::string value_;
};

struct FakeResponse {
    int status = 200;
    std::string body = {};
    int size = -2;
    std::string transferEncoding = {};
    std::string contentEncoding = {};
};

namespace fake {
inline std::vector<FakeResponse> responses;
inline std::size_t requests = 0;
inline bool taskFailure = false;
inline bool beginOk = true;
inline bool hashOk = true;
inline bool endOk = true;
inline std::size_t writeLimit = static_cast<std::size_t>(-1);
inline int begins = 0;
inline int aborts = 0;
inline int ends = 0;
inline int restarts = 0;
inline std::string hash;
inline std::vector<std::string> authorizations;
inline std::vector<std::string> urls;
}

class WiFiClientSecure {
public:
    void setCACert(const char*) {}
    void setTimeout(unsigned long) {}
    std::size_t readBytes(char* out, std::size_t size) {
        const auto count = std::min(size, body.size());
        std::memcpy(out, body.data(), count);
        return count;
    }
    std::string body;
};

constexpr int HTTP_CODE_OK = 200;
constexpr int HTTPC_DISABLE_FOLLOW_REDIRECTS = 0;
class HTTPClient {
public:
    void setConnectTimeout(int) {}
    void setTimeout(int) {}
    void setFollowRedirects(int) {}
    void useHTTP10(bool) {}
    void setAcceptEncoding(const char*) {}
    void collectHeaders(const char**, std::size_t) {}
    bool begin(WiFiClientSecure& client, const char* url) {
        client_ = &client;
        fake::urls.push_back(url);
        return true;
    }
    void addHeader(const char* name, const String& value) {
        if (std::strcmp(name, "Authorization") == 0) fake::authorizations.push_back(value.value());
    }
    int GET() {
        response_ = &fake::responses.at(fake::requests++);
        client_->body = response_->body;
        return response_->status;
    }
    int getSize() const {
        return response_->size == -2 ? static_cast<int>(response_->body.size()) : response_->size;
    }
    String header(const char* name) const {
        return std::strcmp(name, "Transfer-Encoding") == 0
            ? response_->transferEncoding : response_->contentEncoding;
    }
private:
    WiFiClientSecure* client_ = nullptr;
    const FakeResponse* response_ = nullptr;
};

constexpr int U_FLASH = 0;
class FakeUpdate {
public:
    bool begin(std::size_t, int) { ++fake::begins; return fake::beginOk; }
    bool setSHA256(const char* hash) { fake::hash = hash; return fake::hashOk; }
    void setStreamTimeout(std::uint32_t) {}
    std::size_t writeStream(WiFiClientSecure& client) {
        return std::min(fake::writeLimit, client.body.size());
    }
    bool end() { ++fake::ends; return fake::endOk; }
    void abort() { ++fake::aborts; }
    unsigned getError() const { return 1; }
};
inline FakeUpdate Update;

struct FakeEsp { void restart() { ++fake::restarts; } };
inline FakeEsp ESP;
inline void delay(unsigned long) {}
constexpr int pdPASS = 1;
inline int xTaskCreate(void (*entry)(void*), const char*, int, void* context, int, void*) {
    if (fake::taskFailure) return 0;
    entry(context);
    return pdPASS;
}
inline void vTaskDelete(void*) {}
