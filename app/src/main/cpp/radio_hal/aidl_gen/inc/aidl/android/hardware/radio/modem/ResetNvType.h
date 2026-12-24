/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: radio_hal/regen.py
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
namespace radio {
namespace modem {
enum class ResetNvType : int32_t {
  RELOAD = 0,
  ERASE __attribute__((deprecated("NV APIs are deprecated starting from Android U."))) = 1,
  FACTORY_RESET __attribute__((deprecated("NV APIs are deprecated starting from Android U."))) = 2,
};

}  // namespace modem
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace modem {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
[[nodiscard]] static inline std::string toString(ResetNvType val) {
  switch(val) {
  case ResetNvType::RELOAD:
    return "RELOAD";
  case ResetNvType::ERASE:
    return "ERASE";
  case ResetNvType::FACTORY_RESET:
    return "FACTORY_RESET";
  default:
    return std::to_string(static_cast<int32_t>(val));
  }
}
#pragma clang diagnostic pop
}  // namespace modem
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
namespace ndk {
namespace internal {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc++17-extensions"
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
template <>
constexpr inline std::array<aidl::android::hardware::radio::modem::ResetNvType, 3> enum_values<aidl::android::hardware::radio::modem::ResetNvType> = {
  aidl::android::hardware::radio::modem::ResetNvType::RELOAD,
  aidl::android::hardware::radio::modem::ResetNvType::ERASE,
  aidl::android::hardware::radio::modem::ResetNvType::FACTORY_RESET,
};
#pragma clang diagnostic pop
}  // namespace internal
}  // namespace ndk
