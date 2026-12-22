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
#include <aidl/android/hardware/power/Boost.h>
#include <aidl/android/hardware/power/ChannelConfig.h>
#include <aidl/android/hardware/power/CompositionData.h>
#include <aidl/android/hardware/power/CompositionUpdate.h>
#include <aidl/android/hardware/power/CpuHeadroomParams.h>
#include <aidl/android/hardware/power/CpuHeadroomResult.h>
#include <aidl/android/hardware/power/GpuHeadroomParams.h>
#include <aidl/android/hardware/power/GpuHeadroomResult.h>
#include <aidl/android/hardware/power/IPowerHintSession.h>
#include <aidl/android/hardware/power/Mode.h>
#include <aidl/android/hardware/power/SessionConfig.h>
#include <aidl/android/hardware/power/SessionTag.h>
#include <aidl/android/hardware/power/SupportInfo.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::power {
class ChannelConfig;
class CompositionData;
class CompositionUpdate;
class CpuHeadroomParams;
class GpuHeadroomParams;
class IPowerHintSession;
class SessionConfig;
class SupportInfo;
}  // namespace aidl::android::hardware::power
namespace aidl {
namespace android {
namespace hardware {
namespace power {
class IPowerDelegator;

class IPower : public ::ndk::ICInterface {
public:
  typedef IPowerDelegator DefaultDelegator;
  static const char* descriptor;
  IPower();
  virtual ~IPower();

  static inline const int32_t version = 6;
  static constexpr uint32_t TRANSACTION_setMode = FIRST_CALL_TRANSACTION + 0;
  static constexpr uint32_t TRANSACTION_isModeSupported = FIRST_CALL_TRANSACTION + 1;
  static constexpr uint32_t TRANSACTION_setBoost = FIRST_CALL_TRANSACTION + 2;
  static constexpr uint32_t TRANSACTION_isBoostSupported = FIRST_CALL_TRANSACTION + 3;
  static constexpr uint32_t TRANSACTION_createHintSession = FIRST_CALL_TRANSACTION + 4;
  static constexpr uint32_t TRANSACTION_getHintSessionPreferredRate = FIRST_CALL_TRANSACTION + 5;
  static constexpr uint32_t TRANSACTION_createHintSessionWithConfig = FIRST_CALL_TRANSACTION + 6;
  static constexpr uint32_t TRANSACTION_getSessionChannel = FIRST_CALL_TRANSACTION + 7;
  static constexpr uint32_t TRANSACTION_closeSessionChannel = FIRST_CALL_TRANSACTION + 8;
  static constexpr uint32_t TRANSACTION_getSupportInfo = FIRST_CALL_TRANSACTION + 9;
  static constexpr uint32_t TRANSACTION_getCpuHeadroom = FIRST_CALL_TRANSACTION + 10;
  static constexpr uint32_t TRANSACTION_getGpuHeadroom = FIRST_CALL_TRANSACTION + 11;
  static constexpr uint32_t TRANSACTION_sendCompositionData = FIRST_CALL_TRANSACTION + 12;
  static constexpr uint32_t TRANSACTION_sendCompositionUpdate = FIRST_CALL_TRANSACTION + 13;

  static std::shared_ptr<IPower> fromBinder(const ::ndk::SpAIBinder& binder);
  static binder_status_t writeToParcel(AParcel* parcel, const std::shared_ptr<IPower>& instance);
  static binder_status_t readFromParcel(const AParcel* parcel, std::shared_ptr<IPower>* instance);
  virtual ::ndk::ScopedAStatus setMode(::aidl::android::hardware::power::Mode in_type, bool in_enabled) = 0;
  virtual ::ndk::ScopedAStatus isModeSupported(::aidl::android::hardware::power::Mode in_type, bool* _aidl_return) = 0;
  virtual ::ndk::ScopedAStatus setBoost(::aidl::android::hardware::power::Boost in_type, int32_t in_durationMs) = 0;
  virtual ::ndk::ScopedAStatus isBoostSupported(::aidl::android::hardware::power::Boost in_type, bool* _aidl_return) = 0;
  virtual ::ndk::ScopedAStatus createHintSession(int32_t in_tgid, int32_t in_uid, const std::vector<int32_t>& in_threadIds, int64_t in_durationNanos, std::shared_ptr<::aidl::android::hardware::power::IPowerHintSession>* _aidl_return) = 0;
  virtual ::ndk::ScopedAStatus getHintSessionPreferredRate(int64_t* _aidl_return) = 0;
  virtual ::ndk::ScopedAStatus createHintSessionWithConfig(int32_t in_tgid, int32_t in_uid, const std::vector<int32_t>& in_threadIds, int64_t in_durationNanos, ::aidl::android::hardware::power::SessionTag in_tag, ::aidl::android::hardware::power::SessionConfig* out_config, std::shared_ptr<::aidl::android::hardware::power::IPowerHintSession>* _aidl_return) = 0;
  virtual ::ndk::ScopedAStatus getSessionChannel(int32_t in_tgid, int32_t in_uid, ::aidl::android::hardware::power::ChannelConfig* _aidl_return) = 0;
  virtual ::ndk::ScopedAStatus closeSessionChannel(int32_t in_tgid, int32_t in_uid) = 0;
  virtual ::ndk::ScopedAStatus getSupportInfo(::aidl::android::hardware::power::SupportInfo* _aidl_return) = 0;
  virtual ::ndk::ScopedAStatus getCpuHeadroom(const ::aidl::android::hardware::power::CpuHeadroomParams& in_params, ::aidl::android::hardware::power::CpuHeadroomResult* _aidl_return) = 0;
  virtual ::ndk::ScopedAStatus getGpuHeadroom(const ::aidl::android::hardware::power::GpuHeadroomParams& in_params, ::aidl::android::hardware::power::GpuHeadroomResult* _aidl_return) = 0;
  virtual ::ndk::ScopedAStatus sendCompositionData(const std::vector<::aidl::android::hardware::power::CompositionData>& in_data) = 0;
  virtual ::ndk::ScopedAStatus sendCompositionUpdate(const ::aidl::android::hardware::power::CompositionUpdate& in_update) = 0;
  virtual ::ndk::ScopedAStatus getInterfaceVersion(int32_t* _aidl_return) = 0;
};
class IPowerDefault : public IPower {
public:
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
  ::ndk::SpAIBinder asBinder() override;
  bool isRemote() override;
};
}  // namespace power
}  // namespace hardware
}  // namespace android
}  // namespace aidl
