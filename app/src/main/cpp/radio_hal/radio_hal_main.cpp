// vendor.vine.radio-service: the guest half of the telephony bridge.
//
// Serves the AIDL radio HALs (V5) com.android.phone binds on Android 16/17 for
// one slot. The IMEI is persist.vine.imei, the SIM and network state come from
// the host's telephony.json, and dial() becomes the host's dial.req. See
// rootless/TELEPHONY_BRIDGE_DESIGN.md.
#include <csignal>
#include <string>
#include <vector>

#include <android/log.h>
#include <sys/system_properties.h>
#include <unistd.h>

#include "binder_manager.h"
#include "binder_process.h"

#include "radio_hal.h"

#define LOG_TAG "vine_radio"
#define ALOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define ALOGW(...) __android_log_print(ANDROID_LOG_WARN, LOG_TAG, __VA_ARGS__)

namespace {

constexpr char kStateDir[] = "/run/user/1000";
constexpr unsigned kPollSeconds = 2;
// vine_host_bridge publishes the IMEI on its first pass; the phone process
// blocks in waitForDeclaredService meanwhile, so do not wait for long.
constexpr int kImeiWaitSeconds = 10;

std::string imei_property() {
    char value[PROP_VALUE_MAX] = "";
    __system_property_get("persist.vine.imei", value);
    return value;
}

}  // namespace

int main() {
    signal(SIGPIPE, SIG_IGN);

    auto radio = std::make_shared<vine::radio::Radio>(kStateDir, imei_property);
    for (int i = 0; i < kImeiWaitSeconds && radio->snapshot().imei.empty(); ++i) {
        sleep(1);
        radio->refresh();
    }
    if (radio->snapshot().imei.empty())
        ALOGW("persist.vine.imei is not set; no IMEI and no SIM until it is");

    const vine::radio::Services services = vine::radio::make_services(radio);
    ABinderProcess_setThreadPoolMaxThreadCount(2);
    ABinderProcess_startThreadPool();

    std::vector<std::pair<std::string, ::ndk::SpAIBinder>> pending = {
            {std::string(vine::radio::RadioConfigStub::descriptor) + "/default",
             services.config->asBinder()},
            {std::string(vine::radio::RadioDataStub::descriptor) + "/slot1",
             services.data->asBinder()},
            {std::string(vine::radio::RadioMessagingStub::descriptor) + "/slot1",
             services.messaging->asBinder()},
            {std::string(vine::radio::RadioModemStub::descriptor) + "/slot1",
             services.modem->asBinder()},
            {std::string(vine::radio::RadioNetworkStub::descriptor) + "/slot1",
             services.network->asBinder()},
            {std::string(vine::radio::RadioSimStub::descriptor) + "/slot1",
             services.sim->asBinder()},
            {std::string(vine::radio::RadioVoiceStub::descriptor) + "/slot1",
             services.voice->asBinder()},
    };

    for (unsigned round = 0;; ++round) {
        // Exiting on a refused registration (no VINTF entry) would make init
        // restart this service forever; keep retrying quietly instead.
        if (!pending.empty() && round % 15 == 0) {
            std::vector<std::pair<std::string, ::ndk::SpAIBinder>> refused;
            for (auto& [name, binder] : pending) {
                const auto status = ::AServiceManager_addService(binder.get(), name.c_str());
                if (status == STATUS_OK) {
                    ALOGI("registered %s", name.c_str());
                } else {
                    ALOGW("addService(%s) failed: %d", name.c_str(), status);
                    refused.emplace_back(name, binder);
                }
            }
            pending.swap(refused);
        }
        sleep(kPollSeconds);
        services.poll(*radio);
    }
}
