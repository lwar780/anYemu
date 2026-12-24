/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /opt/homebrew/share/android-commandlinetools/build-tools/35.0.0/aidl --lang=ndk --stability=vintf --structured --min_sdk_version=30 --version=2 --hash=9499fec09c544e9de5be3c87125721600f8ade66 -I /tmp/aidl_fetch -h anYemu/app/src/main/cpp/allocator_hal/aidl_gen/inc -o anYemu/app/src/main/cpp/allocator_hal/aidl_gen/src /tmp/aidl_fetch/android/hardware/graphics/allocator/IAllocator.aidl /tmp/aidl_fetch/android/hardware/graphics/allocator/AllocationResult.aidl /tmp/aidl_fetch/android/hardware/graphics/allocator/BufferDescriptorInfo.aidl /tmp/aidl_fetch/android/hardware/graphics/allocator/AllocationError.aidl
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
#include <aidl/android/hardware/common/NativeHandle.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::common {
class NativeHandle;
}  // namespace aidl::android::hardware::common
namespace aidl {
namespace android {
namespace hardware {
namespace graphics {
namespace allocator {
class AllocationResult {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t stride = 0;
  std::vector<::aidl::android::hardware::common::NativeHandle> buffers;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const AllocationResult& _rhs) const {
    return std::tie(stride, buffers) == std::tie(_rhs.stride, _rhs.buffers);
  }
  inline bool operator<(const AllocationResult& _rhs) const {
    return std::tie(stride, buffers) < std::tie(_rhs.stride, _rhs.buffers);
  }
  inline bool operator!=(const AllocationResult& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const AllocationResult& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const AllocationResult& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const AllocationResult& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "AllocationResult{";
    _aidl_os << "stride: " << ::android::internal::ToString(stride);
    _aidl_os << ", buffers: " << ::android::internal::ToString(buffers);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace allocator
}  // namespace graphics
}  // namespace hardware
}  // namespace android
}  // namespace aidl
