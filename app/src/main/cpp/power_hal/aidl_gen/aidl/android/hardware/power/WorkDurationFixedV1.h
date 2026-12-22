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
#include <android/binder_parcelable_utils.h>
#include <android/binder_to_string.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl {
namespace android {
namespace hardware {
namespace power {
class WorkDurationFixedV1 {
public:
  typedef std::true_type fixed_size;
  static const char* descriptor;

  int64_t durationNanos __attribute__((aligned (8))) = 0L;
  int64_t workPeriodStartTimestampNanos __attribute__((aligned (8))) = 0L;
  int64_t cpuDurationNanos __attribute__((aligned (8))) = 0L;
  int64_t gpuDurationNanos __attribute__((aligned (8))) = 0L;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const WorkDurationFixedV1& _rhs) const {
    return std::tie(durationNanos, workPeriodStartTimestampNanos, cpuDurationNanos, gpuDurationNanos) == std::tie(_rhs.durationNanos, _rhs.workPeriodStartTimestampNanos, _rhs.cpuDurationNanos, _rhs.gpuDurationNanos);
  }
  inline bool operator<(const WorkDurationFixedV1& _rhs) const {
    return std::tie(durationNanos, workPeriodStartTimestampNanos, cpuDurationNanos, gpuDurationNanos) < std::tie(_rhs.durationNanos, _rhs.workPeriodStartTimestampNanos, _rhs.cpuDurationNanos, _rhs.gpuDurationNanos);
  }
  inline bool operator!=(const WorkDurationFixedV1& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const WorkDurationFixedV1& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const WorkDurationFixedV1& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const WorkDurationFixedV1& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "WorkDurationFixedV1{";
    _aidl_os << "durationNanos: " << ::android::internal::ToString(durationNanos);
    _aidl_os << ", workPeriodStartTimestampNanos: " << ::android::internal::ToString(workPeriodStartTimestampNanos);
    _aidl_os << ", cpuDurationNanos: " << ::android::internal::ToString(cpuDurationNanos);
    _aidl_os << ", gpuDurationNanos: " << ::android::internal::ToString(gpuDurationNanos);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
static_assert(offsetof(WorkDurationFixedV1, durationNanos) == 0);
static_assert(sizeof(int64_t) == 8);
static_assert(offsetof(WorkDurationFixedV1, workPeriodStartTimestampNanos) == 8);
static_assert(sizeof(int64_t) == 8);
static_assert(offsetof(WorkDurationFixedV1, cpuDurationNanos) == 16);
static_assert(sizeof(int64_t) == 8);
static_assert(offsetof(WorkDurationFixedV1, gpuDurationNanos) == 24);
static_assert(sizeof(int64_t) == 8);
static_assert(alignof(WorkDurationFixedV1) == 8);
static_assert(sizeof(WorkDurationFixedV1) == 32);
}  // namespace power
}  // namespace hardware
}  // namespace android
}  // namespace aidl
