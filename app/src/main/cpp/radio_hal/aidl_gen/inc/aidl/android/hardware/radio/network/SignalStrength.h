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
#include <aidl/android/hardware/radio/network/CdmaSignalStrength.h>
#include <aidl/android/hardware/radio/network/EvdoSignalStrength.h>
#include <aidl/android/hardware/radio/network/GsmSignalStrength.h>
#include <aidl/android/hardware/radio/network/LteSignalStrength.h>
#include <aidl/android/hardware/radio/network/NrSignalStrength.h>
#include <aidl/android/hardware/radio/network/TdscdmaSignalStrength.h>
#include <aidl/android/hardware/radio/network/WcdmaSignalStrength.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::radio::network {
class CdmaSignalStrength;
class EvdoSignalStrength;
class GsmSignalStrength;
class LteSignalStrength;
class NrSignalStrength;
class TdscdmaSignalStrength;
class WcdmaSignalStrength;
}  // namespace aidl::android::hardware::radio::network
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace network {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
class SignalStrength {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  ::aidl::android::hardware::radio::network::GsmSignalStrength gsm;
  ::aidl::android::hardware::radio::network::CdmaSignalStrength __attribute__((deprecated("Legacy CDMA is unsupported."))) cdma;
  ::aidl::android::hardware::radio::network::EvdoSignalStrength __attribute__((deprecated("Legacy CDMA is unsupported."))) evdo;
  ::aidl::android::hardware::radio::network::LteSignalStrength lte;
  ::aidl::android::hardware::radio::network::TdscdmaSignalStrength tdscdma;
  ::aidl::android::hardware::radio::network::WcdmaSignalStrength wcdma;
  ::aidl::android::hardware::radio::network::NrSignalStrength nr;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const SignalStrength& _rhs) const {
    return std::tie(gsm, cdma, evdo, lte, tdscdma, wcdma, nr) == std::tie(_rhs.gsm, _rhs.cdma, _rhs.evdo, _rhs.lte, _rhs.tdscdma, _rhs.wcdma, _rhs.nr);
  }
  inline bool operator<(const SignalStrength& _rhs) const {
    return std::tie(gsm, cdma, evdo, lte, tdscdma, wcdma, nr) < std::tie(_rhs.gsm, _rhs.cdma, _rhs.evdo, _rhs.lte, _rhs.tdscdma, _rhs.wcdma, _rhs.nr);
  }
  inline bool operator!=(const SignalStrength& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const SignalStrength& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const SignalStrength& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const SignalStrength& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "SignalStrength{";
    _aidl_os << "gsm: " << ::android::internal::ToString(gsm);
    _aidl_os << ", cdma: " << ::android::internal::ToString(cdma);
    _aidl_os << ", evdo: " << ::android::internal::ToString(evdo);
    _aidl_os << ", lte: " << ::android::internal::ToString(lte);
    _aidl_os << ", tdscdma: " << ::android::internal::ToString(tdscdma);
    _aidl_os << ", wcdma: " << ::android::internal::ToString(wcdma);
    _aidl_os << ", nr: " << ::android::internal::ToString(nr);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
#pragma clang diagnostic pop
}  // namespace network
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
