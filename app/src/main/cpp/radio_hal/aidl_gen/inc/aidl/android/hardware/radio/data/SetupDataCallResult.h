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
#include <aidl/android/hardware/radio/data/DataCallFailCause.h>
#include <aidl/android/hardware/radio/data/LinkAddress.h>
#include <aidl/android/hardware/radio/data/PdpProtocolType.h>
#include <aidl/android/hardware/radio/data/Qos.h>
#include <aidl/android/hardware/radio/data/QosSession.h>
#include <aidl/android/hardware/radio/data/SliceInfo.h>
#include <aidl/android/hardware/radio/data/TrafficDescriptor.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::radio::data {
class LinkAddress;
class QosSession;
class SliceInfo;
class TrafficDescriptor;
}  // namespace aidl::android::hardware::radio::data
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace data {
class SetupDataCallResult {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  ::aidl::android::hardware::radio::data::DataCallFailCause cause = ::aidl::android::hardware::radio::data::DataCallFailCause::NONE;
  int64_t suggestedRetryTime = 0L;
  int32_t cid = 0;
  int32_t active = 0;
  ::aidl::android::hardware::radio::data::PdpProtocolType type = ::aidl::android::hardware::radio::data::PdpProtocolType::IP;
  std::string ifname;
  std::vector<::aidl::android::hardware::radio::data::LinkAddress> addresses;
  std::vector<std::string> dnses;
  std::vector<std::string> gateways;
  std::vector<std::string> pcscf;
  int32_t mtuV4 = 0;
  int32_t mtuV6 = 0;
  ::aidl::android::hardware::radio::data::Qos defaultQos;
  std::vector<::aidl::android::hardware::radio::data::QosSession> qosSessions;
  int8_t handoverFailureMode = 0;
  int32_t pduSessionId = 0;
  std::optional<::aidl::android::hardware::radio::data::SliceInfo> sliceInfo;
  std::vector<::aidl::android::hardware::radio::data::TrafficDescriptor> trafficDescriptors;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const SetupDataCallResult& _rhs) const {
    return std::tie(cause, suggestedRetryTime, cid, active, type, ifname, addresses, dnses, gateways, pcscf, mtuV4, mtuV6, defaultQos, qosSessions, handoverFailureMode, pduSessionId, sliceInfo, trafficDescriptors) == std::tie(_rhs.cause, _rhs.suggestedRetryTime, _rhs.cid, _rhs.active, _rhs.type, _rhs.ifname, _rhs.addresses, _rhs.dnses, _rhs.gateways, _rhs.pcscf, _rhs.mtuV4, _rhs.mtuV6, _rhs.defaultQos, _rhs.qosSessions, _rhs.handoverFailureMode, _rhs.pduSessionId, _rhs.sliceInfo, _rhs.trafficDescriptors);
  }
  inline bool operator<(const SetupDataCallResult& _rhs) const {
    return std::tie(cause, suggestedRetryTime, cid, active, type, ifname, addresses, dnses, gateways, pcscf, mtuV4, mtuV6, defaultQos, qosSessions, handoverFailureMode, pduSessionId, sliceInfo, trafficDescriptors) < std::tie(_rhs.cause, _rhs.suggestedRetryTime, _rhs.cid, _rhs.active, _rhs.type, _rhs.ifname, _rhs.addresses, _rhs.dnses, _rhs.gateways, _rhs.pcscf, _rhs.mtuV4, _rhs.mtuV6, _rhs.defaultQos, _rhs.qosSessions, _rhs.handoverFailureMode, _rhs.pduSessionId, _rhs.sliceInfo, _rhs.trafficDescriptors);
  }
  inline bool operator!=(const SetupDataCallResult& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const SetupDataCallResult& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const SetupDataCallResult& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const SetupDataCallResult& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  enum : int32_t { DATA_CONNECTION_STATUS_INACTIVE = 0 };
  enum : int32_t { DATA_CONNECTION_STATUS_DORMANT = 1 };
  enum : int32_t { DATA_CONNECTION_STATUS_ACTIVE = 2 };
  enum : int8_t { HANDOVER_FAILURE_MODE_LEGACY = 0 };
  enum : int8_t { HANDOVER_FAILURE_MODE_DO_FALLBACK = 1 };
  enum : int8_t { HANDOVER_FAILURE_MODE_NO_FALLBACK_RETRY_HANDOVER = 2 };
  enum : int8_t { HANDOVER_FAILURE_MODE_NO_FALLBACK_RETRY_SETUP_NORMAL = 3 };
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "SetupDataCallResult{";
    _aidl_os << "cause: " << ::android::internal::ToString(cause);
    _aidl_os << ", suggestedRetryTime: " << ::android::internal::ToString(suggestedRetryTime);
    _aidl_os << ", cid: " << ::android::internal::ToString(cid);
    _aidl_os << ", active: " << ::android::internal::ToString(active);
    _aidl_os << ", type: " << ::android::internal::ToString(type);
    _aidl_os << ", ifname: " << ::android::internal::ToString(ifname);
    _aidl_os << ", addresses: " << ::android::internal::ToString(addresses);
    _aidl_os << ", dnses: " << ::android::internal::ToString(dnses);
    _aidl_os << ", gateways: " << ::android::internal::ToString(gateways);
    _aidl_os << ", pcscf: " << ::android::internal::ToString(pcscf);
    _aidl_os << ", mtuV4: " << ::android::internal::ToString(mtuV4);
    _aidl_os << ", mtuV6: " << ::android::internal::ToString(mtuV6);
    _aidl_os << ", defaultQos: " << ::android::internal::ToString(defaultQos);
    _aidl_os << ", qosSessions: " << ::android::internal::ToString(qosSessions);
    _aidl_os << ", handoverFailureMode: " << ::android::internal::ToString(handoverFailureMode);
    _aidl_os << ", pduSessionId: " << ::android::internal::ToString(pduSessionId);
    _aidl_os << ", sliceInfo: " << ::android::internal::ToString(sliceInfo);
    _aidl_os << ", trafficDescriptors: " << ::android::internal::ToString(trafficDescriptors);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace data
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
