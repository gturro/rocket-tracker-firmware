#include "connectivity/wifi/WifiManager.h"
#include "utils/Logger.h"
#include <WiFi.h>
#include <config.h>

#include <cassert>
#include <cstring>
#include <string>

FakeWiFi WiFi;
char ssid1[] = "private-network-1";
char password1[] = "private-password-1";
char ssid2[] = "private-network-2";
char password2[] = "private-password-2";
char ssid3[] = "private-network-3";
char password3[] = "private-password-3";
std::uint32_t nowMs = 0;
std::uint32_t millis() { return nowMs; }

namespace {
std::string logs;
void sink(Logger::Level, const char* tag, const char* message) {
    assert(std::string(tag) == "Application");
    const std::string line(message);
    assert(line.find("private-network") == std::string::npos);
    assert(line.find("private-password") == std::string::npos);
    logs += line + '\n';
}

void completeScan(WifiManager& wifi) {
    WiFi.scanResult = static_cast<int16_t>(WiFi.networks.size());
    wifi.update();
}
}

int main() {
    Logger logger(sink);
    WifiManager wifi(logger);
    wifi.begin();
    assert(wifi.isConfigured());
    assert(WiFi.scans == 1 && WiFi.attempts == 0);
    wifi.update();
    assert(WiFi.attempts == 0);

    std::strcpy(password3, "CHANGE_ME");
    WiFi.networks = {{"unconfigured", -10}, {ssid1, -70}, {ssid2, -40}, {ssid3, -20}};
    completeScan(wifi);
    assert(WiFi.attempts == 1 && WiFi.attemptedSsid == ssid2);
    assert(WiFi.attemptedPassword == password2);
    assert(WiFi.scanDeletes == 1);
    std::strcpy(password3, "private-password-3");

    WiFi.currentStatus = WL_CONNECTED;
    WiFi.connectedSsid = ssid2;
    wifi.update();
    assert(wifi.isConnected());
    nowMs = 3599999;
    wifi.update();
    assert(WiFi.scans == 1);
    nowMs = 3600000;
    wifi.update();
    assert(WiFi.scans == 2 && wifi.isConnected());

    WiFi.networks = {{ssid1, -40}, {ssid2, -40}, {ssid3, -80}};
    completeScan(wifi);
    assert(WiFi.attempts == 1 && WiFi.disconnects == 0);
    nowMs += 3600000;
    wifi.update();
    WiFi.networks = {{ssid1, -30}, {ssid2, -60}, {ssid3, -50}};
    completeScan(wifi);
    assert(WiFi.disconnects == 1 && WiFi.attempts == 2);
    assert(WiFi.attemptedSsid == ssid1 && WiFi.attemptedPassword == password1);
    assert(wifi.getState() == WifiState::CONNECTING);

    WiFi.currentStatus = WL_CONNECT_FAILED;
    nowMs += 15000;
    wifi.update();
    assert(logs.find("connection failed") != std::string::npos);
    assert(WiFi.disconnects == 2);
    nowMs += 4999;
    wifi.update();
    assert(WiFi.scans == 3);
    ++nowMs;
    wifi.update();
    assert(WiFi.scans == 4);
    WiFi.networks.clear();
    completeScan(wifi);
    assert(logs.find("no configured networks found") != std::string::npos);
    nowMs += 5000;
    wifi.update();
    assert(WiFi.scans == 5);
    WiFi.scanResult = WIFI_SCAN_FAILED;
    wifi.update();
    assert(logs.find("network scan failed") != std::string::npos);
    nowMs += 5000;
    wifi.update();
    WiFi.networks = {{ssid3, -45}};
    completeScan(wifi);
    assert(WiFi.attempts == 3 && WiFi.attemptedSsid == ssid3);

    WiFi.currentStatus = WL_CONNECTED;
    WiFi.connectedSsid = ssid3;
    wifi.update();
    nowMs += 3600000;
    wifi.update();
    WiFi.scanResult = WIFI_SCAN_FAILED;
    wifi.update();
    assert(wifi.isConnected());
    nowMs += 4999;
    wifi.update();
    assert(WiFi.scans == 7);
    ++nowMs;
    wifi.update();
    assert(WiFi.scans == 8);
    WiFi.networks.clear();
    completeScan(wifi);
    assert(wifi.isConnected() && WiFi.disconnects == 2);

    WiFi.currentStatus = WL_DISCONNECTED;
    wifi.update();
    assert(wifi.getState() == WifiState::DISCONNECTED);
    nowMs += 5000;
    wifi.update();
    assert(WiFi.scans == 9);

    std::strcpy(ssid1, "CHANGE_ME");
    std::strcpy(ssid2, "CHANGE_ME");
    std::strcpy(ssid3, "CHANGE_ME");
    WifiManager unconfigured(logger);
    unconfigured.begin();
    assert(!unconfigured.isConfigured());
    assert(WiFi.scans == 9);
    assert(logs.find("credentials not configured") != std::string::npos);

    std::strcpy(ssid1, "private-network-1");
    WiFi = FakeWiFi{};
    WiFi.scanStartResult = WIFI_SCAN_FAILED;
    nowMs = UINT32_MAX - 1000;
    WifiManager retryAcrossWrap(logger);
    retryAcrossWrap.begin();
    assert(WiFi.scans == 1 && WiFi.scanDeletes == 1);
    nowMs += 4999;
    retryAcrossWrap.update();
    assert(WiFi.scans == 1);
    ++nowMs;
    retryAcrossWrap.update();
    assert(WiFi.scans == 2 && WiFi.scanDeletes == 2);
}
