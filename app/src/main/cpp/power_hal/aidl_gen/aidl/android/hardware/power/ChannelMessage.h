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
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>
#include <android/binder_enums.h>
#include <android/binder_interface_utils.h>
#include <android/binder_parcelable_utils.h>
#include <android/binder_to_string.h>
#include <aidl/android/hardware/power/ChannelMessage.h>
#include <aidl/android/hardware/power/SessionHint.h>
#include <aidl/android/hardware/power/SessionMode.h>
#include <aidl/android/hardware/power/WorkDurationFixedV1.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

#ifndef __BIONIC__
#define __assert2(a,b,c,d) ((void)0)
#endif

namespace aidl::android::hardware::power {
class WorkDurationFixedV1;
}  // namespace aidl::android::hardware::power
namespace aidl {
namespace android {
namespace hardware {
namespace power {
class ChannelMessage {
public:
  typedef std::true_type fixed_size;
  static const char* descriptor;

  class ChannelMessageContents {
  public:
    typedef std::true_type fixed_size;
    static const char* descriptor;

    class SessionModeSetter {
    public:
      typedef std::true_type fixed_size;
      static const char* descriptor;

      ::aidl::android::hardware::power::SessionMode modeInt __attribute__((aligned (4))) = ::aidl::android::hardware::power::SessionMode(0);
      bool enabled __attribute__((aligned (1))) = false;

      binder_status_t readFromParcel(const AParcel* parcel);
      binder_status_t writeToParcel(AParcel* parcel) const;

      inline bool operator==(const SessionModeSetter& _rhs) const {
        return std::tie(modeInt, enabled) == std::tie(_rhs.modeInt, _rhs.enabled);
      }
      inline bool operator<(const SessionModeSetter& _rhs) const {
        return std::tie(modeInt, enabled) < std::tie(_rhs.modeInt, _rhs.enabled);
      }
      inline bool operator!=(const SessionModeSetter& _rhs) const {
        return !(*this == _rhs);
      }
      inline bool operator>(const SessionModeSetter& _rhs) const {
        return _rhs < *this;
      }
      inline bool operator>=(const SessionModeSetter& _rhs) const {
        return !(*this < _rhs);
      }
      inline bool operator<=(const SessionModeSetter& _rhs) const {
        return !(_rhs < *this);
      }

      static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
      inline std::string toString() const {
        std::ostringstream _aidl_os;
        _aidl_os << "SessionModeSetter{";
        _aidl_os << "modeInt: " << ::android::internal::ToString(modeInt);
        _aidl_os << ", enabled: " << ::android::internal::ToString(enabled);
        _aidl_os << "}";
        return _aidl_os.str();
      }
    };
    static_assert(offsetof(SessionModeSetter, modeInt) == 0);
    static_assert(sizeof(::aidl::android::hardware::power::SessionMode) == 4);
    static_assert(offsetof(SessionModeSetter, enabled) == 4);
    static_assert(sizeof(bool) == 1);
    static_assert(alignof(SessionModeSetter) == 4);
    static_assert(sizeof(SessionModeSetter) == 8);
    enum class Tag : int8_t {
      reserved = 0,
      targetDuration = 1,
      hint = 2,
      mode = 3,
      workDuration = 4,
    };

    // Expose tag symbols for legacy code
    static const inline Tag reserved = Tag::reserved;
    static const inline Tag targetDuration = Tag::targetDuration;
    static const inline Tag hint = Tag::hint;
    static const inline Tag mode = Tag::mode;
    static const inline Tag workDuration = Tag::workDuration;

