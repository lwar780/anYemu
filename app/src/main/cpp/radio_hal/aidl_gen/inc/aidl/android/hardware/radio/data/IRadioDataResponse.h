/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: radio_hal/regen.py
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
#include <aidl/android/hardware/radio/RadioIndicationType.h>
#include <aidl/android/hardware/radio/RadioResponseInfo.h>
#include <aidl/android/hardware/radio/data/KeepaliveStatus.h>
#include <aidl/android/hardware/radio/data/SetupDataCallResult.h>
#include <aidl/android/hardware/radio/data/SlicingConfig.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::radio {
class RadioResponseInfo;
}  // namespace aidl::android::hardware::radio
namespace aidl::android::hardware::radio::data {
class KeepaliveStatus;
class SetupDataCallResult;
class SlicingConfig;
}  // namespace aidl::android::hardware::radio::data
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace data {
class IRadioDataResponseDelegator;

class IRadioDataResponse : public ::ndk::ICInterface {
public:
  typedef IRadioDataResponseDelegator DefaultDelegator;
  static const char* descriptor;
  IRadioDataResponse();
  virtual ~IRadioDataResponse();

  static inline const int32_t version = 5;
  static inline const std::string hash = "6acb69b7e1400ebd9d4e169667e93f778d3ec27c";
  static constexpr uint32_t TRANSACTION_acknowledgeRequest = FIRST_CALL_TRANSACTION + 0;
  static constexpr uint32_t TRANSACTION_allocatePduSessionIdResponse = FIRST_CALL_TRANSACTION + 1;
  static constexpr uint32_t TRANSACTION_cancelHandoverResponse = FIRST_CALL_TRANSACTION + 2;
  static constexpr uint32_t TRANSACTION_deactivateDataCallResponse = FIRST_CALL_TRANSACTION + 3;
  static constexpr uint32_t TRANSACTION_getDataCallListResponse = FIRST_CALL_TRANSACTION + 4;
  static constexpr uint32_t TRANSACTION_getSlicingConfigResponse = FIRST_CALL_TRANSACTION + 5;
  static constexpr uint32_t TRANSACTION_releasePduSessionIdResponse = FIRST_CALL_TRANSACTION + 6;
  static constexpr uint32_t TRANSACTION_setDataAllowedResponse = FIRST_CALL_TRANSACTION + 7;
  static constexpr uint32_t TRANSACTION_setDataProfileResponse = FIRST_CALL_TRANSACTION + 8;
  static constexpr uint32_t TRANSACTION_setDataThrottlingResponse = FIRST_CALL_TRANSACTION + 9;
  static constexpr uint32_t TRANSACTION_setInitialAttachApnResponse = FIRST_CALL_TRANSACTION + 10;
  static constexpr uint32_t TRANSACTION_setupDataCallResponse = FIRST_CALL_TRANSACTION + 11;
  static constexpr uint32_t TRANSACTION_startHandoverResponse = FIRST_CALL_TRANSACTION + 12;
  static constexpr uint32_t TRANSACTION_startKeepaliveResponse = FIRST_CALL_TRANSACTION + 13;
  static constexpr uint32_t TRANSACTION_stopKeepaliveResponse = FIRST_CALL_TRANSACTION + 14;
  static constexpr uint32_t TRANSACTION_setUserDataEnabledResponse = FIRST_CALL_TRANSACTION + 15;
  static constexpr uint32_t TRANSACTION_setUserDataRoamingEnabledResponse = FIRST_CALL_TRANSACTION + 16;
  static constexpr uint32_t TRANSACTION_notifyImsDataNetworkResponse = FIRST_CALL_TRANSACTION + 17;
  static constexpr uint32_t TRANSACTION_dataCallListUpdated = FIRST_CALL_TRANSACTION + 18;

  static std::shared_ptr<IRadioDataResponse> fromBinder(const ::ndk::SpAIBinder& binder);
  static binder_status_t writeToParcel(AParcel* parcel, const std::shared_ptr<IRadioDataResponse>& instance);
  static binder_status_t readFromParcel(const AParcel* parcel, std::shared_ptr<IRadioDataResponse>* instance);
  virtual ::ndk::ScopedAStatus acknowledgeRequest(int32_t in_serial) = 0;
  virtual ::ndk::ScopedAStatus allocatePduSessionIdResponse(const ::aidl::android::hardware::radio::RadioResponseInfo& in_info, int32_t in_id) = 0;
  virtual ::ndk::ScopedAStatus cancelHandoverResponse(const ::aidl::android::hardware::radio::RadioResponseInfo& in_info) = 0;
  virtual ::ndk::ScopedAStatus deactivateDataCallResponse(const ::aidl::android::hardware::radio::RadioResponseInfo& in_info) = 0;
  virtual ::ndk::ScopedAStatus getDataCallListResponse(const ::aidl::android::hardware::radio::RadioResponseInfo& in_info, const std::vector<::aidl::android::hardware::radio::data::SetupDataCallResult>& in_dcResponse) = 0;
  virtual ::ndk::ScopedAStatus getSlicingConfigResponse(const ::aidl::android::hardware::radio::RadioResponseInfo& in_info, const ::aidl::android::hardware::radio::data::SlicingConfig& in_slicingConfig) = 0;
  virtual ::ndk::ScopedAStatus releasePduSessionIdResponse(const ::aidl::android::hardware::radio::RadioResponseInfo& in_info) = 0;
  virtual ::ndk::ScopedAStatus setDataAllowedResponse(const ::aidl::android::hardware::radio::RadioResponseInfo& in_info) = 0;
  virtual ::ndk::ScopedAStatus setDataProfileResponse(const ::aidl::android::hardware::radio::RadioResponseInfo& in_info) = 0;
  virtual ::ndk::ScopedAStatus setDataThrottlingResponse(const ::aidl::android::hardware::radio::RadioResponseInfo& in_info) = 0;
  virtual ::ndk::ScopedAStatus setInitialAttachApnResponse(const ::aidl::android::hardware::radio::RadioResponseInfo& in_info) = 0;
  virtual ::ndk::ScopedAStatus setupDataCallResponse(const ::aidl::android::hardware::radio::RadioResponseInfo& in_info, const ::aidl::android::hardware::radio::data::SetupDataCallResult& in_dcResponse) = 0;
  virtual ::ndk::ScopedAStatus startHandoverResponse(const ::aidl::android::hardware::radio::RadioResponseInfo& in_info) = 0;
  virtual ::ndk::ScopedAStatus startKeepaliveResponse(const ::aidl::android::hardware::radio::RadioResponseInfo& in_info, const ::aidl::android::hardware::radio::data::KeepaliveStatus& in_status) = 0;
  virtual ::ndk::ScopedAStatus stopKeepaliveResponse(const ::aidl::android::hardware::radio::RadioResponseInfo& in_info) = 0;
  virtual ::ndk::ScopedAStatus setUserDataEnabledResponse(const ::aidl::android::hardware::radio::RadioResponseInfo& in_info) = 0;
  virtual ::ndk::ScopedAStatus setUserDataRoamingEnabledResponse(const ::aidl::android::hardware::radio::RadioResponseInfo& in_info) = 0;
  virtual ::ndk::ScopedAStatus notifyImsDataNetworkResponse(const ::aidl::android::hardware::radio::RadioResponseInfo& in_info) = 0;
  virtual ::ndk::ScopedAStatus dataCallListUpdated(::aidl::android::hardware::radio::RadioIndicationType in_type, const std::vector<::aidl::android::hardware::radio::data::SetupDataCallResult>& in_dcList) = 0;
  virtual ::ndk::ScopedAStatus getInterfaceVersion(int32_t* _aidl_return) = 0;
  virtual ::ndk::ScopedAStatus getInterfaceHash(std::string* _aidl_return) = 0;
};
class IRadioDataResponseDefault : public IRadioDataResponse {
public:
  ::ndk::ScopedAStatus acknowledgeRequest(int32_t in_serial) override;
  ::ndk::ScopedAStatus allocatePduSessionIdResponse(const ::aidl::android::hardware::radio::RadioResponseInfo& in_info, int32_t in_id) override;
  ::ndk::ScopedAStatus cancelHandoverResponse(const ::aidl::android::hardware::radio::RadioResponseInfo& in_info) override;
  ::ndk::ScopedAStatus deactivateDataCallResponse(const ::aidl::android::hardware::radio::RadioResponseInfo& in_info) override;
  ::ndk::ScopedAStatus getDataCallListResponse(const ::aidl::android::hardware::radio::RadioResponseInfo& in_info, const std::vector<::aidl::android::hardware::radio::data::SetupDataCallResult>& in_dcResponse) override;
  ::ndk::ScopedAStatus getSlicingConfigResponse(const ::aidl::android::hardware::radio::RadioResponseInfo& in_info, const ::aidl::android::hardware::radio::data::SlicingConfig& in_slicingConfig) override;
  ::ndk::ScopedAStatus releasePduSessionIdResponse(const ::aidl::android::hardware::radio::RadioResponseInfo& in_info) override;
  ::ndk::ScopedAStatus setDataAllowedResponse(const ::aidl::android::hardware::radio::RadioResponseInfo& in_info) override;
  ::ndk::ScopedAStatus setDataProfileResponse(const ::aidl::android::hardware::radio::RadioResponseInfo& in_info) override;
  ::ndk::ScopedAStatus setDataThrottlingResponse(const ::aidl::android::hardware::radio::RadioResponseInfo& in_info) override;
  ::ndk::ScopedAStatus setInitialAttachApnResponse(const ::aidl::android::hardware::radio::RadioResponseInfo& in_info) override;
  ::ndk::ScopedAStatus setupDataCallResponse(const ::aidl::android::hardware::radio::RadioResponseInfo& in_info, const ::aidl::android::hardware::radio::data::SetupDataCallResult& in_dcResponse) override;
  ::ndk::ScopedAStatus startHandoverResponse(const ::aidl::android::hardware::radio::RadioResponseInfo& in_info) override;
  ::ndk::ScopedAStatus startKeepaliveResponse(const ::aidl::android::hardware::radio::RadioResponseInfo& in_info, const ::aidl::android::hardware::radio::data::KeepaliveStatus& in_status) override;
  ::ndk::ScopedAStatus stopKeepaliveResponse(const ::aidl::android::hardware::radio::RadioResponseInfo& in_info) override;
  ::ndk::ScopedAStatus setUserDataEnabledResponse(const ::aidl::android::hardware::radio::RadioResponseInfo& in_info) override;
  ::ndk::ScopedAStatus setUserDataRoamingEnabledResponse(const ::aidl::android::hardware::radio::RadioResponseInfo& in_info) override;
  ::ndk::ScopedAStatus notifyImsDataNetworkResponse(const ::aidl::android::hardware::radio::RadioResponseInfo& in_info) override;
  ::ndk::ScopedAStatus dataCallListUpdated(::aidl::android::hardware::radio::RadioIndicationType in_type, const std::vector<::aidl::android::hardware::radio::data::SetupDataCallResult>& in_dcList) override;
  ::ndk::ScopedAStatus getInterfaceVersion(int32_t* _aidl_return) override;
  ::ndk::ScopedAStatus getInterfaceHash(std::string* _aidl_return) override;
  ::ndk::SpAIBinder asBinder() override;
  bool isRemote() override;
};
}  // namespace data
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
