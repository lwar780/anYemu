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
class Carrier {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  std::string mcc;
  std::string mnc;
  int32_t matchType = 0;
  std::string matchData;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const Carrier& _rhs) const {
    return std::tie(mcc, mnc, matchType, matchData) == std::tie(_rhs.mcc, _rhs.mnc, _rhs.matchType, _rhs.matchData);
  }
  inline bool operator<(const Carrier& _rhs) const {
    return std::tie(mcc, mnc, matchType, matchData) < std::tie(_rhs.mcc, _rhs.mnc, _rhs.matchType, _rhs.matchData);
  }
  inline bool operator!=(const Carrier& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const Carrier& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const Carrier& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const Carrier& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  enum : int32_t { MATCH_TYPE_ALL = 0 };
  enum : int32_t { MATCH_TYPE_SPN = 1 };
  enum : int32_t { MATCH_TYPE_IMSI_PREFIX = 2 };
  enum : int32_t { MATCH_TYPE_GID1 = 3 };
  enum : int32_t { MATCH_TYPE_GID2 = 4 };
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "Carrier{";
    _aidl_os << "mcc: " << ::android::internal::ToString(mcc);
    _aidl_os << ", mnc: " << ::android::internal::ToString(mnc);
    _aidl_os << ", matchType: " << ::android::internal::ToString(matchType);
    _aidl_os << ", matchData: " << ::android::internal::ToString(matchData);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace sim
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