    template <Tag _Tag>
    using _at = typename std::tuple_element<static_cast<size_t>(_Tag), std::tuple<std::array<int64_t, 16>, int64_t, ::aidl::android::hardware::power::SessionHint, ::aidl::android::hardware::power::ChannelMessage::ChannelMessageContents::SessionModeSetter, ::aidl::android::hardware::power::WorkDurationFixedV1>>::type;
    template <Tag _Tag, typename _Type>
    static ChannelMessageContents make(_Type&& _arg) {
      ChannelMessageContents _inst;
      _inst.set<_Tag>(std::forward<_Type>(_arg));
      return _inst;
    }
    constexpr Tag getTag() const {
      return _tag;
    }
    template <Tag _Tag>
    const _at<_Tag>& get() const {
      if (_Tag != _tag) { __assert2(__FILE__, __LINE__, __PRETTY_FUNCTION__, "bad access: a wrong tag"); }
      return *(_at<_Tag>*)(&_value);
    }
    template <Tag _Tag>
    _at<_Tag>& get() {
      if (_Tag != _tag) { __assert2(__FILE__, __LINE__, __PRETTY_FUNCTION__, "bad access: a wrong tag"); }
      return *(_at<_Tag>*)(&_value);
    }
    template <Tag _Tag, typename _Type>
    void set(_Type&& _arg) {
      _tag = _Tag;
      get<_Tag>() = std::forward<_Type>(_arg);
    }
    binder_status_t readFromParcel(const AParcel* _parcel);
    binder_status_t writeToParcel(AParcel* _parcel) const;

