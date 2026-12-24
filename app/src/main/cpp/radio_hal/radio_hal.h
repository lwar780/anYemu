// The AIDL half of the radio HAL. radio_hal_main.cpp registers it;
// radio_hal_test.cpp drives it in-process.
#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>

#include "radio_state.h"
#include "radio_stubs.h"

namespace vine::radio {

struct Snapshot {
    HostTelephony host;
    std::string imei;  // empty until vine_host_bridge publishes it
};

// State shared by the per-slot services.
class Radio {
  public:
    Radio(std::string state_dir, std::function<std::string()> read_imei)
        : mStateDir(std::move(state_dir)), mReadImei(std::move(read_imei)) {
        refresh();
    }

    // Rereads telephony.json and the IMEI; returns the previous snapshot.
    // The JSON is read rather than the gsm.* props mirrored from it, because
    // com.android.phone writes those props from what this HAL reports.
    Snapshot refresh();
    Snapshot snapshot() const {
        std::lock_guard<std::mutex> lock(mMutex);
        return mSnapshot;
    }
    const std::string& state_dir() const { return mStateDir; }

    std::atomic<bool> powered{false};
    std::atomic<bool> uicc_apps_enabled{true};

  private:
    const std::string mStateDir;
    const std::function<std::string()> mReadImei;
    mutable std::mutex mMutex;
    Snapshot mSnapshot;
};

struct Services {
    std::shared_ptr<RadioConfigStub> config;
    std::shared_ptr<RadioDataStub> data;
    std::shared_ptr<RadioMessagingStub> messaging;
    std::shared_ptr<RadioModemStub> modem;
    std::shared_ptr<RadioNetworkStub> network;
    std::shared_ptr<RadioSimStub> sim;
    std::shared_ptr<RadioVoiceStub> voice;

    // Refreshes `radio` and tells the framework what changed.
    void poll(Radio& radio) const;
};

Services make_services(const std::shared_ptr<Radio>& radio);

}  // namespace vine::radio
