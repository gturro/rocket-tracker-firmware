#pragma once

#include "WiFiClientSecure.h"
#include <deque>
#include <string>
#include <vector>

constexpr int HTTPC_DISABLE_FOLLOW_REDIRECTS = 0;

class HTTPClient {
public:
    struct Response { int status; std::string body; };
    struct Request { std::string url; std::string body; };
    inline static std::deque<Response> responses;
    inline static std::vector<Request> requests;

    void setConnectTimeout(int) {}
    void setTimeout(int) {}
    void setFollowRedirects(int) {}
    bool begin(WiFiClientSecure& client, const char* url) {
        client_ = &client;
        url_ = url;
        return true;
    }
    void addHeader(const char*, const char*) {}
    int POST(const char* body) {
        requests.push_back({url_, body});
        if (responses.empty()) return -1;
        current_ = responses.front();
        responses.pop_front();
        client_->response = current_.body;
        return current_.status;
    }
    int getSize() const {
        return current_.status == 204 ? -1 : static_cast<int>(current_.body.size());
    }
    WiFiClientSecure* getStreamPtr() { return client_; }
    void end() {}

private:
    WiFiClientSecure* client_ = nullptr;
    std::string url_;
    Response current_ = {};
};
