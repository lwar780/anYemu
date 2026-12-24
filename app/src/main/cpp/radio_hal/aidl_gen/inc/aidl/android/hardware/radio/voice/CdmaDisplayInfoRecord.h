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
namespace voice {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
class CdmaDisplayInfoRecord {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  std::string __attribute__((deprecated("Legacy CDMA is unsupported."))) alphaBuf;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const CdmaDisplayInfoRecord& _rhs) const {
    return std::tie(alphaBuf) == std::tie(_rhs.alphaBuf);
  }
  inline bool operator<(const CdmaDisplayInfoRecord& _rhs) const {
    return std::tie(alphaBuf) < std::tie(_rhs.alphaBuf);
  }
  inline bool operator!=(const CdmaDisplayInfoRecord& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const CdmaDisplayInfoRecord& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const CdmaDisplayInfoRecord& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const CdmaDisplayInfoRecord& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  enum : int32_t { CDMA_ALPHA_INFO_BUFFER_LENGTH __attribute__((deprecated("Legacy CDMA is unsupported."))) = 64 };
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "CdmaDisplayInfoRecord{";
    _aidl_os << "alphaBuf: " << ::android::internal::ToString(alphaBuf);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
#pragma clang diagnostic pop
}  // namespace voice
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
