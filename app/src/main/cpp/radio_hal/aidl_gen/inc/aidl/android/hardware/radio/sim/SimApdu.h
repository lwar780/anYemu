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
class SimApdu {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t sessionId = 0;
  int32_t cla = 0;
  int32_t instruction = 0;
  int32_t p1 = 0;
  int32_t p2 = 0;
  int32_t p3 = 0;
  std::string data;
  bool isEs10 = false;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const SimApdu& _rhs) const {
    return std::tie(sessionId, cla, instruction, p1, p2, p3, data, isEs10) == std::tie(_rhs.sessionId, _rhs.cla, _rhs.instruction, _rhs.p1, _rhs.p2, _rhs.p3, _rhs.data, _rhs.isEs10);
  }
  inline bool operator<(const SimApdu& _rhs) const {
    return std::tie(sessionId, cla, instruction, p1, p2, p3, data, isEs10) < std::tie(_rhs.sessionId, _rhs.cla, _rhs.instruction, _rhs.p1, _rhs.p2, _rhs.p3, _rhs.data, _rhs.isEs10);
  }
  inline bool operator!=(const SimApdu& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const SimApdu& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const SimApdu& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const SimApdu& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "SimApdu{";
    _aidl_os << "sessionId: " << ::android::internal::ToString(sessionId);
    _aidl_os << ", cla: " << ::android::internal::ToString(cla);
    _aidl_os << ", instruction: " << ::android::internal::ToString(instruction);
    _aidl_os << ", p1: " << ::android::internal::ToString(p1);
    _aidl_os << ", p2: " << ::android::internal::ToString(p2);
    _aidl_os << ", p3: " << ::android::internal::ToString(p3);
    _aidl_os << ", data: " << ::android::internal::ToString(data);
    _aidl_os << ", isEs10: " << ::android::internal::ToString(isEs10);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace sim
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
