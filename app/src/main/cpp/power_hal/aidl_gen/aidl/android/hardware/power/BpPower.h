/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /opt/homebrew/share/android-commandlinetools/build-tools/37.0.0/aidl --lang=ndk --structured --stability=vintf --version=6 --header_out=/tmp/aidl/out6 -I /tmp/aidl/root -o /tmp/aidl/out6 /tmp/aidl/root/android/hardware/power/Boost.aidl /tmp/aidl/root/android/hardware/power/ChannelConfig.aidl /tmp/aidl/root/android/hardware/power/ChannelMessage.aidl /tmp/aidl/root/android/hardware/power/CompositionData.aidl /tmp/aidl/root/android/hardware/power/CompositionUpdate.aidl /tmp/aidl/root/android/hardware/power/CpuHeadroomParams.aidl /tmp/aidl/root/android/hardware/power/CpuHeadroomResult.aidl /tmp/aidl/root/android/hardware/power/FrameProducer.aidl /tmp/aidl/root/android/hardware/power/FrameProducerUpdate.aidl /tmp/aidl/root/android/hardware/power/GpuHeadroomParams.aidl /tmp/aidl/root/android/hardware/power/GpuHeadroomResult.aidl /tmp/aidl/root/android/hardware/power/IPower.aidl /tmp/aidl/root/android/hardware/power/IPowerHintSession.aidl /tmp/aidl/root/android/hardware/power/LatchedFrameData.aidl /tmp/aidl/root/android/hardware/power/Mode.aidl /tmp/aidl/root/android/hardware/power/SessionConfig.aidl /tmp/aidl/root/android/hardware/power/SessionHint.aidl /tmp/aidl/root/android/hardware/power/SessionMode.aidl /tmp/aidl/root/android/hardware/power/SessionTag.aidl /tmp/aidl/root/android/hardware/power/SupportInfo.aidl /tmp/aidl/root/android/hardware/power/WorkDuration.aidl /tmp/aidl/root/android/hardware/power/WorkDurationFixedV1.aidl /tmp/aidl/root/android/hardware/common/fmq/GrantorDescriptor.aidl /tmp/aidl/root/android/hardware/common/fmq/MQDescriptor.aidl /tmp/aidl/root/android/hardware/common/fmq/SynchronizedReadWrite.aidl /tmp/aidl/root/android/hardware/common/fmq/UnsynchronizedWrite.aidl /tmp/aidl/root/android/hardware/common/NativeHandle.aidl
 *
 * DO NOT CHECK THIS FILE INTO A CODE TREE (e.g. git, etc..).
 * ALWAYS GENERATE THIS FILE FROM UPDATED AIDL COMPILER
 * AS A BUILD INTERMEDIATE ONLY. THIS IS NOT SOURCE CODE.
 */
#pragma once

#include "aidl/android/hardware/power/IPower.h"

#include <android/binder_ibinder.h>

namespace aidl {
namespace android {
namespace hardware {
namespace power {
class BpPower : public ::ndk::BpCInterface<IPower> {
public:
  explicit BpPower(const ::ndk::SpAIBinder& binder);
  virtual ~BpPower();

  ::ndk::ScopedAStatus setMode(::aidl::android::hardware::power::Mode in_type, bool in_enabled) override;
  ::ndk::ScopedAStatus isModeSupported(::aidl::android::hardware::power::Mode in_type, bool* _aidl_return) override;
  ::ndk::ScopedAStatus setBoost(::aidl::android::hardware::power::Boost in_type, int32_t in_durationMs) override;
  ::ndk::ScopedAStatus isBoostSupported(::aidl::android::hardware::power::Boost in_type, bool* _aidl_return) override;
  ::ndk::ScopedAStatus createHintSession(int32_t in_tgid, int32_t in_uid, const std::vector<int32_t>& in_threadIds, int64_t in_durationNanos, std::shared_ptr<::aidl::android::hardware::power::IPowerHintSession>* _aidl_return) override;
  ::ndk::ScopedAStatus getHintSessionPreferredRate(int64_t* _aidl_return) override;
  ::ndk::ScopedAStatus createHintSessionWithConfig(int32_t in_tgid, int32_t in_uid, const std::vector<int32_t>& in_threadIds, int64_t in_durationNanos, ::aidl::android::hardware::power::SessionTag in_tag, ::aidl::android::hardware::power::SessionConfig* out_config, std::shared_ptr<::aidl::android::hardware::power::IPowerHintSession>* _aidl_return) override;
  ::ndk::ScopedAStatus getSessionChannel(int32_t in_tgid, int32_t in_uid, ::aidl::android::hardware::power::ChannelConfig* _aidl_return) override;
  ::ndk::ScopedAStatus closeSessionChannel(int32_t in_tgid, int32_t in_uid) override;
  ::ndk::ScopedAStatus getSupportInfo(::aidl::android::hardware::power::SupportInfo* _aidl_return) override;
  ::ndk::ScopedAStatus getCpuHeadroom(const ::aidl::android::hardware::power::CpuHeadroomParams& in_params, ::aidl::android::hardware::power::CpuHeadroomResult* _aidl_return) override;
  ::ndk::ScopedAStatus getGpuHeadroom(const ::aidl::android::hardware::power::GpuHeadroomParams& in_params, ::aidl::android::hardware::power::GpuHeadroomResult* _aidl_return) override;
  ::ndk::ScopedAStatus sendCompositionData(const std::vector<::aidl::android::hardware::power::CompositionData>& in_data) override;
  ::ndk::ScopedAStatus sendCompositionUpdate(const ::aidl::android::hardware::power::CompositionUpdate& in_update) override;
  ::ndk::ScopedAStatus getInterfaceVersion(int32_t* _aidl_return) override;
  int32_t _aidl_cached_version = -1;
};
}  // namespace power
}  // namespace hardware
}  // namespace android
}  // namespace aidl
