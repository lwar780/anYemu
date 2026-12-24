/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: radio_hal/regen.py
 *
 * DO NOT CHECK THIS FILE INTO A CODE TREE (e.g. git, etc..).
 * ALWAYS GENERATE THIS FILE FROM UPDATED AIDL COMPILER
 * AS A BUILD INTERMEDIATE ONLY. THIS IS NOT SOURCE CODE.
 */
#include "aidl/android/hardware/radio/network/AccessTechnologySpecificInfo.h"

#include <cstdint>
#include <android/binder_parcel.h>
#include <android/binder_parcel_utils.h>
#include <android/binder_status.h>

namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace network {
const char* AccessTechnologySpecificInfo::descriptor = "android.hardware.radio.network.AccessTechnologySpecificInfo";

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
binder_status_t AccessTechnologySpecificInfo::readFromParcel(const AParcel* _parcel) {
  binder_status_t _aidl_ret_status;
  int32_t _aidl_tag;
  if ((_aidl_ret_status = ::ndk::AParcel_readData(_parcel, &_aidl_tag)) != STATUS_OK) return _aidl_ret_status;
  switch (static_cast<Tag>(_aidl_tag)) {
  case noinit: {
    bool _aidl_value;
    if ((_aidl_ret_status = ::ndk::AParcel_readData(_parcel, &_aidl_value)) != STATUS_OK) return _aidl_ret_status;
    if constexpr (std::is_trivially_copyable_v<bool>) {
      set<noinit>(_aidl_value);
    } else {
      // NOLINTNEXTLINE(performance-move-const-arg)
      set<noinit>(std::move(_aidl_value));
    }
    return STATUS_OK; }
  case cdmaInfo: {
    ::aidl::android::hardware::radio::network::Cdma2000RegistrationInfo _aidl_value;
    if ((_aidl_ret_status = ::ndk::AParcel_readData(_parcel, &_aidl_value)) != STATUS_OK) return _aidl_ret_status;
    if constexpr (std::is_trivially_copyable_v<::aidl::android::hardware::radio::network::Cdma2000RegistrationInfo>) {
      set<cdmaInfo>(_aidl_value);
    } else {
      // NOLINTNEXTLINE(performance-move-const-arg)
      set<cdmaInfo>(std::move(_aidl_value));
    }
    return STATUS_OK; }
  case eutranInfo: {
    ::aidl::android::hardware::radio::network::EutranRegistrationInfo _aidl_value;
    if ((_aidl_ret_status = ::ndk::AParcel_readData(_parcel, &_aidl_value)) != STATUS_OK) return _aidl_ret_status;
    if constexpr (std::is_trivially_copyable_v<::aidl::android::hardware::radio::network::EutranRegistrationInfo>) {
      set<eutranInfo>(_aidl_value);
    } else {
      // NOLINTNEXTLINE(performance-move-const-arg)
      set<eutranInfo>(std::move(_aidl_value));
    }
    return STATUS_OK; }
  case ngranNrVopsInfo: {
    ::aidl::android::hardware::radio::network::NrVopsInfo _aidl_value;
    if ((_aidl_ret_status = ::ndk::AParcel_readData(_parcel, &_aidl_value)) != STATUS_OK) return _aidl_ret_status;
    if constexpr (std::is_trivially_copyable_v<::aidl::android::hardware::radio::network::NrVopsInfo>) {
      set<ngranNrVopsInfo>(_aidl_value);
    } else {
      // NOLINTNEXTLINE(performance-move-const-arg)
      set<ngranNrVopsInfo>(std::move(_aidl_value));
    }
    return STATUS_OK; }
  case geranDtmSupported: {
    bool _aidl_value;
    if ((_aidl_ret_status = ::ndk::AParcel_readData(_parcel, &_aidl_value)) != STATUS_OK) return _aidl_ret_status;
    if constexpr (std::is_trivially_copyable_v<bool>) {
      set<geranDtmSupported>(_aidl_value);
    } else {
      // NOLINTNEXTLINE(performance-move-const-arg)
      set<geranDtmSupported>(std::move(_aidl_value));
    }
    return STATUS_OK; }
  case nrInfo: {
    ::aidl::android::hardware::radio::network::NrRegistrationInfo _aidl_value;
    if ((_aidl_ret_status = ::ndk::AParcel_readData(_parcel, &_aidl_value)) != STATUS_OK) return _aidl_ret_status;
    if constexpr (std::is_trivially_copyable_v<::aidl::android::hardware::radio::network::NrRegistrationInfo>) {
      set<nrInfo>(_aidl_value);
    } else {
      // NOLINTNEXTLINE(performance-move-const-arg)
      set<nrInfo>(std::move(_aidl_value));
    }
    return STATUS_OK; }
  }
  return STATUS_BAD_VALUE;
}
binder_status_t AccessTechnologySpecificInfo::writeToParcel(AParcel* _parcel) const {
  binder_status_t _aidl_ret_status = ::ndk::AParcel_writeData(_parcel, static_cast<int32_t>(getTag()));
  if (_aidl_ret_status != STATUS_OK) return _aidl_ret_status;
  switch (getTag()) {
  case noinit: return ::ndk::AParcel_writeData(_parcel, get<noinit>());
  #pragma clang diagnostic push
  #pragma clang diagnostic ignored "-Wdeprecated-declarations"
  case cdmaInfo: return ::ndk::AParcel_writeData(_parcel, get<cdmaInfo>());
  #pragma clang diagnostic pop
  case eutranInfo: return ::ndk::AParcel_writeData(_parcel, get<eutranInfo>());
  #pragma clang diagnostic push
  #pragma clang diagnostic ignored "-Wdeprecated-declarations"
  case ngranNrVopsInfo: return ::ndk::AParcel_writeData(_parcel, get<ngranNrVopsInfo>());
  #pragma clang diagnostic pop
  case geranDtmSupported: return ::ndk::AParcel_writeData(_parcel, get<geranDtmSupported>());
  case nrInfo: return ::ndk::AParcel_writeData(_parcel, get<nrInfo>());
  }
  __assert2(__FILE__, __LINE__, __PRETTY_FUNCTION__, "can't reach here");
}
#pragma clang diagnostic pop

}  // namespace network
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
