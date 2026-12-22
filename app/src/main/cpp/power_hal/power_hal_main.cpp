// Minimal AIDL android.hardware.power.IPower/default for GSIs whose framework
// (Android 16 HintManagerService) requires the AIDL power HAL, while the
// Waydroid arm64 vendor still ships only the HIDL power@1.0 service.
// Without it framework's IPower.Stub.asInterface() is null and
// HintManagerService.<init> NPEs, taking system_server down on every boot.
//
// The stub implements the full v6 interface: queries unsupported, hints
// ignored, getSupportInfo returns all-disabled defaults.

#include <android/binder_manager.h>
#include <android/binder_process.h>

#include <string>

#include "aidl/android/hardware/power/BnPower.h"

namespace {
using ::aidl::android::hardware::power::BnPower;
using ::aidl::android::hardware::power::Boost;
using ::aidl::android::hardware::power::ChannelConfig;
using ::aidl::android::hardware::power::CompositionData;
using ::aidl::android::hardware::power::CompositionUpdate;
using ::aidl::android::hardware::power::CpuHeadroomParams;
using ::aidl::android::hardware::power::CpuHeadroomResult;
using ::aidl::android::hardware::power::GpuHeadroomParams;
using ::aidl::android::hardware::power::GpuHeadroomResult;
using ::aidl::android::hardware::power::IPowerHintSession;
using ::aidl::android::hardware::power::Mode;
using ::aidl::android::hardware::power::SessionConfig;
using ::aidl::android::hardware::power::SessionTag;
using ::aidl::android::hardware::power::SupportInfo;

::ndk::ScopedAStatus ok() { return ::ndk::ScopedAStatus::ok(); }

class DummyPower : public BnPower {
public:
    ::ndk::ScopedAStatus setMode(Mode, bool) override { return ok(); }
    ::ndk::ScopedAStatus isModeSupported(Mode, bool* ret) override { *ret = false; return ok(); }
    ::ndk::ScopedAStatus setBoost(Boost, int32_t) override { return ok(); }
    ::ndk::ScopedAStatus isBoostSupported(Boost, bool* ret) override { *ret = false; return ok(); }

    ::ndk::ScopedAStatus createHintSession(int32_t, int32_t, const std::vector<int32_t>&, int64_t,
                                           std::shared_ptr<IPowerHintSession>* ret) override {
        *ret = nullptr;
        return ok();
    }
    ::ndk::ScopedAStatus getHintSessionPreferredRate(int64_t* ret) override { *ret = -1; return ok(); }
    ::ndk::ScopedAStatus createHintSessionWithConfig(int32_t, int32_t, const std::vector<int32_t>&,
                                                     int64_t, SessionTag, SessionConfig* config,
                                                     std::shared_ptr<IPowerHintSession>* ret) override {
        if (config) *config = SessionConfig{};
        *ret = nullptr;
        return ok();
    }
    ::ndk::ScopedAStatus getSessionChannel(int32_t, int32_t, ChannelConfig* ret) override {
        *ret = ChannelConfig{};
        return ::ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
    }
    ::ndk::ScopedAStatus closeSessionChannel(int32_t, int32_t) override { return ok(); }

    ::ndk::ScopedAStatus getSupportInfo(SupportInfo* ret) override {
        *ret = SupportInfo{};
        return ok();
    }
    ::ndk::ScopedAStatus getCpuHeadroom(const CpuHeadroomParams&, CpuHeadroomResult* ret) override {
        *ret = CpuHeadroomResult{};
        return ok();
    }
    ::ndk::ScopedAStatus getGpuHeadroom(const GpuHeadroomParams&, GpuHeadroomResult* ret) override {
        *ret = GpuHeadroomResult{};
        return ok();
    }
    ::ndk::ScopedAStatus sendCompositionData(const std::vector<CompositionData>&) override { return ok(); }
    ::ndk::ScopedAStatus sendCompositionUpdate(const CompositionUpdate&) override { return ok(); }
};
}  // namespace

int main() {
    ABinderProcess_setThreadPoolMaxThreadCount(2);
    auto power = ::ndk::SharedRefBase::make<DummyPower>();
    const std::string instance =
        std::string(::aidl::android::hardware::power::IPower::descriptor) + "/default";
    binder_status_t status = ::AServiceManager_addService(power->asBinder().get(), instance.c_str());
    if (status != STATUS_OK) return 1;
    ABinderProcess_joinThreadPool();
    return 0;
}
