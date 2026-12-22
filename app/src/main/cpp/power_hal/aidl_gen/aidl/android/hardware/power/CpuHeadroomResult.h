/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /opt/homebrew/share/android-commandlinetools/build-tools/37.0.0/aidl --lang=ndk --structured --stability=vintf --version=6 --header_out=/tmp/aidl/out6 -I /tmp/aidl/root -o /tmp/aidl/out6 /tmp/aidl/root/android/hardware/power/Boost.aidl /tmp/aidl/root/android/hardware/power/ChannelConfig.aidl /tmp/aidl/root/android/hardware/power/ChannelMessage.aidl /tmp/aidl/root/android/hardware/power/CompositionData.aidl /tmp/aidl/root/android/hardware/power/CompositionUpdate.aidl /tmp/aidl/root/android/hardware/power/CpuHeadroomParams.aidl /tmp/aidl/root/android/hardware/power/CpuHeadroomResult.aidl /tmp/aidl/root/android/hardware/power/FrameProducer.aidl /tmp/aidl/root/android/hardware/power/FrameProducerUpdate.aidl /tmp/aidl/root/android/hardware/power/GpuHeadroomParams.aidl /tmp/aidl/root/android/hardware/power/GpuHeadroomResult.aidl /tmp/aidl/root/android/hardware/power/IPower.aidl /tmp/aidl/root/android/hardware/power/IPowerHintSession.aidl /tmp/aidl/root/android/hardware/power/LatchedFrameData.aidl /tmp/aidl/root/android/hardware/power/Mode.aidl /tmp/aidl/root/android/hardware/power/SessionConfig.aidl /tmp/aidl/root/android/hardware/power/SessionHint.aidl /tmp/aidl/root/android/hardware/power/SessionMode.aidl /tmp/aidl/root/android/hardware/power/SessionTag.aidl /tmp/aidl/root/android/hardware/power/SupportInfo.aidl /tmp/aidl/root/android/hardware/power/WorkDuration.aidl /tmp/aidl/root/android/hardware/power/WorkDurationFixedV1.aidl /tmp/aidl/root/android/hardware/common/fmq/GrantorDescriptor.aidl /tmp/aidl/root/android/hardware/common/fmq/MQDescriptor.aidl /tmp/aidl/root/android/hardware/common/fmq/SynchronizedReadWrite.aidl /tmp/aidl/root/android/hardware/common/fmq/UnsynchronizedWrite.aidl /tmp/aidl/root/android/hardware/common/NativeHandle.aidl
 *
 * DO NOT CHECK THIS FILE INTO A CODE TREE (e.g. git, etc..).
 * ALWAYS GENERATE THIS FILE FROM UPDATED AIDL COMPILER
 * AS A BUILD INTERMEDIATE ONLY. THIS IS NOT SOURCE CODE.
 */
#pragma once

#include <array>
#include <cassert>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>
#include <android/binder_enums.h>
#include <android/binder_interface_utils.h>
#include <android/binder_parcelable_utils.h>
#include <android/binder_to_string.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

#ifndef __BIONIC__
#define __assert2(a,b,c,d) ((void)0)
#endif

namespace aidl {
namespace android {
namespace hardware {
namespace power {
class CpuHeadroomResult {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  enum class Tag : int32_t {
    globalHeadroom = 0,
  };

  // Expose tag symbols for legacy code
  static const inline Tag globalHeadroom = Tag::globalHeadroom;

  template<typename _Tp>
  static constexpr bool _not_self = !std::is_same_v<std::remove_cv_t<std::remove_reference_t<_Tp>>, CpuHeadroomResult>;

  CpuHeadroomResult() : _value(std::in_place_index<static_cast<size_t>(globalHeadroom)>, float(0.000000f)) { }

  template <typename _Tp, typename = std::enable_if_t<
      _not_self<_Tp> &&
      std::is_constructible_v<std::variant<float>, _Tp>
    >>
  // NOLINTNEXTLINE(google-explicit-constructor)
  constexpr CpuHeadroomResult(_Tp&& _arg)
      : _value(std::forward<_Tp>(_arg)) {}

  template <size_t _Np, typename... _Tp>
  constexpr explicit CpuHeadroomResult(std::in_place_index_t<_Np>, _Tp&&... _args)
      : _value(std::in_place_index<_Np>, std::forward<_Tp>(_args)...) {}

  template <Tag _tag, typename... _Tp>
  static CpuHeadroomResult make(_Tp&&... _args) {
    return CpuHeadroomResult(std::in_place_index<static_cast<size_t>(_tag)>, std::forward<_Tp>(_args)...);
  }

  template <Tag _tag, typename _Tp, typename... _Up>
  static CpuHeadroomResult make(std::initializer_list<_Tp> _il, _Up&&... _args) {
    return CpuHeadroomResult(std::in_place_index<static_cast<size_t>(_tag)>, std::move(_il), std::forward<_Up>(_args)...);
  }

  Tag getTag() const {
    return static_cast<Tag>(_value.index());
  }

  template <Tag _tag>
  const auto& get() const {
    if (getTag() != _tag) { __assert2(__FILE__, __LINE__, __PRETTY_FUNCTION__, "bad access: a wrong tag"); }
    return std::get<static_cast<size_t>(_tag)>(_value);
  }

  template <Tag _tag>
  auto& get() {
    if (getTag() != _tag) { __assert2(__FILE__, __LINE__, __PRETTY_FUNCTION__, "bad access: a wrong tag"); }
    return std::get<static_cast<size_t>(_tag)>(_value);
  }

  template <Tag _tag, typename... _Tp>
  void set(_Tp&&... _args) {
    _value.emplace<static_cast<size_t>(_tag)>(std::forward<_Tp>(_args)...);
  }

  binder_status_t readFromParcel(const AParcel* _parcel);
  binder_status_t writeToParcel(AParcel* _parcel) const;

  inline bool operator==(const CpuHeadroomResult& _rhs) const {
    return _value == _rhs._value;
  }
  inline bool operator<(const CpuHeadroomResult& _rhs) const {
    return _value < _rhs._value;
  }
  inline bool operator!=(const CpuHeadroomResult& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const CpuHeadroomResult& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const CpuHeadroomResult& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const CpuHeadroomResult& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream os;
    os << "CpuHeadroomResult{";
    switch (getTag()) {
    case globalHeadroom: os << "globalHeadroom: " << ::android::internal::ToString(get<globalHeadroom>()); break;
    }
    os << "}";
    return os.str();
  }
private:
  std::variant<float> _value;
};
}  // namespace power
}  // namespace hardware
}  // namespace android
}  // namespace aidl
namespace aidl {
namespace android {
namespace hardware {
namespace power {
[[nodiscard]] static inline std::string toString(CpuHeadroomResult::Tag val) {
  switch(val) {
  case CpuHeadroomResult::Tag::globalHeadroom:
    return "globalHeadroom";
  default:
    return std::to_string(static_cast<int32_t>(val));
  }
}
}  // namespace power
}  // namespace hardware
}  // namespace android
}  // namespace aidl
namespace ndk {
namespace internal {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc++17-extensions"
template <>
constexpr inline std::array<aidl::android::hardware::power::CpuHeadroomResult::Tag, 1> enum_values<aidl::android::hardware::power::CpuHeadroomResult::Tag> = {
  aidl::android::hardware::power::CpuHeadroomResult::Tag::globalHeadroom,
};
#pragma clang diagnostic pop
}  // namespace internal
}  // namespace ndk
