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
#include <aidl/android/hardware/radio/data/RouteSelectionDescriptor.h>
#include <aidl/android/hardware/radio/data/TrafficDescriptor.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::radio::data {
class RouteSelectionDescriptor;
class TrafficDescriptor;
}  // namespace aidl::android::hardware::radio::data
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace data {
class UrspRule {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t precedence = 0;
  std::vector<::aidl::android::hardware::radio::data::TrafficDescriptor> trafficDescriptors;
  std::vector<::aidl::android::hardware::radio::data::RouteSelectionDescriptor> routeSelectionDescriptor;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const UrspRule& _rhs) const {
    return std::tie(precedence, trafficDescriptors, routeSelectionDescriptor) == std::tie(_rhs.precedence, _rhs.trafficDescriptors, _rhs.routeSelectionDescriptor);
  }
  inline bool operator<(const UrspRule& _rhs) const {
    return std::tie(precedence, trafficDescriptors, routeSelectionDescriptor) < std::tie(_rhs.precedence, _rhs.trafficDescriptors, _rhs.routeSelectionDescriptor);
  }
  inline bool operator!=(const UrspRule& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const UrspRule& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const UrspRule& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const UrspRule& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "UrspRule{";
    _aidl_os << "precedence: " << ::android::internal::ToString(precedence);
    _aidl_os << ", trafficDescriptors: " << ::android::internal::ToString(trafficDescriptors);
    _aidl_os << ", routeSelectionDescriptor: " << ::android::internal::ToString(routeSelectionDescriptor);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace data
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
