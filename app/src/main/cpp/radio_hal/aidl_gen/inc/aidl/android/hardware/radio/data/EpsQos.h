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
class EpsQos {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t qci = 0;
  ::aidl::android::hardware::radio::data::QosBandwidth downlink;
  ::aidl::android::hardware::radio::data::QosBandwidth uplink;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const EpsQos& _rhs) const {
    return std::tie(qci, downlink, uplink) == std::tie(_rhs.qci, _rhs.downlink, _rhs.uplink);
  }
  inline bool operator<(const EpsQos& _rhs) const {
    return std::tie(qci, downlink, uplink) < std::tie(_rhs.qci, _rhs.downlink, _rhs.uplink);
  }
  inline bool operator!=(const EpsQos& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const EpsQos& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const EpsQos& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const EpsQos& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "EpsQos{";
    _aidl_os << "qci: " << ::android::internal::ToString(qci);
    _aidl_os << ", downlink: " << ::android::internal::ToString(downlink);
    _aidl_os << ", uplink: " << ::android::internal::ToString(uplink);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace data
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
