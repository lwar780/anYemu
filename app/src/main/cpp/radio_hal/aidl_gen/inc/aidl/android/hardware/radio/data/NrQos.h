/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: radio_hal/regen.py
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
#include <aidl/android/hardware/radio/data/QosBandwidth.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::radio::data {
class QosBandwidth;
}  // namespace aidl::android::hardware::radio::data
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace data {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
class NrQos {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t fiveQi = 0;
  ::aidl::android::hardware::radio::data::QosBandwidth downlink;
  ::aidl::android::hardware::radio::data::QosBandwidth uplink;
  int8_t qfi = 0;
  char16_t __attribute__((deprecated("use averagingWindowMillis;"))) averagingWindowMs = '\0';
  int32_t averagingWindowMillis = -1;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const NrQos& _rhs) const {
    return std::tie(fiveQi, downlink, uplink, qfi, averagingWindowMs, averagingWindowMillis) == std::tie(_rhs.fiveQi, _rhs.downlink, _rhs.uplink, _rhs.qfi, _rhs.averagingWindowMs, _rhs.averagingWindowMillis);
  }
  inline bool operator<(const NrQos& _rhs) const {
    return std::tie(fiveQi, downlink, uplink, qfi, averagingWindowMs, averagingWindowMillis) < std::tie(_rhs.fiveQi, _rhs.downlink, _rhs.uplink, _rhs.qfi, _rhs.averagingWindowMs, _rhs.averagingWindowMillis);
  }
  inline bool operator!=(const NrQos& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const NrQos& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const NrQos& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const NrQos& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  enum : int8_t { FLOW_ID_RANGE_MIN = 1 };
  enum : int8_t { FLOW_ID_RANGE_MAX = 63 };
  enum : int32_t { AVERAGING_WINDOW_UNKNOWN = -1 };
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "NrQos{";
    _aidl_os << "fiveQi: " << ::android::internal::ToString(fiveQi);
    _aidl_os << ", downlink: " << ::android::internal::ToString(downlink);
    _aidl_os << ", uplink: " << ::android::internal::ToString(uplink);
    _aidl_os << ", qfi: " << ::android::internal::ToString(qfi);
    _aidl_os << ", averagingWindowMs: " << ::android::internal::ToString(averagingWindowMs);
    _aidl_os << ", averagingWindowMillis: " << ::android::internal::ToString(averagingWindowMillis);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
#pragma clang diagnostic pop
}  // namespace data
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
