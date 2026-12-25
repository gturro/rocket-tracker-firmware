#pragma once

#include <Arduino.h>
#include <vector>

enum wl_status_t { WL_NO_SSID_AVAIL, WL_CONNECT_FAILED, WL_CONNECTED, WL_DISCONNECTED };
constexpr int WIFI_STA = 1;
constexpr int WIFI_AP_STA = 3;
constexpr int WIFI_SCAN_RUNNING = -1;
constexpr int WIFI_SCAN_FAILED = -2;

struct FakeIpAddress {
    String toString() const { return "192.168.4.1"; }
};

struct FakeWiFi {
    struct Network { String ssid; int32_t rssi; };
    wl_status_t currentStatus = WL_DISCONNECTED;
    int attempts = 0;
    int disconnects = 0;
    int scans = 0;
    int scanDeletes = 0;
    int apStops = 0;
    bool apStarted = false;
    bool apResult = true;
    bool modeResult = true;
    int16_t scanStartResult = WIFI_SCAN_RUNNING;
    int16_t scanResult = WIFI_SCAN_RUNNING;
    std::vector<Network> networks;
    String attemptedSsid;
    String attemptedPassword;

    bool mode(int) { return modeResult; }
    void persistent(bool) {}
    void setAutoReconnect(bool) {}
    String macAddress() const { return "11:22:33:44:55:66"; }
    bool softAP(const char*, const char*) { apStarted = apResult; return apResult; }
    bool softAPdisconnect(bool) { apStarted = false; ++apStops; return true; }
    FakeIpAddress softAPIP() const { return {}; }
    wl_status_t status() const { return currentStatus; }
    void begin(const char* ssid, const char* password) {
        ++attempts;
        attemptedSsid = ssid;
        attemptedPassword = password;
        currentStatus = WL_DISCONNECTED;
    }
    void disconnect(bool, bool) { ++disconnects; currentStatus = WL_DISCONNECTED; }
    int16_t scanNetworks(bool) { ++scans; return scanStartResult; }
    int16_t scanComplete() const { return scanResult; }
    void scanDelete() { ++scanDeletes; }
    String SSID(int i) const { return networks.at(i).ssid; }
    int32_t RSSI(int i) const { return networks.at(i).rssi; }
    FakeIpAddress localIP() const { return {}; }
};

extern FakeWiFi WiFi;
