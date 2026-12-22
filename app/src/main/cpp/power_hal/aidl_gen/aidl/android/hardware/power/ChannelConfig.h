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
#include <aidl/android/hardware/common/fmq/MQDescriptor.h>
#include <aidl/android/hardware/common/fmq/SynchronizedReadWrite.h>
#include <aidl/android/hardware/power/ChannelMessage.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::common::fmq {
template <typename T, typename Flavor>
class MQDescriptor;
}  // namespace aidl::android::hardware::common::fmq
namespace aidl::android::hardware::power {
class ChannelMessage;
}  // namespace aidl::android::hardware::power
namespace aidl {
namespace android {
namespace hardware {
namespace power {
class ChannelConfig {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  ::aidl::android::hardware::common::fmq::MQDescriptor<::aidl::android::hardware::power::ChannelMessage, ::aidl::android::hardware::common::fmq::SynchronizedReadWrite> channelDescriptor;
  std::optional<::aidl::android::hardware::common::fmq::MQDescriptor<int8_t, ::aidl::android::hardware::common::fmq::SynchronizedReadWrite>> eventFlagDescriptor;
  int32_t readFlagBitmask = 0;
  int32_t writeFlagBitmask = 0;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const ChannelConfig& _rhs) const {
    return std::tie(channelDescriptor, eventFlagDescriptor, readFlagBitmask, writeFlagBitmask) == std::tie(_rhs.channelDescriptor, _rhs.eventFlagDescriptor, _rhs.readFlagBitmask, _rhs.writeFlagBitmask);
  }
  inline bool operator<(const ChannelConfig& _rhs) const {
    return std::tie(channelDescriptor, eventFlagDescriptor, readFlagBitmask, writeFlagBitmask) < std::tie(_rhs.channelDescriptor, _rhs.eventFlagDescriptor, _rhs.readFlagBitmask, _rhs.writeFlagBitmask);
  }
  inline bool operator!=(const ChannelConfig& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const ChannelConfig& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const ChannelConfig& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const ChannelConfig& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "ChannelConfig{";
    _aidl_os << "channelDescriptor: " << ::android::internal::ToString(channelDescriptor);
    _aidl_os << ", eventFlagDescriptor: " << ::android::internal::ToString(eventFlagDescriptor);
    _aidl_os << ", readFlagBitmask: " << ::android::internal::ToString(readFlagBitmask);
    _aidl_os << ", writeFlagBitmask: " << ::android::internal::ToString(writeFlagBitmask);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace power
}  // namespace hardware
}  // namespace android
}  // namespace aidl
