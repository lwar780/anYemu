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
#include <aidl/android/hardware/radio/voice/AudioQuality.h>
#include <aidl/android/hardware/radio/voice/UusInfo.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::radio::voice {
class UusInfo;
}  // namespace aidl::android::hardware::radio::voice
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace voice {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
class Call {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t state = 0;
  int32_t index = 0;
  int32_t toa = 0;
  bool isMpty = false;
  bool isMT = false;
  int8_t als = 0;
  bool isVoice = false;
  bool __attribute__((deprecated("Legacy CDMA is unsupported."))) isVoicePrivacy = false;
  std::string number;
  int32_t numberPresentation = 0;
  std::string name;
  int32_t namePresentation = 0;
  std::vector<::aidl::android::hardware::radio::voice::UusInfo> uusInfo;
  ::aidl::android::hardware::radio::voice::AudioQuality audioQuality = ::aidl::android::hardware::radio::voice::AudioQuality::UNSPECIFIED;
  std::string forwardedNumber;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const Call& _rhs) const {
    return std::tie(state, index, toa, isMpty, isMT, als, isVoice, isVoicePrivacy, number, numberPresentation, name, namePresentation, uusInfo, audioQuality, forwardedNumber) == std::tie(_rhs.state, _rhs.index, _rhs.toa, _rhs.isMpty, _rhs.isMT, _rhs.als, _rhs.isVoice, _rhs.isVoicePrivacy, _rhs.number, _rhs.numberPresentation, _rhs.name, _rhs.namePresentation, _rhs.uusInfo, _rhs.audioQuality, _rhs.forwardedNumber);
  }
  inline bool operator<(const Call& _rhs) const {
    return std::tie(state, index, toa, isMpty, isMT, als, isVoice, isVoicePrivacy, number, numberPresentation, name, namePresentation, uusInfo, audioQuality, forwardedNumber) < std::tie(_rhs.state, _rhs.index, _rhs.toa, _rhs.isMpty, _rhs.isMT, _rhs.als, _rhs.isVoice, _rhs.isVoicePrivacy, _rhs.number, _rhs.numberPresentation, _rhs.name, _rhs.namePresentation, _rhs.uusInfo, _rhs.audioQuality, _rhs.forwardedNumber);
  }
  inline bool operator!=(const Call& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const Call& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const Call& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const Call& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  enum : int32_t { PRESENTATION_ALLOWED = 0 };
  enum : int32_t { PRESENTATION_RESTRICTED = 1 };
  enum : int32_t { PRESENTATION_UNKNOWN = 2 };
  enum : int32_t { PRESENTATION_PAYPHONE = 3 };
  enum : int32_t { STATE_ACTIVE = 0 };
  enum : int32_t { STATE_HOLDING = 1 };
  enum : int32_t { STATE_DIALING = 2 };
  enum : int32_t { STATE_ALERTING = 3 };
  enum : int32_t { STATE_INCOMING = 4 };
  enum : int32_t { STATE_WAITING = 5 };
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "Call{";
    _aidl_os << "state: " << ::android::internal::ToString(state);
    _aidl_os << ", index: " << ::android::internal::ToString(index);
    _aidl_os << ", toa: " << ::android::internal::ToString(toa);
    _aidl_os << ", isMpty: " << ::android::internal::ToString(isMpty);
    _aidl_os << ", isMT: " << ::android::internal::ToString(isMT);
    _aidl_os << ", als: " << ::android::internal::ToString(als);
    _aidl_os << ", isVoice: " << ::android::internal::ToString(isVoice);
    _aidl_os << ", isVoicePrivacy: " << ::android::internal::ToString(isVoicePrivacy);
    _aidl_os << ", number: " << ::android::internal::ToString(number);
    _aidl_os << ", numberPresentation: " << ::android::internal::ToString(numberPresentation);
    _aidl_os << ", name: " << ::android::internal::ToString(name);
    _aidl_os << ", namePresentation: " << ::android::internal::ToString(namePresentation);
    _aidl_os << ", uusInfo: " << ::android::internal::ToString(uusInfo);
    _aidl_os << ", audioQuality: " << ::android::internal::ToString(audioQuality);
    _aidl_os << ", forwardedNumber: " << ::android::internal::ToString(forwardedNumber);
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
