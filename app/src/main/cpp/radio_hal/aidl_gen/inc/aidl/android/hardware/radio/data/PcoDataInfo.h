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
namespace data {
class PcoDataInfo {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t cid = 0;
  std::string bearerProto;
  int32_t pcoId = 0;
  std::vector<uint8_t> contents;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const PcoDataInfo& _rhs) const {
    return std::tie(cid, bearerProto, pcoId, contents) == std::tie(_rhs.cid, _rhs.bearerProto, _rhs.pcoId, _rhs.contents);
  }
  inline bool operator<(const PcoDataInfo& _rhs) const {
    return std::tie(cid, bearerProto, pcoId, contents) < std::tie(_rhs.cid, _rhs.bearerProto, _rhs.pcoId, _rhs.contents);
  }
  inline bool operator!=(const PcoDataInfo& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const PcoDataInfo& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const PcoDataInfo& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const PcoDataInfo& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "PcoDataInfo{";
    _aidl_os << "cid: " << ::android::internal::ToString(cid);
    _aidl_os << ", bearerProto: " << ::android::internal::ToString(bearerProto);
    _aidl_os << ", pcoId: " << ::android::internal::ToString(pcoId);
    _aidl_os << ", contents: " << ::android::internal::ToString(contents);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace data
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
