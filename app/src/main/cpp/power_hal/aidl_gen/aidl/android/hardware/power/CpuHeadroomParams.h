/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /opt/homebrew/share/android-commandlinetools/build-tools/37.0.0/aidl --lang=ndk --structured --stability=vintf --version=6 --header_out=/tmp/aidl/out6 -I /tmp/aidl/root -o /tmp/aidl/out6 /tmp/aidl/root/android/hardware/power/Boost.aidl /tmp/aidl/root/android/hardware/power/ChannelConfig.aidl /tmp/aidl/root/android/hardware/power/ChannelMessage.aidl /tmp/aidl/root/android/hardware/power/CompositionData.aidl /tmp/aidl/root/android/hardware/power/CompositionUpdate.aidl /tmp/aidl/root/android/hardware/power/CpuHeadroomParams.aidl /tmp/aidl/root/android/hardware/power/CpuHeadroomResult.aidl /tmp/aidl/root/android/hardware/power/FrameProducer.aidl /tmp/aidl/root/android/hardware/power/FrameProducerUpdate.aidl /tmp/aidl/root/android/hardware/power/GpuHeadroomParams.aidl /tmp/aidl/root/android/hardware/power/GpuHeadroomResult.aidl /tmp/aidl/root/android/hardware/power/IPower.aidl /tmp/aidl/root/android/hardware/power/IPowerHintSession.aidl /tmp/aidl/root/android/hardware/power/LatchedFrameData.aidl /tmp/aidl/root/android/hardware/power/Mode.aidl /tmp/aidl/root/android/hardware/power/SessionConfig.aidl /tmp/aidl/root/android/hardware/power/SessionHint.aidl /tmp/aidl/root/android/hardware/power/SessionMode.aidl /tmp/aidl/root/android/hardware/power/SessionTag.aidl /tmp/aidl/root/android/hardware/power/SupportInfo.aidl /tmp/aidl/root/android/hardware/power/WorkDuration.aidl /tmp/aidl/root/android/hardware/power/WorkDurationFixedV1.aidl /tmp/aidl/root/android/hardware/common/fmq/GrantorDescriptor.aidl /tmp/aidl/root/android/hardware/common/fmq/MQDescriptor.aidl /tmp/aidl/root/android/hardware/common/fmq/SynchronizedReadWrite.aidl /tmp/aidl/root/android/hardware/common/fmq/UnsynchronizedWrite.aidl /tmp/aidl/root/android/hardware/common/NativeHandle.aidl
 *
 * DO NOT CHECK THIS FILE INTO A CODE TREE (e.g. git, etc..).
 * ALWAYS GENERATE THIS FILE FROM UPDATED AIDL COMPILER
 * AS A BUILD INTERMEDIATE ONLY. THIS IS NOT SOURCE CODE.
 */
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <android/binder_enums.h>
#include <android/binder_interface_utils.h>
#include <android/binder_parcelable_utils.h>
#include <android/binder_to_string.h>
#include <aidl/android/hardware/power/CpuHeadroomParams.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl {
namespace android {
namespace hardware {
namespace power {
class CpuHeadroomParams {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  enum class CalculationType : int8_t {
    MIN = 0,
    AVERAGE = 1,
  };

  ::aidl::android::hardware::power::CpuHeadroomParams::CalculationType calculationType = ::aidl::android::hardware::power::CpuHeadroomParams::CalculationType::MIN;
  int32_t calculationWindowMillis = 1000;
  std::vector<int32_t> tids;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const CpuHeadroomParams& _rhs) const {
    return std::tie(calculationType, calculationWindowMillis, tids) == std::tie(_rhs.calculationType, _rhs.calculationWindowMillis, _rhs.tids);
  }
  inline bool operator<(const CpuHeadroomParams& _rhs) const {
    return std::tie(calculationType, calculationWindowMillis, tids) < std::tie(_rhs.calculationType, _rhs.calculationWindowMillis, _rhs.tids);
  }
  inline bool operator!=(const CpuHeadroomParams& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const CpuHeadroomParams& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const CpuHeadroomParams& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const CpuHeadroomParams& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "CpuHeadroomParams{";
    _aidl_os << "calculationType: " << ::android::internal::ToString(calculationType);
    _aidl_os << ", calculationWindowMillis: " << ::android::internal::ToString(calculationWindowMillis);
    _aidl_os << ", tids: " << ::android::internal::ToString(tids);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace power
}  // namespace hardware
}  // namespace android
}  // namespace aidl
namespace aidl {
namespace android {
namespace hardware {
namespace power {
[[nodiscard]] static inline std::string toString(CpuHeadroomParams::CalculationType val) {
  switch(val) {
  case CpuHeadroomParams::CalculationType::MIN:
    return "MIN";
  case CpuHeadroomParams::CalculationType::AVERAGE:
    return "AVERAGE";
  default:
    return std::to_string(static_cast<int8_t>(val));
  }
}
}  // namespace power
}  // namespace hardware
}  // namespace android
}  // namespace aidl
namespace ndk {
namespace internal {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc++17-extensions"
template <>
constexpr inline std::array<aidl::android::hardware::power::CpuHeadroomParams::CalculationType, 2> enum_values<aidl::android::hardware::power::CpuHeadroomParams::CalculationType> = {
  aidl::android::hardware::power::CpuHeadroomParams::CalculationType::MIN,
  aidl::android::hardware::power::CpuHeadroomParams::CalculationType::AVERAGE,
};
#pragma clang diagnostic pop
}  // namespace internal
}  // namespace ndk
