/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /opt/homebrew/share/android-commandlinetools/build-tools/37.0.0/aidl --lang=ndk --structured --stability=vintf --version=6 --header_out=/tmp/aidl/out6 -I /tmp/aidl/root -o /tmp/aidl/out6 /tmp/aidl/root/android/hardware/power/Boost.aidl /tmp/aidl/root/android/hardware/power/ChannelConfig.aidl /tmp/aidl/root/android/hardware/power/ChannelMessage.aidl /tmp/aidl/root/android/hardware/power/CompositionData.aidl /tmp/aidl/root/android/hardware/power/CompositionUpdate.aidl /tmp/aidl/root/android/hardware/power/CpuHeadroomParams.aidl /tmp/aidl/root/android/hardware/power/CpuHeadroomResult.aidl /tmp/aidl/root/android/hardware/power/FrameProducer.aidl /tmp/aidl/root/android/hardware/power/FrameProducerUpdate.aidl /tmp/aidl/root/android/hardware/power/GpuHeadroomParams.aidl /tmp/aidl/root/android/hardware/power/GpuHeadroomResult.aidl /tmp/aidl/root/android/hardware/power/IPower.aidl /tmp/aidl/root/android/hardware/power/IPowerHintSession.aidl /tmp/aidl/root/android/hardware/power/LatchedFrameData.aidl /tmp/aidl/root/android/hardware/power/Mode.aidl /tmp/aidl/root/android/hardware/power/SessionConfig.aidl /tmp/aidl/root/android/hardware/power/SessionHint.aidl /tmp/aidl/root/android/hardware/power/SessionMode.aidl /tmp/aidl/root/android/hardware/power/SessionTag.aidl /tmp/aidl/root/android/hardware/power/SupportInfo.aidl /tmp/aidl/root/android/hardware/power/WorkDuration.aidl /tmp/aidl/root/android/hardware/power/WorkDurationFixedV1.aidl /tmp/aidl/root/android/hardware/common/fmq/GrantorDescriptor.aidl /tmp/aidl/root/android/hardware/common/fmq/MQDescriptor.aidl /tmp/aidl/root/android/hardware/common/fmq/SynchronizedReadWrite.aidl /tmp/aidl/root/android/hardware/common/fmq/UnsynchronizedWrite.aidl /tmp/aidl/root/android/hardware/common/NativeHandle.aidl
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
#include <aidl/android/hardware/power/SupportInfo.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl {
namespace android {
namespace hardware {
namespace power {
class SupportInfo {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  class CompositionDataSupportInfo {
  public:
    typedef std::false_type fixed_size;
    static const char* descriptor;

    bool isSupported = false;
    bool disableGpuFences = false;
    int32_t maxBatchSize = 0;
    bool alwaysBatch = false;

    binder_status_t readFromParcel(const AParcel* parcel);
    binder_status_t writeToParcel(AParcel* parcel) const;

    inline bool operator==(const CompositionDataSupportInfo& _rhs) const {
      return std::tie(isSupported, disableGpuFences, maxBatchSize, alwaysBatch) == std::tie(_rhs.isSupported, _rhs.disableGpuFences, _rhs.maxBatchSize, _rhs.alwaysBatch);
    }
    inline bool operator<(const CompositionDataSupportInfo& _rhs) const {
      return std::tie(isSupported, disableGpuFences, maxBatchSize, alwaysBatch) < std::tie(_rhs.isSupported, _rhs.disableGpuFences, _rhs.maxBatchSize, _rhs.alwaysBatch);
    }
    inline bool operator!=(const CompositionDataSupportInfo& _rhs) const {
      return !(*this == _rhs);
    }
    inline bool operator>(const CompositionDataSupportInfo& _rhs) const {
      return _rhs < *this;
    }
    inline bool operator>=(const CompositionDataSupportInfo& _rhs) const {
      return !(*this < _rhs);
    }
    inline bool operator<=(const CompositionDataSupportInfo& _rhs) const {
      return !(_rhs < *this);
    }

    static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
    inline std::string toString() const {
      std::ostringstream _aidl_os;
      _aidl_os << "CompositionDataSupportInfo{";
      _aidl_os << "isSupported: " << ::android::internal::ToString(isSupported);
      _aidl_os << ", disableGpuFences: " << ::android::internal::ToString(disableGpuFences);
      _aidl_os << ", maxBatchSize: " << ::android::internal::ToString(maxBatchSize);
      _aidl_os << ", alwaysBatch: " << ::android::internal::ToString(alwaysBatch);
      _aidl_os << "}";
      return _aidl_os.str();
    }
  };
  class HeadroomSupportInfo {
  public:
    typedef std::false_type fixed_size;
    static const char* descriptor;

    bool isCpuSupported = false;
    bool isGpuSupported = false;
    int32_t cpuMinIntervalMillis = 0;
    int32_t gpuMinIntervalMillis = 0;
    int32_t cpuMinCalculationWindowMillis = 50;
    int32_t cpuMaxCalculationWindowMillis = 10000;
    int32_t gpuMinCalculationWindowMillis = 50;
    int32_t gpuMaxCalculationWindowMillis = 10000;
    int32_t cpuMaxTidCount = 5;

    binder_status_t readFromParcel(const AParcel* parcel);
    binder_status_t writeToParcel(AParcel* parcel) const;

