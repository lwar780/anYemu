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
enum class SessionHint : int32_t {
  CPU_LOAD_UP = 0,
  CPU_LOAD_DOWN = 1,
  CPU_LOAD_RESET = 2,
  CPU_LOAD_RESUME = 3,
  POWER_EFFICIENCY = 4,
  GPU_LOAD_UP = 5,
  GPU_LOAD_DOWN = 6,
  GPU_LOAD_RESET = 7,
  CPU_LOAD_SPIKE = 8,
  GPU_LOAD_SPIKE = 9,
};

}  // namespace power
}  // namespace hardware
}  // namespace android
}  // namespace aidl
namespace aidl {
namespace android {
namespace hardware {
namespace power {
[[nodiscard]] static inline std::string toString(SessionHint val) {
  switch(val) {
  case SessionHint::CPU_LOAD_UP:
    return "CPU_LOAD_UP";
  case SessionHint::CPU_LOAD_DOWN:
    return "CPU_LOAD_DOWN";
  case SessionHint::CPU_LOAD_RESET:
    return "CPU_LOAD_RESET";
  case SessionHint::CPU_LOAD_RESUME:
    return "CPU_LOAD_RESUME";
  case SessionHint::POWER_EFFICIENCY:
    return "POWER_EFFICIENCY";
  case SessionHint::GPU_LOAD_UP:
    return "GPU_LOAD_UP";
  case SessionHint::GPU_LOAD_DOWN:
    return "GPU_LOAD_DOWN";
  case SessionHint::GPU_LOAD_RESET:
    return "GPU_LOAD_RESET";
  case SessionHint::CPU_LOAD_SPIKE:
    return "CPU_LOAD_SPIKE";
  case SessionHint::GPU_LOAD_SPIKE:
    return "GPU_LOAD_SPIKE";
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
constexpr inline std::array<aidl::android::hardware::power::SessionHint, 10> enum_values<aidl::android::hardware::power::SessionHint> = {
  aidl::android::hardware::power::SessionHint::CPU_LOAD_UP,
  aidl::android::hardware::power::SessionHint::CPU_LOAD_DOWN,
  aidl::android::hardware::power::SessionHint::CPU_LOAD_RESET,
  aidl::android::hardware::power::SessionHint::CPU_LOAD_RESUME,
  aidl::android::hardware::power::SessionHint::POWER_EFFICIENCY,
  aidl::android::hardware::power::SessionHint::GPU_LOAD_UP,
  aidl::android::hardware::power::SessionHint::GPU_LOAD_DOWN,
  aidl::android::hardware::power::SessionHint::GPU_LOAD_RESET,
  aidl::android::hardware::power::SessionHint::CPU_LOAD_SPIKE,
  aidl::android::hardware::power::SessionHint::GPU_LOAD_SPIKE,
};
#pragma clang diagnostic pop
}  // namespace internal
}  // namespace ndk
