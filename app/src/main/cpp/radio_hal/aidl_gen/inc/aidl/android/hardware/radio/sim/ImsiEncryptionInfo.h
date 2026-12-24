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
class ImsiEncryptionInfo {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  std::string mcc;
  std::string mnc;
  std::vector<uint8_t> carrierKey;
  std::string keyIdentifier;
  int64_t expirationTime = 0L;
  int8_t keyType = 0;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const ImsiEncryptionInfo& _rhs) const {
    return std::tie(mcc, mnc, carrierKey, keyIdentifier, expirationTime, keyType) == std::tie(_rhs.mcc, _rhs.mnc, _rhs.carrierKey, _rhs.keyIdentifier, _rhs.expirationTime, _rhs.keyType);
  }
  inline bool operator<(const ImsiEncryptionInfo& _rhs) const {
    return std::tie(mcc, mnc, carrierKey, keyIdentifier, expirationTime, keyType) < std::tie(_rhs.mcc, _rhs.mnc, _rhs.carrierKey, _rhs.keyIdentifier, _rhs.expirationTime, _rhs.keyType);
  }
  inline bool operator!=(const ImsiEncryptionInfo& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const ImsiEncryptionInfo& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const ImsiEncryptionInfo& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const ImsiEncryptionInfo& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  enum : int8_t { PUBLIC_KEY_TYPE_EPDG = 1 };
  enum : int8_t { PUBLIC_KEY_TYPE_WLAN = 2 };
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "ImsiEncryptionInfo{";
    _aidl_os << "mcc: " << ::android::internal::ToString(mcc);
    _aidl_os << ", mnc: " << ::android::internal::ToString(mnc);
    _aidl_os << ", carrierKey: " << ::android::internal::ToString(carrierKey);
    _aidl_os << ", keyIdentifier: " << ::android::internal::ToString(keyIdentifier);
    _aidl_os << ", expirationTime: " << ::android::internal::ToString(expirationTime);
    _aidl_os << ", keyType: " << ::android::internal::ToString(keyType);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace sim
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