    static int _cmp(const ChannelMessageContents& _lhs, const ChannelMessageContents& _rhs) {
      return _cmp_value(_lhs.getTag(), _rhs.getTag()) || _cmp_value_at<workDuration>(_lhs, _rhs);
    }
    template <Tag _Tag>
    static int _cmp_value_at(const ChannelMessageContents& _lhs, const ChannelMessageContents& _rhs) {
      if constexpr (_Tag == reserved) {
        return _cmp_value(_lhs.get<_Tag>(), _rhs.get<_Tag>());
      } else {
        return (_lhs.getTag() == _Tag)
          ? _cmp_value(_lhs.get<_Tag>(), _rhs.get<_Tag>())
          : _cmp_value_at<static_cast<Tag>(static_cast<size_t>(_Tag)-1)>(_lhs, _rhs);
      }
    }
    template <typename _Type>
    static int _cmp_value(const _Type& _lhs, const _Type& _rhs) {
      return (_lhs == _rhs) ? 0 : (_lhs < _rhs) ? -1 : 1;
    }
    inline bool operator!=(const ChannelMessageContents&_rhs) const {
      return _cmp(*this, _rhs) != 0;
    }
    inline bool operator<(const ChannelMessageContents&_rhs) const {
      return _cmp(*this, _rhs) < 0;
    }
    inline bool operator<=(const ChannelMessageContents&_rhs) const {
      return _cmp(*this, _rhs) <= 0;
    }
    inline bool operator==(const ChannelMessageContents&_rhs) const {
      return _cmp(*this, _rhs) == 0;
    }
    inline bool operator>(const ChannelMessageContents&_rhs) const {
      return _cmp(*this, _rhs) > 0;
    }
    inline bool operator>=(const ChannelMessageContents&_rhs) const {
      return _cmp(*this, _rhs) >= 0;
    }
    static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
    inline std::string toString() const {
      std::ostringstream os;
      os << "ChannelMessageContents{";
      switch (getTag()) {
      case reserved: os << "reserved: " << ::android::internal::ToString(get<reserved>()); break;
      case targetDuration: os << "targetDuration: " << ::android::internal::ToString(get<targetDuration>()); break;
      case hint: os << "hint: " << ::android::internal::ToString(get<hint>()); break;
      case mode: os << "mode: " << ::android::internal::ToString(get<mode>()); break;
      case workDuration: os << "workDuration: " << ::android::internal::ToString(get<workDuration>()); break;
      }
      os << "}";
      return os.str();
    }
  private:
    Tag _tag = reserved;
    uint8_t _zero_pad[7] __attribute__((unused)) = {};
    union _value_t {
      _value_t() {}
      ~_value_t() {}
      std::array<int64_t, 16> reserved __attribute__((aligned (8))) = std::array<int64_t, 16>({{0L, 0L, 0L, 0L, 0L, 0L, 0L, 0L, 0L, 0L, 0L, 0L, 0L, 0L, 0L, 0L}});
      int64_t targetDuration __attribute__((aligned (8)));
      ::aidl::android::hardware::power::SessionHint hint __attribute__((aligned (4)));
      ::aidl::android::hardware::power::ChannelMessage::ChannelMessageContents::SessionModeSetter mode __attribute__((aligned (4)));
      ::aidl::android::hardware::power::WorkDurationFixedV1 workDuration __attribute__((aligned (8)));
    } _value;
  };
  static_assert(sizeof(std::array<int64_t, 16>) == 128);
  static_assert(sizeof(int64_t) == 8);
  static_assert(sizeof(::aidl::android::hardware::power::SessionHint) == 4);
  static_assert(sizeof(::aidl::android::hardware::power::ChannelMessage::ChannelMessageContents::SessionModeSetter) == 8);
  static_assert(sizeof(::aidl::android::hardware::power::WorkDurationFixedV1) == 32);
  static_assert(alignof(ChannelMessageContents) == 8);
  static_assert(sizeof(ChannelMessageContents) == 136);
  int32_t sessionID __attribute__((aligned (4))) = 0;
  int64_t timeStampNanos __attribute__((aligned (8))) = 0L;
  ::aidl::android::hardware::power::ChannelMessage::ChannelMessageContents data __attribute__((aligned (8)));

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const ChannelMessage& _rhs) const {
    return std::tie(sessionID, timeStampNanos, data) == std::tie(_rhs.sessionID, _rhs.timeStampNanos, _rhs.data);
  }
  inline bool operator<(const ChannelMessage& _rhs) const {
    return std::tie(sessionID, timeStampNanos, data) < std::tie(_rhs.sessionID, _rhs.timeStampNanos, _rhs.data);
  }
  inline bool operator!=(const ChannelMessage& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const ChannelMessage& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const ChannelMessage& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const ChannelMessage& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "ChannelMessage{";
    _aidl_os << "sessionID: " << ::android::internal::ToString(sessionID);
    _aidl_os << ", timeStampNanos: " << ::android::internal::ToString(timeStampNanos);
    _aidl_os << ", data: " << ::android::internal::ToString(data);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
static_assert(offsetof(ChannelMessage, sessionID) == 0);
static_assert(sizeof(int32_t) == 4);
static_assert(offsetof(ChannelMessage, timeStampNanos) == 8);
static_assert(sizeof(int64_t) == 8);
static_assert(offsetof(ChannelMessage, data) == 16);
static_assert(sizeof(::aidl::android::hardware::power::ChannelMessage::ChannelMessageContents) == 136);
static_assert(alignof(ChannelMessage) == 8);
static_assert(sizeof(ChannelMessage) == 152);
}  // namespace power
}  // namespace hardware
}  // namespace android
}  // namespace aidl
namespace aidl {
namespace android {
namespace hardware {
namespace power {
[[nodiscard]] static inline std::string toString(ChannelMessage::ChannelMessageContents::Tag val) {
  switch(val) {
  case ChannelMessage::ChannelMessageContents::Tag::reserved:
    return "reserved";
  case ChannelMessage::ChannelMessageContents::Tag::targetDuration:
    return "targetDuration";
  case ChannelMessage::ChannelMessageContents::Tag::hint:
    return "hint";
  case ChannelMessage::ChannelMessageContents::Tag::mode:
    return "mode";
  case ChannelMessage::ChannelMessageContents::Tag::workDuration:
    return "workDuration";
  default:
    return std::to_string(static_cast<int8_t>(val));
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
constexpr inline std::array<aidl::android::hardware::power::ChannelMessage::ChannelMessageContents::Tag, 5> enum_values<aidl::android::hardware::power::ChannelMessage::ChannelMessageContents::Tag> = {
  aidl::android::hardware::power::ChannelMessage::ChannelMessageContents::Tag::reserved,
  aidl::android::hardware::power::ChannelMessage::ChannelMessageContents::Tag::targetDuration,
  aidl::android::hardware::power::ChannelMessage::ChannelMessageContents::Tag::hint,
  aidl::android::hardware::power::ChannelMessage::ChannelMessageContents::Tag::mode,
  aidl::android::hardware::power::ChannelMessage::ChannelMessageContents::Tag::workDuration,
};
#pragma clang diagnostic pop
}  // namespace internal
}  // namespace ndk
