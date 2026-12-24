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
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace sim {
class SimRefreshResult {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t type = 0;
  int32_t efId = 0;
  std::string aid;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const SimRefreshResult& _rhs) const {
    return std::tie(type, efId, aid) == std::tie(_rhs.type, _rhs.efId, _rhs.aid);
  }
  inline bool operator<(const SimRefreshResult& _rhs) const {
    return std::tie(type, efId, aid) < std::tie(_rhs.type, _rhs.efId, _rhs.aid);
  }
  inline bool operator!=(const SimRefreshResult& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const SimRefreshResult& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const SimRefreshResult& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const SimRefreshResult& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  enum : int32_t { TYPE_SIM_FILE_UPDATE = 0 };
  enum : int32_t { TYPE_SIM_INIT = 1 };
  enum : int32_t { TYPE_SIM_RESET = 2 };
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "SimRefreshResult{";
    _aidl_os << "type: " << ::android::internal::ToString(type);
    _aidl_os << ", efId: " << ::android::internal::ToString(efId);
    _aidl_os << ", aid: " << ::android::internal::ToString(aid);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace sim
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
