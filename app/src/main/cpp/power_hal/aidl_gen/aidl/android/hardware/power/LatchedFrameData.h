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
class LatchedFrameData {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int64_t frameStartTimestampNanos = 0L;
  int64_t intendedPresentTimestampNanos = 0L;
  int64_t bufferSubmissionTimestampNanos = 0L;
  int64_t gpuSignalTimestampNanos = 0L;
  bool usedGpu = false;
  ::ndk::ScopedFileDescriptor gpuAcquireFence;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const LatchedFrameData& _rhs) const {
    return std::tie(frameStartTimestampNanos, intendedPresentTimestampNanos, bufferSubmissionTimestampNanos, gpuSignalTimestampNanos, usedGpu, gpuAcquireFence) == std::tie(_rhs.frameStartTimestampNanos, _rhs.intendedPresentTimestampNanos, _rhs.bufferSubmissionTimestampNanos, _rhs.gpuSignalTimestampNanos, _rhs.usedGpu, _rhs.gpuAcquireFence);
  }
  inline bool operator<(const LatchedFrameData& _rhs) const {
    return std::tie(frameStartTimestampNanos, intendedPresentTimestampNanos, bufferSubmissionTimestampNanos, gpuSignalTimestampNanos, usedGpu, gpuAcquireFence) < std::tie(_rhs.frameStartTimestampNanos, _rhs.intendedPresentTimestampNanos, _rhs.bufferSubmissionTimestampNanos, _rhs.gpuSignalTimestampNanos, _rhs.usedGpu, _rhs.gpuAcquireFence);
  }
  inline bool operator!=(const LatchedFrameData& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const LatchedFrameData& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const LatchedFrameData& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const LatchedFrameData& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "LatchedFrameData{";
    _aidl_os << "frameStartTimestampNanos: " << ::android::internal::ToString(frameStartTimestampNanos);
    _aidl_os << ", intendedPresentTimestampNanos: " << ::android::internal::ToString(intendedPresentTimestampNanos);
    _aidl_os << ", bufferSubmissionTimestampNanos: " << ::android::internal::ToString(bufferSubmissionTimestampNanos);
    _aidl_os << ", gpuSignalTimestampNanos: " << ::android::internal::ToString(gpuSignalTimestampNanos);
    _aidl_os << ", usedGpu: " << ::android::internal::ToString(usedGpu);
    _aidl_os << ", gpuAcquireFence: " << ::android::internal::ToString(gpuAcquireFence);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace power
}  // namespace hardware
}  // namespace android
}  // namespace aidl
