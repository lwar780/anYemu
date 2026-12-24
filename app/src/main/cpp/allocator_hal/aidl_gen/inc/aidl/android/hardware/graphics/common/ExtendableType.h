/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /opt/homebrew/share/android-commandlinetools/build-tools/35.0.0/aidl --lang=ndk --stability=vintf --structured --min_sdk_version=30 --version=4 -I /tmp/aidl_fetch -h anYemu/app/src/main/cpp/allocator_hal/aidl_gen/inc -o anYemu/app/src/main/cpp/allocator_hal/aidl_gen/src /tmp/aidl_fetch/android/hardware/graphics/common/PixelFormat.aidl /tmp/aidl_fetch/android/hardware/graphics/common/BufferUsage.aidl /tmp/aidl_fetch/android/hardware/graphics/common/ExtendableType.aidl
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
namespace graphics {
namespace common {
class ExtendableType {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  std::string name;
  int64_t value = 0L;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const ExtendableType& _rhs) const {
    return std::tie(name, value) == std::tie(_rhs.name, _rhs.value);
  }
  inline bool operator<(const ExtendableType& _rhs) const {
    return std::tie(name, value) < std::tie(_rhs.name, _rhs.value);
  }
  inline bool operator!=(const ExtendableType& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const ExtendableType& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const ExtendableType& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const ExtendableType& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "ExtendableType{";
    _aidl_os << "name: " << ::android::internal::ToString(name);
    _aidl_os << ", value: " << ::android::internal::ToString(value);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace common
}  // namespace graphics
}  // namespace hardware
}  // namespace android
}  // namespace aidl
