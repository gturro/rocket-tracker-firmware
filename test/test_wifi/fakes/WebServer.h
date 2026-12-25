#pragma once

#include <Arduino.h>
#include <functional>
#include <map>
#include <utility>

enum HTTPMethod { HTTP_GET, HTTP_POST };

class WebServer {
public:
    inline static WebServer* instance = nullptr;
    explicit WebServer(int) { instance = this; }
    void on(const char* path, HTTPMethod method, std::function<void()> handler) {
        handlers[{path, method}] = std::move(handler);
    }
    void onNotFound(std::function<void()> handler) { notFound = std::move(handler); }
    void begin() { running = true; }
    void stop() { running = false; }
    void handleClient() {}
    void sendHeader(const char*, const char*, bool) {}
    void send(int code, const char*, const String& body) { status = code; response = body; }
    String arg(const char* name) const {
        const auto it = arguments.find(name);
        return it == arguments.end() ? String() : it->second;
    }
    void request(const char* path, HTTPMethod method,
                 std::map<std::string, String> args = {}) {
        arguments = std::move(args);
        const auto it = handlers.find({path, method});
        if (it == handlers.end()) notFound();
        else it->second();
    }
    bool running = false;
    int status = 0;
    String response;
    std::map<std::string, String> arguments;
    std::map<std::pair<std::string, HTTPMethod>, std::function<void()>> handlers;
    std::function<void()> notFound;
};
