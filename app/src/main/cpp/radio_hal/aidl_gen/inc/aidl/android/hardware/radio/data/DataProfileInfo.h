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
#include <aidl/android/hardware/radio/data/ApnAuthType.h>
#include <aidl/android/hardware/radio/data/PdpProtocolType.h>
#include <aidl/android/hardware/radio/data/TrafficDescriptor.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::radio::data {
class TrafficDescriptor;
}  // namespace aidl::android::hardware::radio::data
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace data {
class DataProfileInfo {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t profileId = 0;
  std::string apn;
  ::aidl::android::hardware::radio::data::PdpProtocolType protocol = ::aidl::android::hardware::radio::data::PdpProtocolType::IP;
  ::aidl::android::hardware::radio::data::PdpProtocolType roamingProtocol = ::aidl::android::hardware::radio::data::PdpProtocolType::IP;
  ::aidl::android::hardware::radio::data::ApnAuthType authType = ::aidl::android::hardware::radio::data::ApnAuthType::NO_PAP_NO_CHAP;
  std::string user;
  std::string password;
  int32_t type = 0;
  int32_t maxConnsTime = 0;
  int32_t maxConns = 0;
  int32_t waitTime = 0;
  bool enabled = false;
  int32_t supportedApnTypesBitmap = 0;
  int32_t bearerBitmap = 0;
  int32_t mtuV4 = 0;
  int32_t mtuV6 = 0;
  bool preferred = false;
  bool persistent = false;
  bool alwaysOn = false;
  ::aidl::android::hardware::radio::data::TrafficDescriptor trafficDescriptor;
  int32_t infrastructureBitmap = 0;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const DataProfileInfo& _rhs) const {
    return std::tie(profileId, apn, protocol, roamingProtocol, authType, user, password, type, maxConnsTime, maxConns, waitTime, enabled, supportedApnTypesBitmap, bearerBitmap, mtuV4, mtuV6, preferred, persistent, alwaysOn, trafficDescriptor, infrastructureBitmap) == std::tie(_rhs.profileId, _rhs.apn, _rhs.protocol, _rhs.roamingProtocol, _rhs.authType, _rhs.user, _rhs.password, _rhs.type, _rhs.maxConnsTime, _rhs.maxConns, _rhs.waitTime, _rhs.enabled, _rhs.supportedApnTypesBitmap, _rhs.bearerBitmap, _rhs.mtuV4, _rhs.mtuV6, _rhs.preferred, _rhs.persistent, _rhs.alwaysOn, _rhs.trafficDescriptor, _rhs.infrastructureBitmap);
  }
  inline bool operator<(const DataProfileInfo& _rhs) const {
    return std::tie(profileId, apn, protocol, roamingProtocol, authType, user, password, type, maxConnsTime, maxConns, waitTime, enabled, supportedApnTypesBitmap, bearerBitmap, mtuV4, mtuV6, preferred, persistent, alwaysOn, trafficDescriptor, infrastructureBitmap) < std::tie(_rhs.profileId, _rhs.apn, _rhs.protocol, _rhs.roamingProtocol, _rhs.authType, _rhs.user, _rhs.password, _rhs.type, _rhs.maxConnsTime, _rhs.maxConns, _rhs.waitTime, _rhs.enabled, _rhs.supportedApnTypesBitmap, _rhs.bearerBitmap, _rhs.mtuV4, _rhs.mtuV6, _rhs.preferred, _rhs.persistent, _rhs.alwaysOn, _rhs.trafficDescriptor, _rhs.infrastructureBitmap);
  }
  inline bool operator!=(const DataProfileInfo& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const DataProfileInfo& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const DataProfileInfo& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const DataProfileInfo& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  enum : int32_t { ID_DEFAULT = 0 };
  enum : int32_t { ID_TETHERED = 1 };
  enum : int32_t { ID_IMS = 2 };
  enum : int32_t { ID_FOTA = 3 };
  enum : int32_t { ID_CBS = 4 };
  enum : int32_t { ID_OEM_BASE = 1000 };
  enum : int32_t { ID_INVALID = -1 };
  enum : int32_t { TYPE_COMMON = 0 };
  enum : int32_t { TYPE_3GPP = 1 };
  enum : int32_t { TYPE_3GPP2 = 2 };
  enum : int32_t { INFRASTRUCTURE_UNKNOWN = 0 };
  enum : int32_t { INFRASTRUCTURE_CELLULAR = 1 };
  enum : int32_t { INFRASTRUCTURE_SATELLITE = 2 };
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "DataProfileInfo{";
    _aidl_os << "profileId: " << ::android::internal::ToString(profileId);
    _aidl_os << ", apn: " << ::android::internal::ToString(apn);
    _aidl_os << ", protocol: " << ::android::internal::ToString(protocol);
    _aidl_os << ", roamingProtocol: " << ::android::internal::ToString(roamingProtocol);
    _aidl_os << ", authType: " << ::android::internal::ToString(authType);
    _aidl_os << ", user: " << ::android::internal::ToString(user);
    _aidl_os << ", password: " << ::android::internal::ToString(password);
    _aidl_os << ", type: " << ::android::internal::ToString(type);
    _aidl_os << ", maxConnsTime: " << ::android::internal::ToString(maxConnsTime);
    _aidl_os << ", maxConns: " << ::android::internal::ToString(maxConns);
    _aidl_os << ", waitTime: " << ::android::internal::ToString(waitTime);
    _aidl_os << ", enabled: " << ::android::internal::ToString(enabled);
    _aidl_os << ", supportedApnTypesBitmap: " << ::android::internal::ToString(supportedApnTypesBitmap);
    _aidl_os << ", bearerBitmap: " << ::android::internal::ToString(bearerBitmap);
    _aidl_os << ", mtuV4: " << ::android::internal::ToString(mtuV4);
    _aidl_os << ", mtuV6: " << ::android::internal::ToString(mtuV6);
    _aidl_os << ", preferred: " << ::android::internal::ToString(preferred);
    _aidl_os << ", persistent: " << ::android::internal::ToString(persistent);
    _aidl_os << ", alwaysOn: " << ::android::internal::ToString(alwaysOn);
    _aidl_os << ", trafficDescriptor: " << ::android::internal::ToString(trafficDescriptor);
    _aidl_os << ", infrastructureBitmap: " << ::android::internal::ToString(infrastructureBitmap);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace data
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
