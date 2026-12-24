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
namespace sim {
enum class SimLockMultiSimPolicy : int32_t {
  NO_MULTISIM_POLICY = 0,
  ONE_VALID_SIM_MUST_BE_PRESENT = 1,
  APPLY_TO_ALL_SLOTS = 2,
  APPLY_TO_ONLY_SLOT_1 = 3,
  VALID_SIM_MUST_PRESENT_ON_SLOT_1 = 4,
  ACTIVE_SERVICE_ON_SLOT_1_TO_UNBLOCK_OTHER_SLOTS = 5,
  ACTIVE_SERVICE_ON_ANY_SLOT_TO_UNBLOCK_OTHER_SLOTS = 6,
  ALL_SIMS_MUST_BE_VALID = 7,
  SLOT_POLICY_OTHER = 8,
};

}  // namespace sim
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace sim {
[[nodiscard]] static inline std::string toString(SimLockMultiSimPolicy val) {
  switch(val) {
  case SimLockMultiSimPolicy::NO_MULTISIM_POLICY:
    return "NO_MULTISIM_POLICY";
  case SimLockMultiSimPolicy::ONE_VALID_SIM_MUST_BE_PRESENT:
    return "ONE_VALID_SIM_MUST_BE_PRESENT";
  case SimLockMultiSimPolicy::APPLY_TO_ALL_SLOTS:
    return "APPLY_TO_ALL_SLOTS";
  case SimLockMultiSimPolicy::APPLY_TO_ONLY_SLOT_1:
    return "APPLY_TO_ONLY_SLOT_1";
  case SimLockMultiSimPolicy::VALID_SIM_MUST_PRESENT_ON_SLOT_1:
    return "VALID_SIM_MUST_PRESENT_ON_SLOT_1";
  case SimLockMultiSimPolicy::ACTIVE_SERVICE_ON_SLOT_1_TO_UNBLOCK_OTHER_SLOTS:
    return "ACTIVE_SERVICE_ON_SLOT_1_TO_UNBLOCK_OTHER_SLOTS";
  case SimLockMultiSimPolicy::ACTIVE_SERVICE_ON_ANY_SLOT_TO_UNBLOCK_OTHER_SLOTS:
    return "ACTIVE_SERVICE_ON_ANY_SLOT_TO_UNBLOCK_OTHER_SLOTS";
  case SimLockMultiSimPolicy::ALL_SIMS_MUST_BE_VALID:
    return "ALL_SIMS_MUST_BE_VALID";
  case SimLockMultiSimPolicy::SLOT_POLICY_OTHER:
    return "SLOT_POLICY_OTHER";
  default:
    return std::to_string(static_cast<int32_t>(val));
  }
}
}  // namespace sim
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
namespace ndk {
namespace internal {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc++17-extensions"
template <>
constexpr inline std::array<aidl::android::hardware::radio::sim::SimLockMultiSimPolicy, 9> enum_values<aidl::android::hardware::radio::sim::SimLockMultiSimPolicy> = {
  aidl::android::hardware::radio::sim::SimLockMultiSimPolicy::NO_MULTISIM_POLICY,
  aidl::android::hardware::radio::sim::SimLockMultiSimPolicy::ONE_VALID_SIM_MUST_BE_PRESENT,
  aidl::android::hardware::radio::sim::SimLockMultiSimPolicy::APPLY_TO_ALL_SLOTS,
  aidl::android::hardware::radio::sim::SimLockMultiSimPolicy::APPLY_TO_ONLY_SLOT_1,
  aidl::android::hardware::radio::sim::SimLockMultiSimPolicy::VALID_SIM_MUST_PRESENT_ON_SLOT_1,
  aidl::android::hardware::radio::sim::SimLockMultiSimPolicy::ACTIVE_SERVICE_ON_SLOT_1_TO_UNBLOCK_OTHER_SLOTS,
  aidl::android::hardware::radio::sim::SimLockMultiSimPolicy::ACTIVE_SERVICE_ON_ANY_SLOT_TO_UNBLOCK_OTHER_SLOTS,
  aidl::android::hardware::radio::sim::SimLockMultiSimPolicy::ALL_SIMS_MUST_BE_VALID,
  aidl::android::hardware::radio::sim::SimLockMultiSimPolicy::SLOT_POLICY_OTHER,
};
#pragma clang diagnostic pop
}  // namespace internal
}  // namespace ndk