    inline bool operator==(const HeadroomSupportInfo& _rhs) const {
      return std::tie(isCpuSupported, isGpuSupported, cpuMinIntervalMillis, gpuMinIntervalMillis, cpuMinCalculationWindowMillis, cpuMaxCalculationWindowMillis, gpuMinCalculationWindowMillis, gpuMaxCalculationWindowMillis, cpuMaxTidCount) == std::tie(_rhs.isCpuSupported, _rhs.isGpuSupported, _rhs.cpuMinIntervalMillis, _rhs.gpuMinIntervalMillis, _rhs.cpuMinCalculationWindowMillis, _rhs.cpuMaxCalculationWindowMillis, _rhs.gpuMinCalculationWindowMillis, _rhs.gpuMaxCalculationWindowMillis, _rhs.cpuMaxTidCount);
    }
    inline bool operator<(const HeadroomSupportInfo& _rhs) const {
      return std::tie(isCpuSupported, isGpuSupported, cpuMinIntervalMillis, gpuMinIntervalMillis, cpuMinCalculationWindowMillis, cpuMaxCalculationWindowMillis, gpuMinCalculationWindowMillis, gpuMaxCalculationWindowMillis, cpuMaxTidCount) < std::tie(_rhs.isCpuSupported, _rhs.isGpuSupported, _rhs.cpuMinIntervalMillis, _rhs.gpuMinIntervalMillis, _rhs.cpuMinCalculationWindowMillis, _rhs.cpuMaxCalculationWindowMillis, _rhs.gpuMinCalculationWindowMillis, _rhs.gpuMaxCalculationWindowMillis, _rhs.cpuMaxTidCount);
    }
    inline bool operator!=(const HeadroomSupportInfo& _rhs) const {
      return !(*this == _rhs);
    }
    inline bool operator>(const HeadroomSupportInfo& _rhs) const {
      return _rhs < *this;
    }
    inline bool operator>=(const HeadroomSupportInfo& _rhs) const {
      return !(*this < _rhs);
    }
    inline bool operator<=(const HeadroomSupportInfo& _rhs) const {
      return !(_rhs < *this);
    }

    static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
    inline std::string toString() const {
      std::ostringstream _aidl_os;
      _aidl_os << "HeadroomSupportInfo{";
      _aidl_os << "isCpuSupported: " << ::android::internal::ToString(isCpuSupported);
      _aidl_os << ", isGpuSupported: " << ::android::internal::ToString(isGpuSupported);
      _aidl_os << ", cpuMinIntervalMillis: " << ::android::internal::ToString(cpuMinIntervalMillis);
      _aidl_os << ", gpuMinIntervalMillis: " << ::android::internal::ToString(gpuMinIntervalMillis);
      _aidl_os << ", cpuMinCalculationWindowMillis: " << ::android::internal::ToString(cpuMinCalculationWindowMillis);
      _aidl_os << ", cpuMaxCalculationWindowMillis: " << ::android::internal::ToString(cpuMaxCalculationWindowMillis);
      _aidl_os << ", gpuMinCalculationWindowMillis: " << ::android::internal::ToString(gpuMinCalculationWindowMillis);
      _aidl_os << ", gpuMaxCalculationWindowMillis: " << ::android::internal::ToString(gpuMaxCalculationWindowMillis);
      _aidl_os << ", cpuMaxTidCount: " << ::android::internal::ToString(cpuMaxTidCount);
      _aidl_os << "}";
      return _aidl_os.str();
    }
  };
  bool usesSessions = false;
  int64_t boosts = 0L;
  int64_t modes = 0L;
  int64_t sessionHints = 0L;
  int64_t sessionModes = 0L;
  int64_t sessionTags = 0L;
  ::aidl::android::hardware::power::SupportInfo::CompositionDataSupportInfo compositionData;
  ::aidl::android::hardware::power::SupportInfo::HeadroomSupportInfo headroom;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const SupportInfo& _rhs) const {
    return std::tie(usesSessions, boosts, modes, sessionHints, sessionModes, sessionTags, compositionData, headroom) == std::tie(_rhs.usesSessions, _rhs.boosts, _rhs.modes, _rhs.sessionHints, _rhs.sessionModes, _rhs.sessionTags, _rhs.compositionData, _rhs.headroom);
  }
  inline bool operator<(const SupportInfo& _rhs) const {
    return std::tie(usesSessions, boosts, modes, sessionHints, sessionModes, sessionTags, compositionData, headroom) < std::tie(_rhs.usesSessions, _rhs.boosts, _rhs.modes, _rhs.sessionHints, _rhs.sessionModes, _rhs.sessionTags, _rhs.compositionData, _rhs.headroom);
  }
  inline bool operator!=(const SupportInfo& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const SupportInfo& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const SupportInfo& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const SupportInfo& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "SupportInfo{";
    _aidl_os << "usesSessions: " << ::android::internal::ToString(usesSessions);
    _aidl_os << ", boosts: " << ::android::internal::ToString(boosts);
    _aidl_os << ", modes: " << ::android::internal::ToString(modes);
    _aidl_os << ", sessionHints: " << ::android::internal::ToString(sessionHints);
    _aidl_os << ", sessionModes: " << ::android::internal::ToString(sessionModes);
    _aidl_os << ", sessionTags: " << ::android::internal::ToString(sessionTags);
    _aidl_os << ", compositionData: " << ::android::internal::ToString(compositionData);
    _aidl_os << ", headroom: " << ::android::internal::ToString(headroom);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace power
}  // namespace hardware
}  // namespace android
}  // namespace aidl
