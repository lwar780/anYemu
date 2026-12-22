/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /opt/homebrew/share/android-commandlinetools/build-tools/37.0.0/aidl --lang=ndk --structured --stability=vintf --version=6 --header_out=/tmp/aidl/out6 -I /tmp/aidl/root -o /tmp/aidl/out6 /tmp/aidl/root/android/hardware/power/Boost.aidl /tmp/aidl/root/android/hardware/power/ChannelConfig.aidl /tmp/aidl/root/android/hardware/power/ChannelMessage.aidl /tmp/aidl/root/android/hardware/power/CompositionData.aidl /tmp/aidl/root/android/hardware/power/CompositionUpdate.aidl /tmp/aidl/root/android/hardware/power/CpuHeadroomParams.aidl /tmp/aidl/root/android/hardware/power/CpuHeadroomResult.aidl /tmp/aidl/root/android/hardware/power/FrameProducer.aidl /tmp/aidl/root/android/hardware/power/FrameProducerUpdate.aidl /tmp/aidl/root/android/hardware/power/GpuHeadroomParams.aidl /tmp/aidl/root/android/hardware/power/GpuHeadroomResult.aidl /tmp/aidl/root/android/hardware/power/IPower.aidl /tmp/aidl/root/android/hardware/power/IPowerHintSession.aidl /tmp/aidl/root/android/hardware/power/LatchedFrameData.aidl /tmp/aidl/root/android/hardware/power/Mode.aidl /tmp/aidl/root/android/hardware/power/SessionConfig.aidl /tmp/aidl/root/android/hardware/power/SessionHint.aidl /tmp/aidl/root/android/hardware/power/SessionMode.aidl /tmp/aidl/root/android/hardware/power/SessionTag.aidl /tmp/aidl/root/android/hardware/power/SupportInfo.aidl /tmp/aidl/root/android/hardware/power/WorkDuration.aidl /tmp/aidl/root/android/hardware/power/WorkDurationFixedV1.aidl /tmp/aidl/root/android/hardware/common/fmq/GrantorDescriptor.aidl /tmp/aidl/root/android/hardware/common/fmq/MQDescriptor.aidl /tmp/aidl/root/android/hardware/common/fmq/SynchronizedReadWrite.aidl /tmp/aidl/root/android/hardware/common/fmq/UnsynchronizedWrite.aidl /tmp/aidl/root/android/hardware/common/NativeHandle.aidl
 *
 * DO NOT CHECK THIS FILE INTO A CODE TREE (e.g. git, etc..).
 * ALWAYS GENERATE THIS FILE FROM UPDATED AIDL COMPILER
 * AS A BUILD INTERMEDIATE ONLY. THIS IS NOT SOURCE CODE.
 */
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <android/binder_interface_utils.h>
#include <aidl/android/hardware/power/SessionConfig.h>
#include <aidl/android/hardware/power/SessionHint.h>
#include <aidl/android/hardware/power/SessionMode.h>
#include <aidl/android/hardware/power/WorkDuration.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::power {
class SessionConfig;
class WorkDuration;
}  // namespace aidl::android::hardware::power
namespace aidl {
namespace android {
namespace hardware {
namespace power {
class IPowerHintSessionDelegator;

class IPowerHintSession : public ::ndk::ICInterface {
public:
  typedef IPowerHintSessionDelegator DefaultDelegator;
  static const char* descriptor;
  IPowerHintSession();
  virtual ~IPowerHintSession();

  static inline const int32_t version = 6;
  static constexpr uint32_t TRANSACTION_updateTargetWorkDuration = FIRST_CALL_TRANSACTION + 0;
  static constexpr uint32_t TRANSACTION_reportActualWorkDuration = FIRST_CALL_TRANSACTION + 1;
  static constexpr uint32_t TRANSACTION_pause = FIRST_CALL_TRANSACTION + 2;
  static constexpr uint32_t TRANSACTION_resume = FIRST_CALL_TRANSACTION + 3;
  static constexpr uint32_t TRANSACTION_close = FIRST_CALL_TRANSACTION + 4;
  static constexpr uint32_t TRANSACTION_sendHint = FIRST_CALL_TRANSACTION + 5;
  static constexpr uint32_t TRANSACTION_setThreads = FIRST_CALL_TRANSACTION + 6;
  static constexpr uint32_t TRANSACTION_setMode = FIRST_CALL_TRANSACTION + 7;
  static constexpr uint32_t TRANSACTION_getSessionConfig = FIRST_CALL_TRANSACTION + 8;

  static std::shared_ptr<IPowerHintSession> fromBinder(const ::ndk::SpAIBinder& binder);
  static binder_status_t writeToParcel(AParcel* parcel, const std::shared_ptr<IPowerHintSession>& instance);
  static binder_status_t readFromParcel(const AParcel* parcel, std::shared_ptr<IPowerHintSession>* instance);
  virtual ::ndk::ScopedAStatus updateTargetWorkDuration(int64_t in_targetDurationNanos) = 0;
  virtual ::ndk::ScopedAStatus reportActualWorkDuration(const std::vector<::aidl::android::hardware::power::WorkDuration>& in_durations) = 0;
  virtual ::ndk::ScopedAStatus pause() = 0;
  virtual ::ndk::ScopedAStatus resume() = 0;
  virtual ::ndk::ScopedAStatus close() = 0;
  virtual ::ndk::ScopedAStatus sendHint(::aidl::android::hardware::power::SessionHint in_hint) = 0;
  virtual ::ndk::ScopedAStatus setThreads(const std::vector<int32_t>& in_threadIds) = 0;
  virtual ::ndk::ScopedAStatus setMode(::aidl::android::hardware::power::SessionMode in_type, bool in_enabled) = 0;
  virtual ::ndk::ScopedAStatus getSessionConfig(::aidl::android::hardware::power::SessionConfig* _aidl_return) = 0;
  virtual ::ndk::ScopedAStatus getInterfaceVersion(int32_t* _aidl_return) = 0;
};
class IPowerHintSessionDefault : public IPowerHintSession {
public:
  ::ndk::ScopedAStatus updateTargetWorkDuration(int64_t in_targetDurationNanos) override;
  ::ndk::ScopedAStatus reportActualWorkDuration(const std::vector<::aidl::android::hardware::power::WorkDuration>& in_durations) override;
  ::ndk::ScopedAStatus pause() override;
  ::ndk::ScopedAStatus resume() override;
  ::ndk::ScopedAStatus close() override;
  ::ndk::ScopedAStatus sendHint(::aidl::android::hardware::power::SessionHint in_hint) override;
  ::ndk::ScopedAStatus setThreads(const std::vector<int32_t>& in_threadIds) override;
  ::ndk::ScopedAStatus setMode(::aidl::android::hardware::power::SessionMode in_type, bool in_enabled) override;
  ::ndk::ScopedAStatus getSessionConfig(::aidl::android::hardware::power::SessionConfig* _aidl_return) override;
  ::ndk::ScopedAStatus getInterfaceVersion(int32_t* _aidl_return) override;
  ::ndk::SpAIBinder asBinder() override;
  bool isRemote() override;
};
}  // namespace power
}  // namespace hardware
}  // namespace android
}  // namespace aidl
