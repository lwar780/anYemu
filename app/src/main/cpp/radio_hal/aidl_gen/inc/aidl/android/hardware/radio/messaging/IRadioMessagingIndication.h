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
#include <aidl/android/hardware/radio/messaging/CdmaSmsMessage.h>
#include <aidl/android/hardware/radio/network/NetworkSecurityEvent.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::radio::messaging {
class CdmaSmsMessage;
}  // namespace aidl::android::hardware::radio::messaging
namespace aidl::android::hardware::radio::network {
class NetworkSecurityEvent;
}  // namespace aidl::android::hardware::radio::network
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace messaging {
class IRadioMessagingIndicationDelegator;

class IRadioMessagingIndication : public ::ndk::ICInterface {
public:
  typedef IRadioMessagingIndicationDelegator DefaultDelegator;
  static const char* descriptor;
  IRadioMessagingIndication();
  virtual ~IRadioMessagingIndication();

  static inline const int32_t version = 5;
  static inline const std::string hash = "4305c82b7f2dad0f9664f0be75e4b3e3a3b19475";
  static constexpr uint32_t TRANSACTION_cdmaNewSms = FIRST_CALL_TRANSACTION + 0;
  static constexpr uint32_t TRANSACTION_cdmaRuimSmsStorageFull = FIRST_CALL_TRANSACTION + 1;
  static constexpr uint32_t TRANSACTION_newBroadcastSms = FIRST_CALL_TRANSACTION + 2;
  static constexpr uint32_t TRANSACTION_newSms = FIRST_CALL_TRANSACTION + 3;
  static constexpr uint32_t TRANSACTION_newSmsOnSim = FIRST_CALL_TRANSACTION + 4;
  static constexpr uint32_t TRANSACTION_newSmsStatusReport = FIRST_CALL_TRANSACTION + 5;
  static constexpr uint32_t TRANSACTION_simSmsStorageFull = FIRST_CALL_TRANSACTION + 6;
  static constexpr uint32_t TRANSACTION_newSecureSms = FIRST_CALL_TRANSACTION + 7;

  static std::shared_ptr<IRadioMessagingIndication> fromBinder(const ::ndk::SpAIBinder& binder);
  static binder_status_t writeToParcel(AParcel* parcel, const std::shared_ptr<IRadioMessagingIndication>& instance);
  static binder_status_t readFromParcel(const AParcel* parcel, std::shared_ptr<IRadioMessagingIndication>* instance);
  virtual ::ndk::ScopedAStatus cdmaNewSms(::aidl::android::hardware::radio::RadioIndicationType in_type, const ::aidl::android::hardware::radio::messaging::CdmaSmsMessage& in_msg) __attribute__((deprecated("Legacy CDMA is unsupported."))) = 0;
  virtual ::ndk::ScopedAStatus cdmaRuimSmsStorageFull(::aidl::android::hardware::radio::RadioIndicationType in_type) __attribute__((deprecated("Legacy CDMA is unsupported."))) = 0;
  virtual ::ndk::ScopedAStatus newBroadcastSms(::aidl::android::hardware::radio::RadioIndicationType in_type, const std::vector<uint8_t>& in_data) = 0;
  virtual ::ndk::ScopedAStatus newSms(::aidl::android::hardware::radio::RadioIndicationType in_type, const std::vector<uint8_t>& in_pdu) = 0;
  virtual ::ndk::ScopedAStatus newSmsOnSim(::aidl::android::hardware::radio::RadioIndicationType in_type, int32_t in_recordNumber) = 0;
  virtual ::ndk::ScopedAStatus newSmsStatusReport(::aidl::android::hardware::radio::RadioIndicationType in_type, const std::vector<uint8_t>& in_pdu) = 0;
  virtual ::ndk::ScopedAStatus simSmsStorageFull(::aidl::android::hardware::radio::RadioIndicationType in_type) = 0;
  virtual ::ndk::ScopedAStatus newSecureSms(::aidl::android::hardware::radio::RadioIndicationType in_type, const std::vector<uint8_t>& in_pdu, const ::aidl::android::hardware::radio::network::NetworkSecurityEvent& in_event) = 0;
  virtual ::ndk::ScopedAStatus getInterfaceVersion(int32_t* _aidl_return) = 0;
  virtual ::ndk::ScopedAStatus getInterfaceHash(std::string* _aidl_return) = 0;
};
class IRadioMessagingIndicationDefault : public IRadioMessagingIndication {
public:
  ::ndk::ScopedAStatus cdmaNewSms(::aidl::android::hardware::radio::RadioIndicationType in_type, const ::aidl::android::hardware::radio::messaging::CdmaSmsMessage& in_msg) override __attribute__((deprecated("Legacy CDMA is unsupported.")));
  ::ndk::ScopedAStatus cdmaRuimSmsStorageFull(::aidl::android::hardware::radio::RadioIndicationType in_type) override __attribute__((deprecated("Legacy CDMA is unsupported.")));
  ::ndk::ScopedAStatus newBroadcastSms(::aidl::android::hardware::radio::RadioIndicationType in_type, const std::vector<uint8_t>& in_data) override;
  ::ndk::ScopedAStatus newSms(::aidl::android::hardware::radio::RadioIndicationType in_type, const std::vector<uint8_t>& in_pdu) override;
  ::ndk::ScopedAStatus newSmsOnSim(::aidl::android::hardware::radio::RadioIndicationType in_type, int32_t in_recordNumber) override;
  ::ndk::ScopedAStatus newSmsStatusReport(::aidl::android::hardware::radio::RadioIndicationType in_type, const std::vector<uint8_t>& in_pdu) override;
  ::ndk::ScopedAStatus simSmsStorageFull(::aidl::android::hardware::radio::RadioIndicationType in_type) override;
  ::ndk::ScopedAStatus newSecureSms(::aidl::android::hardware::radio::RadioIndicationType in_type, const std::vector<uint8_t>& in_pdu, const ::aidl::android::hardware::radio::network::NetworkSecurityEvent& in_event) override;
  ::ndk::ScopedAStatus getInterfaceVersion(int32_t* _aidl_return) override;
  ::ndk::ScopedAStatus getInterfaceHash(std::string* _aidl_return) override;
  ::ndk::SpAIBinder asBinder() override;
  bool isRemote() override;
};
}  // namespace messaging
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
