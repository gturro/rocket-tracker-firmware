#pragma once

#include <Arduino.h>
#include <vector>

enum wl_status_t {
    WL_NO_SSID_AVAIL,
    WL_CONNECT_FAILED,
    WL_CONNECTED,
    WL_DISCONNECTED
};

constexpr int WIFI_STA = 1;
constexpr int WIFI_SCAN_RUNNING = -1;
constexpr int WIFI_SCAN_FAILED = -2;

struct FakeIpAddress {
    String toString() const { return "192.0.2.1"; }
};

struct FakeWiFi {
    struct Network {
        String ssid;
        int32_t rssi;
    };

    wl_status_t currentStatus = WL_DISCONNECTED;
    int attempts = 0;
    int disconnects = 0;
    int scans = 0;
    int scanDeletes = 0;
    int16_t scanStartResult = WIFI_SCAN_RUNNING;
    int16_t scanResult = WIFI_SCAN_RUNNING;
    std::vector<Network> networks;
    String connectedSsid;
    String attemptedSsid;
    String attemptedPassword;

    void mode(int) {}
    void persistent(bool) {}
    void setAutoReconnect(bool) {}
    wl_status_t status() const { return currentStatus; }
    void begin(const char* ssid, const char* password) {
        ++attempts;
        attemptedSsid = ssid;
        attemptedPassword = password;
        currentStatus = WL_DISCONNECTED;
    }
    void disconnect(bool, bool) {
        ++disconnects;
        currentStatus = WL_DISCONNECTED;
    }
    int16_t scanNetworks(bool) {
        ++scans;
        scanResult = WIFI_SCAN_RUNNING;
        return scanStartResult;
    }
    int16_t scanComplete() const { return scanResult; }
    void scanDelete() { ++scanDeletes; }
    String SSID() const { return connectedSsid; }
    String SSID(int i) const { return networks.at(i).ssid; }
    int32_t RSSI(int i) const { return networks.at(i).rssi; }
    FakeIpAddress localIP() const { return {}; }
};

extern FakeWiFi WiFi;
