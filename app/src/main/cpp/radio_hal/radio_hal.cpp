#include "radio_hal.h"

#include <cstdio>

#include <android/log.h>

#include <aidl/android/hardware/radio/RadioAccessFamily.h>
#include <aidl/android/hardware/radio/RadioConst.h>

#define LOG_TAG "vine_radio"
#define ALOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define ALOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

namespace vine::radio {
namespace {

namespace hal = ::aidl::android::hardware::radio;
using hal::RadioError;
using hal::RadioIndicationType;
using ::ndk::ScopedAStatus;

constexpr int32_t kUnavailable = hal::RadioConst::VALUE_UNAVAILABLE;
constexpr int32_t kRadioAccessFamily = static_cast<int32_t>(hal::RadioAccessFamily::GSM) |
                                       static_cast<int32_t>(hal::RadioAccessFamily::UMTS) |
                                       static_cast<int32_t>(hal::RadioAccessFamily::LTE);
constexpr char kModemUuid[] = "vine0";
constexpr char kUsimAid[] = "A0000000871002FFFFFFFF8900000000";

std::string read_file(const std::string& path) {
    std::string out;
    if (FILE* f = fopen(path.c_str(), "re")) {
        char buf[4096];
        size_t n;
        while (out.size() < 65536 && (n = fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
        fclose(f);
    }
    return out;
}

int32_t card_state(SimState s) {
    switch (s) {
        case SimState::Absent: return hal::sim::CardStatus::STATE_ABSENT;
        case SimState::Error: return hal::sim::CardStatus::STATE_ERROR;
        case SimState::Restricted: return hal::sim::CardStatus::STATE_RESTRICTED;
        case SimState::Ready:
        case SimState::NotReady: break;
    }
    return hal::sim::CardStatus::STATE_PRESENT;
}

std::string iccid_of(const Snapshot& s) {
    return s.host.sim == SimState::Ready ? derive_iccid(s.imei, s.host.sim_numeric) : "";
}

// Answers an accepted request that has nothing to do here.
#define ACCEPT(method, ...)                                             \
    ScopedAStatus method(int32_t serial __VA_OPT__(, ) __VA_ARGS__) override { \
        if (auto r = response()) r->method##Response(reply(serial));    \
        return ScopedAStatus::ok();                                     \
    }

#define ANSWER(method, ...)                                                \
    ScopedAStatus method(int32_t serial) override {                        \
        if (auto r = response()) r->method##Response(reply(serial), __VA_ARGS__); \
        return ScopedAStatus::ok();                                        \
    }

class Config final : public RadioConfigStub {
  public:
    explicit Config(std::shared_ptr<Radio> radio) : mRadio(std::move(radio)) {}

    ANSWER(getHalDeviceCapabilities, /*modemReducedFeatureSet1*/ true)
    ANSWER(getNumOfLiveModems, 1)
    ANSWER(getSimultaneousCallingSupport, {})
    ACCEPT(setSimSlotsMapping, const std::vector<hal::config::SlotPortMapping>&)
    ACCEPT(setPreferredDataModem, int8_t)

    ScopedAStatus setNumOfLiveModems(int32_t serial, int8_t count) override {
        if (auto r = response())
            r->setNumOfLiveModemsResponse(
                    reply(serial, count == 1 ? RadioError::NONE : RadioError::INVALID_ARGUMENTS));
        return ScopedAStatus::ok();
    }

    ScopedAStatus getPhoneCapability(int32_t serial) override {
        hal::config::PhoneCapability cap;
        cap.maxActiveData = 1;
        cap.maxActiveInternetData = 1;
        cap.isInternetLingeringSupported = false;
        cap.logicalModemIds = {0};
        cap.maxActiveVoice = 1;
        if (auto r = response()) r->getPhoneCapabilityResponse(reply(serial), cap);
        return ScopedAStatus::ok();
    }

    ScopedAStatus getSimSlotsStatus(int32_t serial) override {
        if (auto r = response()) r->getSimSlotsStatusResponse(reply(serial), {slot()});
        return ScopedAStatus::ok();
    }

    void notify_slots() {
        if (auto i = indication())
            i->simSlotsStatusChanged(RadioIndicationType::UNSOLICITED, {slot()});
    }

  private:
    hal::config::SimSlotStatus slot() const {
        const Snapshot s = mRadio->snapshot();
        hal::config::SimPortInfo port;
        port.iccId = iccid_of(s);
        port.logicalSlotId = 0;
        port.portActive = true;
        hal::config::SimSlotStatus status;
        status.cardState = card_state(s.host.sim);
        status.portInfo = {port};
        return status;
    }

    const std::shared_ptr<Radio> mRadio;
};

// The guest reaches the network through the host's Wi-Fi/VPN path, never
// through this HAL: setupDataCall stays unsupported and the PS domain is never
// registered, so the framework does not try.
class Data final : public RadioDataStub {
  public:
    ANSWER(getDataCallList, {})
    ACCEPT(setDataAllowed, bool)
    ACCEPT(setDataProfile, const std::vector<hal::data::DataProfileInfo>&)
    ACCEPT(setInitialAttachApn, const std::optional<hal::data::DataProfileInfo>&)
    ACCEPT(setUserDataEnabled, bool)
    ACCEPT(setUserDataRoamingEnabled, bool)
};

class Messaging final : public RadioMessagingStub {
  public:
    ACCEPT(reportSmsMemoryStatus, bool)
};

class Modem final : public RadioModemStub {
  public:
    explicit Modem(std::shared_ptr<Radio> radio) : mRadio(std::move(radio)) {}

    ANSWER(getBasebandVersion, "vine-radio-1")
    ANSWER(getModemStackStatus, true)
    ANSWER(getHardwareConfig, {})
    ANSWER(getRadioCapability, capability())
    ACCEPT(sendDeviceState, hal::modem::DeviceStateType, bool)

    ScopedAStatus getImei(int32_t serial) override {
        mRadio->refresh();
        const std::string imei = mRadio->snapshot().imei;
        if (auto r = response()) {
            if (imei.empty())
                r->getImeiResponse(reply(serial, RadioError::NO_SUCH_ELEMENT), std::nullopt);
            else
                r->getImeiResponse(reply(serial), info(imei));
        }
        return ScopedAStatus::ok();
    }

    // A GSM/UMTS/LTE device has no ESN or MEID.
    ScopedAStatus getDeviceIdentity(int32_t serial) override {
        mRadio->refresh();
        const std::string imei = mRadio->snapshot().imei;
        if (auto r = response())
            r->getDeviceIdentityResponse(
                    reply(serial, imei.empty() ? RadioError::NO_SUCH_ELEMENT : RadioError::NONE),
                    imei, imei.empty() ? "" : kSvn, "", "");
        return ScopedAStatus::ok();
    }

    ScopedAStatus enableModem(int32_t serial, bool on) override {
        if (auto r = response())
            r->enableModemResponse(
                    reply(serial, on ? RadioError::NONE : RadioError::REQUEST_NOT_SUPPORTED));
        return ScopedAStatus::ok();
    }

    ScopedAStatus setRadioCapability(int32_t serial, const hal::modem::RadioCapability&) override {
        if (auto r = response()) r->setRadioCapabilityResponse(reply(serial), capability());
        return ScopedAStatus::ok();
    }

    ScopedAStatus setRadioPower(int32_t serial, bool on, bool, bool) override {
        const bool changed = mRadio->powered.exchange(on) != on;
        if (auto r = response()) r->setRadioPowerResponse(reply(serial));
        if (changed) notify_power();
        return ScopedAStatus::ok();
    }

    ScopedAStatus requestShutdown(int32_t serial) override {
        const bool changed = mRadio->powered.exchange(false);
        if (auto r = response()) r->requestShutdownResponse(reply(serial));
        if (changed) notify_power();
        return ScopedAStatus::ok();
    }

    void notify_imei(const std::string& imei) {
        if (auto i = indication())
            i->onImeiMappingChanged(RadioIndicationType::UNSOLICITED, info(imei));
    }

  protected:
    // Off until the framework asks for power, as after a modem boot;
    // ServiceStateTracker powers it on unless airplane mode is set.
    void onConnected() override {
        mRadio->powered = false;
        if (auto i = indication()) i->rilConnected(RadioIndicationType::UNSOLICITED);
        notify_power();
    }

  private:
    static constexpr char kSvn[] = "00";

    static hal::modem::ImeiInfo info(const std::string& imei) {
        hal::modem::ImeiInfo out;
        out.type = hal::modem::ImeiInfo::ImeiType::PRIMARY;
        out.imei = imei;
        out.svn = kSvn;
        return out;
    }

    static hal::modem::RadioCapability capability() {
        hal::modem::RadioCapability rc;
        rc.session = 0;
        rc.phase = hal::modem::RadioCapability::PHASE_CONFIGURED;
        rc.raf = kRadioAccessFamily;
        rc.logicalModemUuid = kModemUuid;
        rc.status = hal::modem::RadioCapability::STATUS_NONE;
        return rc;
    }

    void notify_power() {
        if (auto i = indication())
            i->radioStateChanged(RadioIndicationType::UNSOLICITED,
                                 mRadio->powered ? hal::modem::RadioState::ON
                                                 : hal::modem::RadioState::OFF);
    }

    const std::shared_ptr<Radio> mRadio;
};

class Network final : public RadioNetworkStub {
  public:
    explicit Network(std::shared_ptr<Radio> radio) : mRadio(std::move(radio)) {}

    ANSWER(getAllowedNetworkTypesBitmap, mAllowedTypes)
    ANSWER(getNetworkSelectionMode, /*manual*/ false)
    ANSWER(getSignalStrength, unknown_signal())
    ANSWER(getUsageSetting, hal::network::UsageSetting::VOICE_CENTRIC)
    ANSWER(getSystemSelectionChannels, {})
    ACCEPT(setNetworkSelectionModeAutomatic)
    ACCEPT(setIndicationFilter, int32_t)
    ACCEPT(setLocationUpdates, bool)
    ACCEPT(setCellInfoListRate, int32_t)
    ACCEPT(setSuppServiceNotifications, bool)
    ACCEPT(setSignalStrengthReportingCriteria,
           const std::vector<hal::network::SignalThresholdInfo>&)

    ScopedAStatus setAllowedNetworkTypesBitmap(int32_t serial, int32_t types) override {
        mAllowedTypes = types;
        if (auto r = response()) r->setAllowedNetworkTypesBitmapResponse(reply(serial));
        return ScopedAStatus::ok();
    }

    // Voice only. Without a registered CS domain TelephonyConnectionService
    // fails the call as OUT_OF_SERVICE before dial() reaches the HAL.
    ScopedAStatus getVoiceRegistrationState(int32_t serial) override {
        const HostTelephony h = mRadio->snapshot().host;
        hal::network::RegStateResult reg;
        if (mRadio->powered && h.registered()) {
            reg.regState = h.roaming ? hal::network::RegState::REG_ROAMING
                                     : hal::network::RegState::REG_HOME;
            reg.rat = hal::RadioTechnology::LTE;
            reg.registeredPlmn = h.network_numeric;
            // The host does not share its cell, so only the operator is real.
            hal::network::CellIdentityLte cell;
            cell.mcc = h.network_numeric.substr(0, 3);
            cell.mnc = h.network_numeric.substr(3);
            cell.ci = cell.pci = cell.tac = cell.earfcn = cell.bandwidth = kUnavailable;
            cell.operatorNames.alphaLong = h.network_name;
            cell.operatorNames.alphaShort = h.network_name;
            cell.operatorNames.operatorNumeric = h.network_numeric;
            cell.operatorNames.status = hal::network::OperatorInfo::STATUS_CURRENT;
            reg.cellIdentity = cell;
        }
        if (auto r = response()) r->getVoiceRegistrationStateResponse(reply(serial), reg);
        return ScopedAStatus::ok();
    }

    ANSWER(getDataRegistrationState, hal::network::RegStateResult())

    ScopedAStatus getVoiceRadioTechnology(int32_t serial) override {
        const bool on = mRadio->powered && mRadio->snapshot().host.registered();
        if (auto r = response())
            r->getVoiceRadioTechnologyResponse(
                    reply(serial), on ? hal::RadioTechnology::LTE : hal::RadioTechnology::UNKNOWN);
        return ScopedAStatus::ok();
    }

    ScopedAStatus getOperator(int32_t serial) override {
        HostTelephony h = mRadio->snapshot().host;
        if (!mRadio->powered || !h.registered()) h = {};
        if (auto r = response())
            r->getOperatorResponse(reply(serial), h.network_name, h.network_name,
                                   h.network_numeric);
        return ScopedAStatus::ok();
    }

    void notify_network() {
        if (auto i = indication()) i->networkStateChanged(RadioIndicationType::UNSOLICITED);
    }

  private:
    static hal::network::SignalStrength unknown_signal() {
        constexpr int32_t u = kUnavailable;
        hal::network::SignalStrength s;
        s.gsm = {u, u, u};
        s.cdma = {u, u};
        s.evdo = {u, u, u};
        s.lte = {u, u, u, u, u, u, u};
        s.tdscdma = {u, u, u};
        s.wcdma = {u, u, u, u};
        s.nr = {u, u, u, u, u, u, u, {}, u};
        return s;
    }

    const std::shared_ptr<Radio> mRadio;
    std::atomic<int32_t> mAllowedTypes{kRadioAccessFamily};
};

class Sim final : public RadioSimStub {
  public:
    explicit Sim(std::shared_ptr<Radio> radio) : mRadio(std::move(radio)) {}

    ANSWER(areUiccApplicationsEnabled, mRadio->uicc_apps_enabled.load())
    ACCEPT(setUiccSubscription, const hal::sim::SelectUiccSub&)
    ACCEPT(reportStkServiceIsRunning)

    ScopedAStatus getIccCardStatus(int32_t serial) override {
        const Snapshot s = mRadio->snapshot();
        hal::sim::CardStatus card;
        card.cardState = card_state(s.host.sim);
        card.universalPinState = hal::sim::PinState::DISABLED;
        card.gsmUmtsSubscriptionAppIndex = -1;
        card.cdmaSubscriptionAppIndex = -1;
        card.imsSubscriptionAppIndex = -1;
        card.iccid = iccid_of(s);
        card.slotMap.physicalSlotId = 0;
        card.slotMap.portId = 0;
        if (card.cardState == hal::sim::CardStatus::STATE_PRESENT) {
            const bool ready = s.host.sim == SimState::Ready;
            hal::sim::AppStatus app;
            app.appType = hal::sim::AppStatus::APP_TYPE_USIM;
            app.appState = hal::sim::AppStatus::APP_STATE_DETECTED;
            if (ready) app.appState = hal::sim::AppStatus::APP_STATE_READY;
            app.persoSubstate =
                    ready ? hal::sim::PersoSubstate::READY : hal::sim::PersoSubstate::UNKNOWN;
            app.aidPtr = kUsimAid;
            app.pin1 = hal::sim::PinState::DISABLED;
            app.pin2 = hal::sim::PinState::DISABLED;
            card.applications = {app};
            card.gsmUmtsSubscriptionAppIndex = 0;
        }
        if (auto r = response()) r->getIccCardStatusResponse(reply(serial), card);
        return ScopedAStatus::ok();
    }

    ScopedAStatus getImsiForApp(int32_t serial, const std::string&) override {
        const Snapshot s = mRadio->snapshot();
        const bool ready = s.host.sim == SimState::Ready;
        if (auto r = response())
            r->getImsiForAppResponse(reply(serial, ready ? RadioError::NONE : RadioError::SIM_ABSENT),
                                     ready ? derive_imsi(s.imei, s.host.sim_numeric) : "");
        return ScopedAStatus::ok();
    }

    ScopedAStatus iccIoForApp(int32_t serial, const hal::sim::IccIo& io) override {
        const Snapshot s = mRadio->snapshot();
        const SimIo out = sim_io(io.command, io.fileId, io.p1, io.p2, io.p3, s.imei, s.host);
        hal::sim::IccIoResult result;
        result.sw1 = out.sw1;
        result.sw2 = out.sw2;
        result.simResponse = out.response;
        if (auto r = response()) r->iccIoForAppResponse(reply(serial), result);
        return ScopedAStatus::ok();
    }

    // No applets. UiccCarrierPrivilegeRules takes this as "no ARA-M", finds no
    // PKCS#15 files either and finishes, which the LOADED state waits for.
    ScopedAStatus iccOpenLogicalChannel(int32_t serial, const std::string&, int32_t) override {
        if (auto r = response())
            r->iccOpenLogicalChannelResponse(reply(serial, RadioError::NO_SUCH_ELEMENT), 0, {});
        return ScopedAStatus::ok();
    }

    ScopedAStatus getFacilityLockForApp(int32_t serial, const std::string&, const std::string&,
                                        int32_t, const std::string&) override {
        if (auto r = response()) r->getFacilityLockForAppResponse(reply(serial), 0);
        return ScopedAStatus::ok();
    }

    ScopedAStatus getAllowedCarriers(int32_t serial) override {
        hal::sim::CarrierRestrictions none;
        none.status = hal::sim::CarrierRestrictions::CarrierRestrictionStatus::NOT_RESTRICTED;
        if (auto r = response())
            r->getAllowedCarriersResponse(reply(serial), none,
                                          hal::sim::SimLockMultiSimPolicy::NO_MULTISIM_POLICY);
        return ScopedAStatus::ok();
    }

    ScopedAStatus enableUiccApplications(int32_t serial, bool enable) override {
        const bool changed = mRadio->uicc_apps_enabled.exchange(enable) != enable;
        if (auto r = response()) r->enableUiccApplicationsResponse(reply(serial));
        if (changed) {
            if (auto i = indication())
                i->uiccApplicationsEnablementChanged(RadioIndicationType::UNSOLICITED, enable);
        }
        return ScopedAStatus::ok();
    }

    void notify_sim() {
        if (auto i = indication()) i->simStatusChanged(RadioIndicationType::UNSOLICITED);
    }

  private:
    const std::shared_ptr<Radio> mRadio;
};

// There is never a call. A dial is handed to the host and is over:
// GsmCdmaCallTracker polls getCurrentCalls after every dial, finds its pending
// call missing, and disconnects it with the cause from getLastCallFailCause.
class Voice final : public RadioVoiceStub {
  public:
    explicit Voice(std::shared_ptr<Radio> radio) : mRadio(std::move(radio)) {}

    // Must succeed: on an error the framework polls again every 250 ms.
    ANSWER(getCurrentCalls, {})
    ANSWER(getMute, false)
    ACCEPT(setMute, bool)
    ACCEPT(exitEmergencyCallbackMode)
    ACCEPT(hangupForegroundResumeBackground)
    ACCEPT(hangupWaitingOrBackground)
    ACCEPT(rejectCall)
    ACCEPT(stopDtmf)

    ScopedAStatus hangup(int32_t serial, int32_t) override {
        if (auto r = response()) r->hangupConnectionResponse(reply(serial));
        return ScopedAStatus::ok();
    }

    ScopedAStatus dial(int32_t serial, const hal::voice::Dial& info) override {
        const RadioError e = hand_off(info.address);
        if (auto r = response()) r->dialResponse(reply(serial, e));
        return ScopedAStatus::ok();
    }

    // The host only opens its dialer, so this does not place the call either.
    ScopedAStatus emergencyDial(int32_t serial, const hal::voice::Dial& info, int32_t,
                                const std::vector<std::string>&, hal::voice::EmergencyCallRouting,
                                bool, bool) override {
        const RadioError e = hand_off(info.address);
        if (auto r = response()) r->emergencyDialResponse(reply(serial, e));
        return ScopedAStatus::ok();
    }

    ScopedAStatus getLastCallFailCause(int32_t serial) override {
        hal::voice::LastCallFailCauseInfo info;
        info.causeCode = mHandedOff ? hal::voice::LastCallFailCause::NORMAL
                                    : hal::voice::LastCallFailCause::ERROR_UNSPECIFIED;
        info.vendorCause = mHandedOff ? "handed off to host dialer" : "host dial request failed";
        if (auto r = response()) r->getLastCallFailCauseResponse(reply(serial), info);
        return ScopedAStatus::ok();
    }

  private:
    // CANCELLED on success: the guest call never proceeds.
    RadioError hand_off(const std::string& number) {
        std::string error;
        mHandedOff = write_dial_request(mRadio->state_dir(), number, &error);
        if (mHandedOff) {
            ALOGI("dial handed off to the host");
            return RadioError::CANCELLED;
        }
        ALOGE("dial.req: %s", error.c_str());
        return RadioError::INTERNAL_ERR;
    }

    const std::shared_ptr<Radio> mRadio;
    std::atomic<bool> mHandedOff{true};
};

}  // namespace

Snapshot Radio::refresh() {
    const auto host = parse_host_telephony(read_file(mStateDir + "/telephony.json"));
    const std::string imei = mReadImei();
    std::lock_guard<std::mutex> lock(mMutex);
    const Snapshot previous = mSnapshot;
    if (is_valid_imei(imei)) mSnapshot.imei = imei;
    if (host) mSnapshot.host = *host;  // else keep the last state
    // The IMEI seeds the ICCID, so there is no SIM before it is known.
    if (mSnapshot.imei.empty()) mSnapshot.host.sim = SimState::Absent;
    // A swapped SIM must be seen leaving: UiccCardApplication does not reread
    // the files of a card that stays READY.
    if (previous.host.sim == SimState::Ready && mSnapshot.host.sim == SimState::Ready &&
        previous.host.sim_numeric != mSnapshot.host.sim_numeric)
        mSnapshot.host.sim = SimState::Absent;
    return previous;
}

void Services::poll(Radio& radio) const {
    const Snapshot before = radio.refresh();
    const Snapshot now = radio.snapshot();
    if (before.imei != now.imei) std::static_pointer_cast<Modem>(modem)->notify_imei(now.imei);
    if (!before.host.same_sim(now.host)) {
        std::static_pointer_cast<Config>(config)->notify_slots();
        std::static_pointer_cast<Sim>(sim)->notify_sim();
    }
    if (!(before.host == now.host)) std::static_pointer_cast<Network>(network)->notify_network();
}

Services make_services(const std::shared_ptr<Radio>& radio) {
    Services s;
    s.config = ::ndk::SharedRefBase::make<Config>(radio);
    s.data = ::ndk::SharedRefBase::make<Data>();
    s.messaging = ::ndk::SharedRefBase::make<Messaging>();
    s.modem = ::ndk::SharedRefBase::make<Modem>(radio);
    s.network = ::ndk::SharedRefBase::make<Network>(radio);
    s.sim = ::ndk::SharedRefBase::make<Sim>(radio);
    s.voice = ::ndk::SharedRefBase::make<Voice>(radio);
    return s;
}

}  // namespace vine::radio
