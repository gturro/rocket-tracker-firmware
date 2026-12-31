#include "WifiManager.h"

#include <Preferences.h>
#include <WiFi.h>
#include <cstring>

#include "utils/Logger.h"

namespace {
constexpr uint32_t kConnectTimeoutMs = 15000;
constexpr uint32_t kSavedRetryIntervalMs = 60000;
constexpr uint32_t kPortalRetryIntervalMs = 5000;
constexpr uint32_t kPortalCloseDelayMs = 3000;
constexpr size_t kSsidMax = 32;
constexpr size_t kPasswordMax = 64;
constexpr size_t kRecordSize = 4 + kSsidMax + kPasswordMax;
constexpr char kNamespace[] = "wifi";
constexpr char kKey[] = "credentials";

bool validCredentials(const String& ssid, const String& password) {
    if (ssid.length() == 0 || ssid.length() > kSsidMax ||
        password.length() > kPasswordMax ||
        (password.length() > 0 && password.length() < 8)) return false;
    for (size_t i = 0; i < ssid.length(); ++i) {
        if (static_cast<unsigned char>(ssid[i]) < 32 || ssid[i] == 127) return false;
    }
    for (size_t i = 0; i < password.length(); ++i) {
        const unsigned char c = static_cast<unsigned char>(password[i]);
        if (c < 32 || c == 127) return false;
        if (password.length() == 64 &&
            !((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
              (c >= 'A' && c <= 'F'))) return false;
    }
    return true;
}

uint8_t checksum(const uint8_t* record) {
    uint8_t result = 0xA5;
    for (size_t i = 0; i < kRecordSize - 1; ++i) result ^= record[i];
    return result;
}

String escapeHtml(const String& value) {
    String escaped;
    for (size_t i = 0; i < value.length(); ++i) {
        switch (value[i]) {
        case '&': escaped += "&amp;"; break;
        case '<': escaped += "&lt;"; break;
        case '>': escaped += "&gt;"; break;
        case '"': escaped += "&quot;"; break;
        case '\'': escaped += "&#39;"; break;
        default: escaped += value[i]; break;
        }
    }
    return escaped;
}

const char kHtmlStart[] = R"HTML(<!doctype html><html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="color-scheme" content="dark"><title>WiFi Setup</title><style>
*{box-sizing:border-box}body{margin:0;min-height:100vh;display:grid;place-items:center;padding:24px;font:15px/1.5 system-ui,sans-serif;background:#0b0d10;color:#e8edf2}
main{width:100%;max-width:380px;background:#14181d;border:1px solid #ffffff14;border-radius:16px;padding:28px}
h1{margin:0 0 4px;font-size:22px}p,label{color:#8f9aa7}label{display:block;margin:14px 0 6px}
input,select{width:100%;padding:12px;background:#0b0d10;border:1px solid #ffffff14;border-radius:10px;color:#e8edf2;font:inherit}
button{width:100%;margin-top:22px;padding:13px;background:#2dd4bf;border:0;border-radius:10px;color:#04140f;font-weight:600}
</style></head><body><main><h1>WiFi Setup</h1><p>Choose a network or enter details manually.</p>)HTML";
const char kHtmlForm[] = R"HTML(<form action="/save" method="post"><label for="net">Scanned networks</label>
<select id="net" onchange="this.form.ssid.value=this.value"><option value="">-- Select Network --</option>)HTML";
const char kHtmlEnd[] = R"HTML(</select><label for="ssid">Network name</label>
<input id="ssid" name="ssid" maxlength="32" autocomplete="off" required>
<label for="pw">Password (leave blank for an open network)</label>
<input id="pw" type="password" name="password" maxlength="64" autocomplete="off">
<button type="submit">Save &amp; Connect</button></form>
<p id="scan-status"><a href="/">Refresh network list</a></p>
<script>if(document.getElementById('net').options.length===1){let t=setInterval(function(){fetch('/networks').then(function(r){if(r.status===200)return r.text()}).then(function(s){if(s){document.getElementById('net').insertAdjacentHTML('beforeend',s);clearInterval(t)}}).catch(function(){document.getElementById('scan-status').textContent='Network list unavailable; enter a network manually.';clearInterval(t)})},2000)}</script>
</main></body></html>)HTML";
}

WifiManager::WifiManager(const Logger& logger) : logger_(logger) {}

void WifiManager::begin() {
    if (begun_) return;
    begun_ = true;
    if (!WiFi.mode(WIFI_STA)) {
        logger_.log(Logger::Level::Error, "Wi-Fi: station mode initialization failed");
    }
    WiFi.persistent(false);
    WiFi.setAutoReconnect(false);
    String mac = WiFi.macAddress();
    mac.replace(":", "");
    portalName_ = "ESP32-Setup-" + mac.substring(6);

    server_.on("/", HTTP_GET, [this]() { handleRoot(); });
    server_.on("/hotspot-detect.html", HTTP_GET, [this]() { handleRoot(); });
    server_.on("/save", HTTP_POST, [this]() { handleSubmit(); });
    server_.on("/status", HTTP_GET, [this]() { handleStatus(); });
    server_.on("/networks", HTTP_GET, [this]() {
        server_.send(scanning_ ? 202 : 200, "text/html", networksHtml_);
    });
    server_.onNotFound([this]() {
        server_.sendHeader("Location", "/", true);
        server_.send(302, "text/plain", "Redirecting to Wi-Fi setup");
    });

    loadCredentials();
    const uint32_t now = millis();
    if (isConfigured()) startAttempt(Attempt::Saved, now);
    else startPortal(now);
}

void WifiManager::loadCredentials() {
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) {
        storageError_ = true;
        logger_.log(Logger::Level::Error, "Wi-Fi: credential storage unavailable");
        return;
    }
    if (!prefs.isKey(kKey)) {
        prefs.end();
        logger_.log(Logger::Level::Info, "Wi-Fi: no saved credentials");
        return;
    }
    uint8_t record[kRecordSize] = {};
    const bool read = prefs.getBytesLength(kKey) == sizeof(record) &&
                      prefs.getBytes(kKey, record, sizeof(record)) == sizeof(record);
    prefs.end();
    if (!read || record[0] != 1 || record[1] == 0 || record[1] > kSsidMax ||
        record[2] > kPasswordMax || record[kRecordSize - 1] != checksum(record)) {
        logger_.log(Logger::Level::Error, "Wi-Fi: saved credentials invalid");
        return;
    }
    char ssid[kSsidMax + 1] = {};
    char password[kPasswordMax + 1] = {};
    std::memcpy(ssid, record + 3, record[1]);
    std::memcpy(password, record + 3 + kSsidMax, record[2]);
    if (std::strlen(ssid) != record[1] || std::strlen(password) != record[2] ||
        !validCredentials(ssid, password)) {
        logger_.log(Logger::Level::Error, "Wi-Fi: saved credentials invalid");
        return;
    }
    savedSsid_ = ssid;
    savedPassword_ = password;
}

bool WifiManager::saveCredentials(const String& ssid, const String& password) {
    uint8_t record[kRecordSize] = {};
    record[0] = 1;
    record[1] = static_cast<uint8_t>(ssid.length());
    record[2] = static_cast<uint8_t>(password.length());
    std::memcpy(record + 3, ssid.c_str(), ssid.length());
    std::memcpy(record + 3 + kSsidMax, password.c_str(), password.length());
    record[kRecordSize - 1] = checksum(record);
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) return false;
    const bool saved = prefs.putBytes(kKey, record, sizeof(record)) == sizeof(record);
    prefs.end();
    return saved;
}

void WifiManager::startAttempt(Attempt attempt, uint32_t now) {
    attempt_ = attempt;
    lastAttemptAt_ = now;
    ++attempts_;
    if (attempt == Attempt::Saved) lastSavedRetryAt_ = now;
    else portalResult_ = PortalResult::Connecting;
    state_ = portalActive_ ? WifiState::PROVISIONING : WifiState::CONNECTING;
    const String& ssid = attempt == Attempt::Saved ? savedSsid_ : submittedSsid_;
    const String& password = attempt == Attempt::Saved ? savedPassword_ : submittedPassword_;
    WiFi.disconnect(false, false);
    WiFi.begin(ssid.c_str(), password.c_str());
    logger_.log(Logger::Level::Info, "Wi-Fi: connecting");
}

void WifiManager::finishAttempt(uint32_t now) {
    if (WiFi.status() == WL_CONNECTED) {
        if (attempt_ == Attempt::Submitted || attempt_ == Attempt::Remote) {
            const bool remote = attempt_ == Attempt::Remote;
            if (!saveCredentials(submittedSsid_, submittedPassword_)) {
                storageError_ = true;
                portalResult_ = PortalResult::StorageError;
                logger_.log(Logger::Level::Error, "Wi-Fi: could not persist credentials");
                WiFi.disconnect(false, false);
                attempt_ = Attempt::None;
                lastSavedRetryAt_ = now;
                submittedPassword_ = "";
                if (remote && isConfigured()) startAttempt(Attempt::Saved, now);
                return;
            }
            storageError_ = false;
            savedSsid_ = submittedSsid_;
            savedPassword_ = submittedPassword_;
            submittedPassword_ = "";
            portalResult_ = PortalResult::Connected;
            connectedAt_ = now;
            logger_.log(Logger::Level::Info, "Wi-Fi: credentials saved");
        } else {
            logger_.log(Logger::Level::Info, "Wi-Fi: connected");
            if (portalActive_) stopPortal();
        }
        attempt_ = Attempt::None;
        attempts_ = 0;
        state_ = WifiState::CONNECTED;
        return;
    }
    if (static_cast<uint32_t>(now - lastAttemptAt_) < kConnectTimeoutMs) return;
    WiFi.disconnect(false, false);
    logger_.log(Logger::Level::Warning, "Wi-Fi: connection attempt timed out");
    if (attempt_ == Attempt::Submitted) {
        portalResult_ = PortalResult::Failed;
        submittedPassword_ = "";
        lastSavedRetryAt_ = now;
    } else if (attempt_ == Attempt::Remote) {
        submittedPassword_ = "";
        attempt_ = Attempt::None;
        if (isConfigured()) {
            logger_.log(Logger::Level::Warning, "Wi-Fi: remote change failed; restoring saved network");
            startAttempt(Attempt::Saved, now);
            return;
        }
    }
    attempt_ = Attempt::None;
    if (!portalActive_) startPortal(now);
}

void WifiManager::startPortal(uint32_t now) {
    portalAttempted_ = true;
    lastPortalAttemptAt_ = now;
    state_ = WifiState::PROVISIONING;
    if (!WiFi.mode(WIFI_AP_STA) || !WiFi.softAP(portalName_.c_str(), portalPassword())) {
        logger_.log(Logger::Level::Error, "Wi-Fi: setup access point failed");
        return;
    }
    if (!dns_.start(53, "*", WiFi.softAPIP())) {
        logger_.log(Logger::Level::Error, "Wi-Fi: setup DNS failed");
        if (!WiFi.softAPdisconnect(false)) {
            logger_.log(Logger::Level::Error, "Wi-Fi: could not stop setup access point");
        }
        return;
    }
    portalActive_ = true;
    server_.begin();
    logger_.logf(Logger::Level::Info, "Wi-Fi", "Setup AP %s at %s",
                 portalName_.c_str(), WiFi.softAPIP().toString().c_str());
    startScan();
}

void WifiManager::stopPortal() {
    if (!portalActive_) return;
    server_.stop();
    dns_.stop();
    if (!WiFi.softAPdisconnect(false)) {
        logger_.log(Logger::Level::Error, "Wi-Fi: could not stop setup access point");
    }
    if (!WiFi.mode(WIFI_STA)) {
        logger_.log(Logger::Level::Error, "Wi-Fi: could not restore station mode");
    }
    portalActive_ = false;
    scanning_ = false;
    WiFi.scanDelete();
    networksHtml_ = "";
    logger_.log(Logger::Level::Info, "Wi-Fi: setup portal stopped");
}

void WifiManager::startScan() {
    networksHtml_ = "";
    const int16_t result = WiFi.scanNetworks(true);
    scanning_ = result == WIFI_SCAN_RUNNING;
    if (!scanning_ && result < 0) {
        logger_.log(Logger::Level::Warning, "Wi-Fi: setup network scan failed");
        networksHtml_ = "<option value=\"\">Scan failed; enter network manually</option>";
        WiFi.scanDelete();
    } else if (!scanning_) {
        scanning_ = true;
        updateScan();
    }
}

void WifiManager::updateScan() {
    if (!scanning_) return;
    const int16_t result = WiFi.scanComplete();
    if (result == WIFI_SCAN_RUNNING) return;
    scanning_ = false;
    if (result < 0) {
        logger_.log(Logger::Level::Warning, "Wi-Fi: setup network scan failed");
        networksHtml_ = "<option value=\"\">Scan failed; enter network manually</option>";
    } else {
        for (int16_t i = 0; i < result; ++i) {
            const String ssid = escapeHtml(WiFi.SSID(i));
            networksHtml_ += "<option value=\"" + ssid + "\">" + ssid +
                             " (" + String(WiFi.RSSI(i)) + " dBm)</option>";
        }
        if (result == 0) networksHtml_ = "<option value=\"\">No networks found</option>";
    }
    WiFi.scanDelete();
}

void WifiManager::handleRoot() {
    const char* warning = storageError_ ?
        "<p role=\"alert\">Credential storage is unavailable. Saving may fail.</p>" : "";
    server_.send(200, "text/html", String(kHtmlStart) + warning +
                 kHtmlForm + networksHtml_ + kHtmlEnd);
}

void WifiManager::handleSubmit() {
    if (attempt_ == Attempt::Submitted || submittedPending_ ||
        portalResult_ == PortalResult::Connected) {
        server_.send(409, "text/plain", "A connection is already in progress");
        return;
    }
    const String ssid = server_.arg("ssid");
    const String password = server_.arg("password");
    if (!validCredentials(ssid, password)) {
        server_.send(400, "text/plain", "Invalid SSID or password");
        return;
    }
    submittedSsid_ = ssid;
    submittedPassword_ = password;
    submittedPending_ = true;
    portalResult_ = PortalResult::Connecting;
    server_.send(200, "text/html", R"HTML(<!doctype html><html><head><meta name="viewport" content="width=device-width,initial-scale=1"><title>WiFi Setup</title></head><body><p id="status">Connecting...</p><script>setInterval(function(){fetch('/status',{cache:'no-store'}).then(function(r){return r.text()}).then(function(s){document.getElementById('status').textContent=s}).catch(function(){document.getElementById('status').textContent='Connection interrupted. If setup is still active, reconnect to the setup network.'})},1000)</script><p><a href="/">Back to setup</a></p></body></html>)HTML");
}

void WifiManager::handleStatus() {
    const char* status = "Waiting for credentials";
    switch (portalResult_) {
    case PortalResult::Connecting: status = "Connecting..."; break;
    case PortalResult::Failed: status = "Connection failed. Return to setup and try again."; break;
    case PortalResult::StorageError: status = "Could not save credentials. Return to setup and try again."; break;
    case PortalResult::Connected: status = "Connected and saved. Setup will close."; break;
    case PortalResult::Waiting: break;
    }
    server_.send(200, "text/plain", status);
}

void WifiManager::update() {
    if (!begun_) return;
    const uint32_t now = millis();
    if (portalActive_) {
        dns_.processNextRequest();
        server_.handleClient();
        updateScan();
    }
    if (remotePending_) {
        remotePending_ = false;
        startAttempt(Attempt::Remote, now);
    }
    if (submittedPending_ && !scanning_) {
        submittedPending_ = false;
        startAttempt(Attempt::Submitted, now);
    }
    if (attempt_ != Attempt::None) {
        finishAttempt(now);
        return;
    }
    if (state_ == WifiState::CONNECTED) {
        if (WiFi.status() != WL_CONNECTED) {
            logger_.log(Logger::Level::Warning, "Wi-Fi: connection lost");
            if (portalActive_) stopPortal();
            startAttempt(Attempt::Saved, now);
        } else if (portalActive_ && static_cast<uint32_t>(now - connectedAt_) >= kPortalCloseDelayMs) {
            stopPortal();
        }
        return;
    }
    if (!portalActive_) {
        if (!portalAttempted_ || static_cast<uint32_t>(now - lastPortalAttemptAt_) >= kPortalRetryIntervalMs) {
            startPortal(now);
        }
    } else if (!scanning_ && isConfigured() &&
               static_cast<uint32_t>(now - lastSavedRetryAt_) >= kSavedRetryIntervalMs) {
        startAttempt(Attempt::Saved, now);
    }
}

WifiState WifiManager::getState() const { return state_; }

bool WifiManager::isConnected() const {
    return state_ == WifiState::CONNECTED && WiFi.status() == WL_CONNECTED;
}

bool WifiManager::isConfigured() const { return savedSsid_.length() != 0; }

bool WifiManager::requestNetworkChange(const String& ssid, const String& password) {
    if (!begun_ || !isConnected() || portalActive_ || remotePending_ ||
        submittedPending_ || attempt_ != Attempt::None ||
        !validCredentials(ssid, password)) return false;
    submittedSsid_ = ssid;
    submittedPassword_ = password;
    remotePending_ = true;
    logger_.log(Logger::Level::Info, "Wi-Fi: remote network change queued");
    return true;
}

String WifiManager::getIpAddress() const {
    return isConnected() ? WiFi.localIP().toString() : String();
}

String WifiManager::portalIpAddress() const {
    return portalActive_ ? WiFi.softAPIP().toString() : String();
}
