#pragma once

class StartupGate {
public:
    enum class Stage { Wifi, Clock, Api, Mqtt, Ready };

    Stage stage(bool wifiConnected, bool clockSynchronized, bool usableLaunch) const {
        if (ready_) return Stage::Ready;
        if (!wifiConnected) return Stage::Wifi;
        if (!clockSynchronized) return Stage::Clock;
        if (!usableLaunch) return Stage::Api;
        if (!mqttTested_) return Stage::Mqtt;
        return Stage::Ready;
    }

    void update(bool wifiConnected, bool mqttTestSucceeded,
                bool clockSynchronized, bool usableLaunch) {
        if (ready_) return;
        if (!wifiConnected) {
            mqttTested_ = false;
        } else if (mqttTestSucceeded) {
            mqttTested_ = true;
        }
        ready_ = wifiConnected && mqttTested_ && clockSynchronized && usableLaunch;
    }

    bool mqttTested() const { return mqttTested_; }
    bool ready() const { return ready_; }
    bool shouldProbeMqtt(bool hasLaunch) const {
        return !ready_ && !mqttTested_ && hasLaunch;
    }

private:
    bool mqttTested_ = false;
    bool ready_ = false;
};
