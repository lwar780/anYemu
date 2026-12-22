/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /opt/homebrew/share/android-commandlinetools/build-tools/37.0.0/aidl --lang=ndk --structured --stability=vintf --version=6 --header_out=/tmp/aidl/out6 -I /tmp/aidl/root -o /tmp/aidl/out6 /tmp/aidl/root/android/hardware/power/Boost.aidl /tmp/aidl/root/android/hardware/power/ChannelConfig.aidl /tmp/aidl/root/android/hardware/power/ChannelMessage.aidl /tmp/aidl/root/android/hardware/power/CompositionData.aidl /tmp/aidl/root/android/hardware/power/CompositionUpdate.aidl /tmp/aidl/root/android/hardware/power/CpuHeadroomParams.aidl /tmp/aidl/root/android/hardware/power/CpuHeadroomResult.aidl /tmp/aidl/root/android/hardware/power/FrameProducer.aidl /tmp/aidl/root/android/hardware/power/FrameProducerUpdate.aidl /tmp/aidl/root/android/hardware/power/GpuHeadroomParams.aidl /tmp/aidl/root/android/hardware/power/GpuHeadroomResult.aidl /tmp/aidl/root/android/hardware/power/IPower.aidl /tmp/aidl/root/android/hardware/power/IPowerHintSession.aidl /tmp/aidl/root/android/hardware/power/LatchedFrameData.aidl /tmp/aidl/root/android/hardware/power/Mode.aidl /tmp/aidl/root/android/hardware/power/SessionConfig.aidl /tmp/aidl/root/android/hardware/power/SessionHint.aidl /tmp/aidl/root/android/hardware/power/SessionMode.aidl /tmp/aidl/root/android/hardware/power/SessionTag.aidl /tmp/aidl/root/android/hardware/power/SupportInfo.aidl /tmp/aidl/root/android/hardware/power/WorkDuration.aidl /tmp/aidl/root/android/hardware/power/WorkDurationFixedV1.aidl /tmp/aidl/root/android/hardware/common/fmq/GrantorDescriptor.aidl /tmp/aidl/root/android/hardware/common/fmq/MQDescriptor.aidl /tmp/aidl/root/android/hardware/common/fmq/SynchronizedReadWrite.aidl /tmp/aidl/root/android/hardware/common/fmq/UnsynchronizedWrite.aidl /tmp/aidl/root/android/hardware/common/NativeHandle.aidl
 *
 * DO NOT CHECK THIS FILE INTO A CODE TREE (e.g. git, etc..).
 * ALWAYS GENERATE THIS FILE FROM UPDATED AIDL COMPILER
 * AS A BUILD INTERMEDIATE ONLY. THIS IS NOT SOURCE CODE.
 */
#include "aidl/android/hardware/power/GpuHeadroomResult.h"

#include <cstdint>
#include <android/binder_parcel.h>
#include <android/binder_parcel_utils.h>
#include <android/binder_status.h>

namespace aidl {
namespace android {
namespace hardware {
namespace power {
const char* GpuHeadroomResult::descriptor = "android.hardware.power.GpuHeadroomResult";

binder_status_t GpuHeadroomResult::readFromParcel(const AParcel* _parcel) {
  binder_status_t _aidl_ret_status;
  int32_t _aidl_tag;
  if ((_aidl_ret_status = ::ndk::AParcel_readData(_parcel, &_aidl_tag)) != STATUS_OK) return _aidl_ret_status;
  switch (static_cast<Tag>(_aidl_tag)) {
  case globalHeadroom: {
    float _aidl_value;
    if ((_aidl_ret_status = ::ndk::AParcel_readData(_parcel, &_aidl_value)) != STATUS_OK) return _aidl_ret_status;
    if constexpr (std::is_trivially_copyable_v<float>) {
      set<globalHeadroom>(_aidl_value);
    } else {
      // NOLINTNEXTLINE(performance-move-const-arg)
      set<globalHeadroom>(std::move(_aidl_value));
    }
    return STATUS_OK; }
  }
  return STATUS_BAD_VALUE;
}
binder_status_t GpuHeadroomResult::writeToParcel(AParcel* _parcel) const {
  binder_status_t _aidl_ret_status = ::ndk::AParcel_writeData(_parcel, static_cast<int32_t>(getTag()));
  if (_aidl_ret_status != STATUS_OK) return _aidl_ret_status;
  switch (getTag()) {
  case globalHeadroom: return ::ndk::AParcel_writeData(_parcel, get<globalHeadroom>());
  }
  __assert2(__FILE__, __LINE__, __PRETTY_FUNCTION__, "can't reach here");
}

}  // namespace power
}  // namespace hardware
}  // namespace android
}  // namespace aidl
