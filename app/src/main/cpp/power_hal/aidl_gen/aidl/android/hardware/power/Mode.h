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
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <android/binder_enums.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl {
namespace android {
namespace hardware {
namespace power {
enum class Mode : int32_t {
  DOUBLE_TAP_TO_WAKE = 0,
  LOW_POWER = 1,
  SUSTAINED_PERFORMANCE = 2,
  FIXED_PERFORMANCE = 3,
  VR = 4,
  LAUNCH = 5,
  EXPENSIVE_RENDERING = 6,
  INTERACTIVE = 7,
  DEVICE_IDLE = 8,
  DISPLAY_INACTIVE = 9,
  AUDIO_STREAMING_LOW_LATENCY = 10,
  CAMERA_STREAMING_SECURE = 11,
  CAMERA_STREAMING_LOW = 12,
  CAMERA_STREAMING_MID = 13,
  CAMERA_STREAMING_HIGH = 14,
  GAME = 15,
  GAME_LOADING = 16,
  DISPLAY_CHANGE = 17,
  AUTOMOTIVE_PROJECTION = 18,
};

}  // namespace power
}  // namespace hardware
}  // namespace android
}  // namespace aidl
namespace aidl {
namespace android {
namespace hardware {
namespace power {
[[nodiscard]] static inline std::string toString(Mode val) {
  switch(val) {
  case Mode::DOUBLE_TAP_TO_WAKE:
    return "DOUBLE_TAP_TO_WAKE";
  case Mode::LOW_POWER:
    return "LOW_POWER";
  case Mode::SUSTAINED_PERFORMANCE:
    return "SUSTAINED_PERFORMANCE";
  case Mode::FIXED_PERFORMANCE:
    return "FIXED_PERFORMANCE";
  case Mode::VR:
    return "VR";
  case Mode::LAUNCH:
    return "LAUNCH";
  case Mode::EXPENSIVE_RENDERING:
    return "EXPENSIVE_RENDERING";
  case Mode::INTERACTIVE:
    return "INTERACTIVE";
  case Mode::DEVICE_IDLE:
    return "DEVICE_IDLE";
  case Mode::DISPLAY_INACTIVE:
    return "DISPLAY_INACTIVE";
  case Mode::AUDIO_STREAMING_LOW_LATENCY:
    return "AUDIO_STREAMING_LOW_LATENCY";
  case Mode::CAMERA_STREAMING_SECURE:
    return "CAMERA_STREAMING_SECURE";
  case Mode::CAMERA_STREAMING_LOW:
    return "CAMERA_STREAMING_LOW";
  case Mode::CAMERA_STREAMING_MID:
    return "CAMERA_STREAMING_MID";
  case Mode::CAMERA_STREAMING_HIGH:
    return "CAMERA_STREAMING_HIGH";
  case Mode::GAME:
    return "GAME";
  case Mode::GAME_LOADING:
    return "GAME_LOADING";
  case Mode::DISPLAY_CHANGE:
    return "DISPLAY_CHANGE";
  case Mode::AUTOMOTIVE_PROJECTION:
    return "AUTOMOTIVE_PROJECTION";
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
constexpr inline std::array<aidl::android::hardware::power::Mode, 19> enum_values<aidl::android::hardware::power::Mode> = {
  aidl::android::hardware::power::Mode::DOUBLE_TAP_TO_WAKE,
  aidl::android::hardware::power::Mode::LOW_POWER,
  aidl::android::hardware::power::Mode::SUSTAINED_PERFORMANCE,
  aidl::android::hardware::power::Mode::FIXED_PERFORMANCE,
  aidl::android::hardware::power::Mode::VR,
  aidl::android::hardware::power::Mode::LAUNCH,
  aidl::android::hardware::power::Mode::EXPENSIVE_RENDERING,
  aidl::android::hardware::power::Mode::INTERACTIVE,
  aidl::android::hardware::power::Mode::DEVICE_IDLE,
  aidl::android::hardware::power::Mode::DISPLAY_INACTIVE,
  aidl::android::hardware::power::Mode::AUDIO_STREAMING_LOW_LATENCY,
  aidl::android::hardware::power::Mode::CAMERA_STREAMING_SECURE,
  aidl::android::hardware::power::Mode::CAMERA_STREAMING_LOW,
  aidl::android::hardware::power::Mode::CAMERA_STREAMING_MID,
  aidl::android::hardware::power::Mode::CAMERA_STREAMING_HIGH,
  aidl::android::hardware::power::Mode::GAME,
  aidl::android::hardware::power::Mode::GAME_LOADING,
  aidl::android::hardware::power::Mode::DISPLAY_CHANGE,
  aidl::android::hardware::power::Mode::AUTOMOTIVE_PROJECTION,
};
#pragma clang diagnostic pop
}  // namespace internal
}  // namespace ndk
