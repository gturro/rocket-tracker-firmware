#include "connectivity/wifi/WifiManager.h"
#include "hardware/display/DisplayManager.h"
#include "utils/Logger.h"
#include <Preferences.h>
#include <U8g2lib.h>
#include <WiFi.h>

#include <cassert>
#include <cstring>
#include <string>
#include <vector>

FakeWiFi WiFi;
std::uint32_t nowMs = 0;
std::uint32_t millis() { return nowMs; }

namespace {
std::string logs;
void sink(Logger::Level, const char*, const char* message) {
    const std::string line(message);
    assert(line.find("private-network") == std::string::npos);
    assert(line.find("private-password") == std::string::npos);
    logs += line + '\n';
}
void reset() {
    WiFi = FakeWiFi{};
    Preferences::failBegin = false;
    Preferences::failWrite = false;
    DNSServer::startResult = true;
    nowMs = 0;
}
void finishScan(WifiManager& wifi) {
    WiFi.scanResult = static_cast<int16_t>(WiFi.networks.size());
    wifi.update();
}
void submit(const char* ssid, const char* password) {
    WebServer::instance->request("/save", HTTP_POST, {{"ssid", ssid}, {"password", password}});
}
}

int main() {
    Logger logger(sink);
    Preferences::record.clear();
    reset();
    {
        WifiManager wifi(logger);
        wifi.begin();
        assert(!wifi.isConfigured() && wifi.isProvisioning());
        assert(wifi.portalName() == "ESP32-Setup-445566");
        assert(wifi.portalIpAddress() == "192.168.4.1");
        assert(WiFi.attempts == 0 && WiFi.scans == 1);
        WebServer::instance->request("/networks", HTTP_GET);
        assert(WebServer::instance->status == 202);
        WiFi.networks = {{"A\"><script>&'", -40}};
        finishScan(wifi);
        WebServer::instance->request("/networks", HTTP_GET);
        assert(WebServer::instance->status == 200);
        WebServer::instance->request("/", HTTP_GET);
        assert(WebServer::instance->response.find("A&quot;&gt;&lt;script&gt;&amp;&#39;") != std::string::npos);
        assert(WebServer::instance->response.find("A\"><script>") == std::string::npos);
        submit("", "private-password");
        assert(WebServer::instance->status == 400 && WiFi.attempts == 0);
        submit("private-network", "short");
        assert(WebServer::instance->status == 400);
        const std::string badKey(64, 'z');
        submit("private-network", badKey.c_str());
        assert(WebServer::instance->status == 400);
        WebServer::instance->request("/generate_204", HTTP_GET);
        assert(WebServer::instance->status == 302);
        submit("private-network", "");
        assert(WebServer::instance->status == 200);
        assert(Preferences::record.empty());
        wifi.update();
        assert(WiFi.attempts == 1 && WiFi.attemptedPassword.empty());
        WebServer::instance->request("/status", HTTP_GET);
        assert(WebServer::instance->response.find("Connecting") != std::string::npos);
        WiFi.currentStatus = WL_CONNECTED;
        wifi.update();
        assert(wifi.isConnected() && wifi.isConfigured() && wifi.isProvisioning());
        assert(!Preferences::record.empty());
        WebServer::instance->request("/status", HTTP_GET);
        assert(WebServer::instance->response.find("Connected and saved") != std::string::npos);
        nowMs = 2999;
        wifi.update();
        assert(wifi.isProvisioning());
        ++nowMs;
        wifi.update();
        assert(!wifi.isProvisioning() && wifi.isConnected());
    }

    const std::vector<std::uint8_t> saved = Preferences::record;
    reset();
    {
        WifiManager wifi(logger);
        wifi.begin();
        assert(wifi.isConfigured() && !wifi.isProvisioning());
        assert(WiFi.attemptedSsid == "private-network" && WiFi.attemptedPassword.empty());
        nowMs = 14999;
        wifi.update();
        assert(!wifi.isProvisioning());
        ++nowMs;
        wifi.update();
        assert(wifi.isProvisioning() && WiFi.attempts == 1);
        finishScan(wifi);
        submit("new-network", "private-password");
        wifi.update();
        assert(WiFi.attempts == 2);
        nowMs += 15000;
        wifi.update();
        assert(Preferences::record == saved && wifi.isProvisioning());
        WebServer::instance->request("/status", HTTP_GET);
        assert(WebServer::instance->response.find("Connection failed") != std::string::npos);
        nowMs += 59999;
        wifi.update();
        assert(WiFi.attempts == 2);
        ++nowMs;
        wifi.update();
        assert(WiFi.attempts == 3 && WiFi.attemptedSsid == "private-network");
        WiFi.currentStatus = WL_CONNECTED;
        wifi.update();
        assert(wifi.isConnected() && !wifi.isProvisioning());
        WiFi.currentStatus = WL_DISCONNECTED;
        wifi.update();
        assert(WiFi.attempts == 4 && !wifi.isProvisioning());
        nowMs += 15000;
        wifi.update();
        assert(wifi.isProvisioning());
        finishScan(wifi);
        Preferences::failWrite = true;
        submit("new-network", "private-password");
        wifi.update();
        WiFi.currentStatus = WL_CONNECTED;
        wifi.update();
        assert(Preferences::record == saved && wifi.isProvisioning() && !wifi.isConnected());
        WebServer::instance->request("/status", HTTP_GET);
        assert(WebServer::instance->response.find("Could not save") != std::string::npos);
        WebServer::instance->request("/", HTTP_GET);
        assert(WebServer::instance->response.find("storage is unavailable") != std::string::npos);
    }

    reset();
    {
        nowMs = UINT32_MAX - 10000;
        WifiManager wifi(logger);
        wifi.begin();
        nowMs += 14999;
        wifi.update();
        assert(!wifi.isProvisioning());
        ++nowMs;
        wifi.update();
        assert(wifi.isProvisioning());
    }

    reset();
    {
        Preferences::record.clear();
        WifiManager wifi(logger);
        wifi.begin();
        submit("private-network", "private-password");
        wifi.update();
        assert(WiFi.attempts == 0);
        finishScan(wifi);
        assert(WiFi.attempts == 1 && WiFi.attemptedSsid == "private-network");
    }

    reset();
    {
        Preferences::record.clear();
        WifiManager wifi(logger);
        wifi.begin();
        WiFi.scanResult = WIFI_SCAN_FAILED;
        wifi.update();
        WebServer::instance->request("/", HTTP_GET);
        assert(WebServer::instance->response.find("Scan failed") != std::string::npos);
        submit("private-network", "private-password");
        wifi.update();
        WiFi.currentStatus = WL_CONNECTED;
        wifi.update();
        assert(wifi.isConfigured() && wifi.isConnected());
    }

    reset();
    {
        WifiManager wifi(logger);
        wifi.begin();
        assert(WiFi.attemptedSsid == "private-network");
        assert(WiFi.attemptedPassword == "private-password");
    }

    reset();
    {
        Preferences::record = saved;
        WifiManager wifi(logger);
        wifi.begin();
        nowMs = 15000;
        wifi.update();
        finishScan(wifi);
        nowMs = 60000;
        wifi.update();
        assert(WiFi.attempts == 2 && WiFi.attemptedSsid == "private-network");
        submit("new-network", "private-password");
        wifi.update();
        assert(WiFi.attempts == 3 && WiFi.attemptedSsid == "new-network");
    }

    reset();
    {
        Preferences::record[0] ^= 0xff;
        WifiManager wifi(logger);
        wifi.begin();
        assert(!wifi.isConfigured() && wifi.isProvisioning());
        assert(logs.find("saved credentials invalid") != std::string::npos);
    }

    reset();
    {
        Preferences::record = saved;
        WifiManager wifi(logger);
        wifi.begin();
        WiFi.currentStatus = WL_CONNECTED;
        wifi.update();
        assert(!wifi.requestNetworkChange("new-network", "short"));
        assert(wifi.requestNetworkChange("new-network", "private-password"));
        assert(!wifi.requestNetworkChange("other", "private-password"));
        wifi.update();
        assert(WiFi.attemptedSsid == "new-network" && Preferences::record == saved);
        nowMs += 15000;
        wifi.update();
        assert(WiFi.attemptedSsid == "private-network" && Preferences::record == saved);
        WiFi.currentStatus = WL_CONNECTED;
        wifi.update();
        assert(wifi.isConnected());
        assert(wifi.requestNetworkChange("new-network", "private-password"));
        wifi.update();
        WiFi.currentStatus = WL_CONNECTED;
        wifi.update();
        assert(wifi.isConnected() && Preferences::record != saved);
    }

    reset();
    {
        Preferences::record = saved;
        WifiManager wifi(logger);
        wifi.begin();
        WiFi.currentStatus = WL_CONNECTED;
        wifi.update();
        assert(wifi.requestNetworkChange("new-network", "private-password"));
        wifi.update();
        Preferences::failWrite = true;
        WiFi.currentStatus = WL_CONNECTED;
        wifi.update();
        assert(Preferences::record == saved && WiFi.attemptedSsid == "private-network");
    }

    reset();
    {
        Preferences::record.clear();
        DNSServer::startResult = false;
        WifiManager wifi(logger);
        wifi.begin();
        assert(!wifi.isProvisioning() && !WiFi.apStarted);
        DNSServer::startResult = true;
        nowMs = 5000;
        wifi.update();
        assert(wifi.isProvisioning());
    }

    reset();
    {
        Preferences::record.clear();
        WiFi.apResult = false;
        WifiManager wifi(logger);
        wifi.begin();
        assert(!wifi.isProvisioning() && wifi.getState() == WifiState::PROVISIONING);
        nowMs = 5000;
        WiFi.apResult = true;
        wifi.update();
        assert(wifi.isProvisioning());
    }

    reset();
    {
        Preferences::failBegin = true;
        WifiManager wifi(logger);
        wifi.begin();
        assert(wifi.isProvisioning() && !wifi.isConfigured());
        assert(logs.find("credential storage unavailable") != std::string::npos);
        WebServer::instance->request("/", HTTP_GET);
        assert(WebServer::instance->response.find("storage is unavailable") != std::string::npos);
    }

    {
        U8G2 driver;
        DisplayManager display(driver, 250);
        assert(display.begin());
        DisplayViewModel view;
        view.page = DisplayPage::WifiSetup;
        std::strcpy(view.wifiSetupName.value, "ESP32-Setup-445566");
        std::strcpy(view.wifiSetupPassword.value, "setup1234");
        std::strcpy(view.wifiSetupIp.value, "192.168.4.1");
        assert(display.update(view, 1000) == DisplayUpdateResult::Rendered);
        assert(driver.text.find("ESP32-Setup-445566") != std::string::npos);
        assert(driver.text.find("setup1234") != std::string::npos);
        assert(driver.text.find("192.168.4.1") != std::string::npos);
        std::strcpy(view.wifiSetupIp.value, "192.168.4.2");
        assert(display.update(view, 1001) == DisplayUpdateResult::Rendered);
        assert(driver.text.find("192.168.4.2") != std::string::npos);
        view.page = DisplayPage::Schedule;
        view.scheduleValidated = true;
        view.clockSynchronized = true;
        view.timezoneReady = true;
        view.netUnixSeconds = 1797336000;
        view.time24Hour = true;
        view.dateFormat = DeviceConfig::DateFormat::Iso;
        assert(display.update(view, 1002) == DisplayUpdateResult::Rendered);
        assert(driver.text.find("2026-12-15") != std::string::npos);
        view.dateFormat = DeviceConfig::DateFormat::MonthDay;
        assert(display.update(view, 1003) == DisplayUpdateResult::Rendered);
        assert(driver.text.find("12/15") != std::string::npos);
        ++view.timezoneRevision;
        assert(display.update(view, 1004) == DisplayUpdateResult::Rendered);
    }
}
