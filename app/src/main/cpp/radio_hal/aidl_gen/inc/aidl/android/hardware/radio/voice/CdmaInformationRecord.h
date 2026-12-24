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
#include <aidl/android/hardware/radio/voice/CdmaDisplayInfoRecord.h>
#include <aidl/android/hardware/radio/voice/CdmaLineControlInfoRecord.h>
#include <aidl/android/hardware/radio/voice/CdmaNumberInfoRecord.h>
#include <aidl/android/hardware/radio/voice/CdmaRedirectingNumberInfoRecord.h>
#include <aidl/android/hardware/radio/voice/CdmaSignalInfoRecord.h>
#include <aidl/android/hardware/radio/voice/CdmaT53AudioControlInfoRecord.h>
#include <aidl/android/hardware/radio/voice/CdmaT53ClirInfoRecord.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::radio::voice {
class CdmaDisplayInfoRecord;
class CdmaLineControlInfoRecord;
class CdmaNumberInfoRecord;
class CdmaRedirectingNumberInfoRecord;
class CdmaSignalInfoRecord;
class CdmaT53AudioControlInfoRecord;
class CdmaT53ClirInfoRecord;
}  // namespace aidl::android::hardware::radio::voice
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace voice {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
class CdmaInformationRecord {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t __attribute__((deprecated("Legacy CDMA is unsupported."))) name = 0;
  std::vector<::aidl::android::hardware::radio::voice::CdmaDisplayInfoRecord> __attribute__((deprecated("Legacy CDMA is unsupported."))) display;
  std::vector<::aidl::android::hardware::radio::voice::CdmaNumberInfoRecord> __attribute__((deprecated("Legacy CDMA is unsupported."))) number;
  std::vector<::aidl::android::hardware::radio::voice::CdmaSignalInfoRecord> __attribute__((deprecated("Legacy CDMA is unsupported."))) signal;
  std::vector<::aidl::android::hardware::radio::voice::CdmaRedirectingNumberInfoRecord> __attribute__((deprecated("Legacy CDMA is unsupported."))) redir;
  std::vector<::aidl::android::hardware::radio::voice::CdmaLineControlInfoRecord> __attribute__((deprecated("Legacy CDMA is unsupported."))) lineCtrl;
  std::vector<::aidl::android::hardware::radio::voice::CdmaT53ClirInfoRecord> __attribute__((deprecated("Legacy CDMA is unsupported."))) clir;
  std::vector<::aidl::android::hardware::radio::voice::CdmaT53AudioControlInfoRecord> __attribute__((deprecated("Legacy CDMA is unsupported."))) audioCtrl;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const CdmaInformationRecord& _rhs) const {
    return std::tie(name, display, number, signal, redir, lineCtrl, clir, audioCtrl) == std::tie(_rhs.name, _rhs.display, _rhs.number, _rhs.signal, _rhs.redir, _rhs.lineCtrl, _rhs.clir, _rhs.audioCtrl);
  }
  inline bool operator<(const CdmaInformationRecord& _rhs) const {
    return std::tie(name, display, number, signal, redir, lineCtrl, clir, audioCtrl) < std::tie(_rhs.name, _rhs.display, _rhs.number, _rhs.signal, _rhs.redir, _rhs.lineCtrl, _rhs.clir, _rhs.audioCtrl);
  }
  inline bool operator!=(const CdmaInformationRecord& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const CdmaInformationRecord& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const CdmaInformationRecord& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const CdmaInformationRecord& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  enum : int32_t { CDMA_MAX_NUMBER_OF_INFO_RECS __attribute__((deprecated("Legacy CDMA is unsupported."))) = 10 };
  enum : int32_t { NAME_DISPLAY __attribute__((deprecated("Legacy CDMA is unsupported."))) = 0 };
  enum : int32_t { NAME_CALLED_PARTY_NUMBER __attribute__((deprecated("Legacy CDMA is unsupported."))) = 1 };
  enum : int32_t { NAME_CALLING_PARTY_NUMBER __attribute__((deprecated("Legacy CDMA is unsupported."))) = 2 };
  enum : int32_t { NAME_CONNECTED_NUMBER __attribute__((deprecated("Legacy CDMA is unsupported."))) = 3 };
  enum : int32_t { NAME_SIGNAL __attribute__((deprecated("Legacy CDMA is unsupported."))) = 4 };
  enum : int32_t { NAME_REDIRECTING_NUMBER __attribute__((deprecated("Legacy CDMA is unsupported."))) = 5 };
  enum : int32_t { NAME_LINE_CONTROL __attribute__((deprecated("Legacy CDMA is unsupported."))) = 6 };
  enum : int32_t { NAME_EXTENDED_DISPLAY __attribute__((deprecated("Legacy CDMA is unsupported."))) = 7 };
  enum : int32_t { NAME_T53_CLIR __attribute__((deprecated("Legacy CDMA is unsupported."))) = 8 };
  enum : int32_t { NAME_T53_RELEASE __attribute__((deprecated("Legacy CDMA is unsupported."))) = 9 };
  enum : int32_t { NAME_T53_AUDIO_CONTROL __attribute__((deprecated("Legacy CDMA is unsupported."))) = 10 };
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "CdmaInformationRecord{";
    _aidl_os << "name: " << ::android::internal::ToString(name);
    _aidl_os << ", display: " << ::android::internal::ToString(display);
    _aidl_os << ", number: " << ::android::internal::ToString(number);
    _aidl_os << ", signal: " << ::android::internal::ToString(signal);
    _aidl_os << ", redir: " << ::android::internal::ToString(redir);
    _aidl_os << ", lineCtrl: " << ::android::internal::ToString(lineCtrl);
    _aidl_os << ", clir: " << ::android::internal::ToString(clir);
    _aidl_os << ", audioCtrl: " << ::android::internal::ToString(audioCtrl);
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
