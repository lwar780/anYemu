// Drives the HAL in one process, through real parcels in both directions, the
// way RIL.java does. Needs an arm64 Android userland but no root, no guest and
// no service registration:
//   ninja vine_radio_hal_test
//   adb push vine_radio_hal_test /data/local/tmp/ && adb shell /data/local/tmp/vine_radio_hal_test
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <optional>

#include <unistd.h>

#include <aidl/android/hardware/radio/modem/BnRadioModemIndication.h>
#include <aidl/android/hardware/radio/modem/BnRadioModemResponse.h>
#include <aidl/android/hardware/radio/modem/BpRadioModem.h>
#include <aidl/android/hardware/radio/modem/BpRadioModemIndication.h>
#include <aidl/android/hardware/radio/modem/BpRadioModemResponse.h>
#include <aidl/android/hardware/radio/network/BnRadioNetworkIndication.h>
#include <aidl/android/hardware/radio/network/BnRadioNetworkResponse.h>
#include <aidl/android/hardware/radio/network/BpRadioNetwork.h>
#include <aidl/android/hardware/radio/network/BpRadioNetworkIndication.h>
#include <aidl/android/hardware/radio/network/BpRadioNetworkResponse.h>
#include <aidl/android/hardware/radio/sim/BnRadioSimIndication.h>
#include <aidl/android/hardware/radio/sim/BnRadioSimResponse.h>
#include <aidl/android/hardware/radio/sim/BpRadioSim.h>
#include <aidl/android/hardware/radio/sim/BpRadioSimIndication.h>
#include <aidl/android/hardware/radio/sim/BpRadioSimResponse.h>
#include <aidl/android/hardware/radio/voice/BnRadioVoiceIndication.h>
#include <aidl/android/hardware/radio/voice/BnRadioVoiceResponse.h>
#include <aidl/android/hardware/radio/voice/BpRadioVoice.h>
#include <aidl/android/hardware/radio/voice/BpRadioVoiceIndication.h>
#include <aidl/android/hardware/radio/voice/BpRadioVoiceResponse.h>

#include "radio_hal.h"

using namespace vine::radio;
namespace hal = ::aidl::android::hardware::radio;
using hal::RadioError;
using hal::RadioIndicationType;
using hal::RadioResponseInfo;
using ::ndk::ScopedAStatus;

#define CHECK(cond)                                                    \
    do {                                                               \
        if (!(cond)) {                                                 \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #cond); \
            exit(1);                                                   \
        }                                                              \
    } while (0)

// Last answer per HAL.
struct Answer {
    int32_t serial = -1;
    RadioError error = RadioError::NONE;
    void set(const RadioResponseInfo& i) {
        serial = i.serial;
        error = i.error;
    }
    bool is(int32_t s, RadioError e = RadioError::NONE) const { return serial == s && error == e; }
};

// The generated Default classes claim version 0, which the Delegators refuse.
template <typename Base>
struct V5 : Base {
    ScopedAStatus getInterfaceVersion(int32_t* v) override {
        *v = Base::version;
        return ScopedAStatus::ok();
    }
};

struct ModemClient : V5<hal::modem::IRadioModemResponseDefault> {
    Answer last;
    std::optional<hal::modem::ImeiInfo> imei;
    std::string identity_imei, meid;
    ScopedAStatus getImeiResponse(const RadioResponseInfo& i,
                                  const std::optional<hal::modem::ImeiInfo>& v) override {
        last.set(i);
        imei = v;
        return ScopedAStatus::ok();
    }
    ScopedAStatus getDeviceIdentityResponse(const RadioResponseInfo& i, const std::string& a,
                                            const std::string&, const std::string&,
                                            const std::string& m) override {
        last.set(i);
        identity_imei = a;
        meid = m;
        return ScopedAStatus::ok();
    }
    ScopedAStatus setRadioPowerResponse(const RadioResponseInfo& i) override {
        last.set(i);
        return ScopedAStatus::ok();
    }
    ScopedAStatus nvReadItemResponse(const RadioResponseInfo& i, const std::string&) override {
        last.set(i);
        return ScopedAStatus::ok();
    }
};
struct ModemEvents : V5<hal::modem::IRadioModemIndicationDefault> {
    int connected = 0;
    std::optional<hal::modem::RadioState> state;
    std::string imei;
    ScopedAStatus rilConnected(RadioIndicationType) override {
        ++connected;
        return ScopedAStatus::ok();
    }
    ScopedAStatus radioStateChanged(RadioIndicationType, hal::modem::RadioState s) override {
        state = s;
        return ScopedAStatus::ok();
    }
    ScopedAStatus onImeiMappingChanged(RadioIndicationType,
                                       const hal::modem::ImeiInfo& i) override {
        imei = i.imei;
        return ScopedAStatus::ok();
    }
};
struct NetworkClient : V5<hal::network::IRadioNetworkResponseDefault> {
    Answer last;
    hal::network::RegStateResult reg;
    std::string numeric;
    int signal_lte = 0;
    ScopedAStatus getVoiceRegistrationStateResponse(const RadioResponseInfo& i,
                                                    const hal::network::RegStateResult& r) override {
        last.set(i);
        reg = r;
        return ScopedAStatus::ok();
    }
    ScopedAStatus getDataRegistrationStateResponse(const RadioResponseInfo& i,
                                                   const hal::network::RegStateResult& r) override {
        last.set(i);
        reg = r;
        return ScopedAStatus::ok();
    }
    ScopedAStatus getOperatorResponse(const RadioResponseInfo& i, const std::string&,
                                      const std::string&, const std::string& n) override {
        last.set(i);
        numeric = n;
        return ScopedAStatus::ok();
    }
    ScopedAStatus getSignalStrengthResponse(const RadioResponseInfo& i,
                                            const hal::network::SignalStrength& s) override {
        last.set(i);
        signal_lte = s.lte.rsrp;
        return ScopedAStatus::ok();
    }
};
struct NetworkEvents : V5<hal::network::IRadioNetworkIndicationDefault> {
    int changed = 0;
    ScopedAStatus networkStateChanged(RadioIndicationType) override {
        ++changed;
        return ScopedAStatus::ok();
    }
};
struct SimClient : V5<hal::sim::IRadioSimResponseDefault> {
    Answer last;
    hal::sim::CardStatus card;
    std::string imsi;
    hal::sim::IccIoResult io;
    ScopedAStatus getIccCardStatusResponse(const RadioResponseInfo& i,
                                           const hal::sim::CardStatus& c) override {
        last.set(i);
        card = c;
        return ScopedAStatus::ok();
    }
    ScopedAStatus getImsiForAppResponse(const RadioResponseInfo& i, const std::string& s) override {
        last.set(i);
        imsi = s;
        return ScopedAStatus::ok();
    }
    ScopedAStatus iccIoForAppResponse(const RadioResponseInfo& i,
                                      const hal::sim::IccIoResult& r) override {
        last.set(i);
        io = r;
        return ScopedAStatus::ok();
    }
    ScopedAStatus iccOpenLogicalChannelResponse(const RadioResponseInfo& i, int32_t,
                                                const std::vector<uint8_t>&) override {
        last.set(i);
        return ScopedAStatus::ok();
    }
};
struct SimEvents : V5<hal::sim::IRadioSimIndicationDefault> {
    int changed = 0;
    ScopedAStatus simStatusChanged(RadioIndicationType) override {
        ++changed;
        return ScopedAStatus::ok();
    }
};
struct VoiceClient : V5<hal::voice::IRadioVoiceResponseDefault> {
    Answer last;
    int calls = -1;
    hal::voice::LastCallFailCauseInfo cause;
    ScopedAStatus dialResponse(const RadioResponseInfo& i) override {
        last.set(i);
        return ScopedAStatus::ok();
    }
    ScopedAStatus emergencyDialResponse(const RadioResponseInfo& i) override {
        last.set(i);
        return ScopedAStatus::ok();
    }
    ScopedAStatus getCurrentCallsResponse(const RadioResponseInfo& i,
                                          const std::vector<hal::voice::Call>& c) override {
        last.set(i);
        calls = static_cast<int>(c.size());
        return ScopedAStatus::ok();
    }
    ScopedAStatus getLastCallFailCauseResponse(const RadioResponseInfo& i,
                                               const hal::voice::LastCallFailCauseInfo& c) override {
        last.set(i);
        cause = c;
        return ScopedAStatus::ok();
    }
    ScopedAStatus hangupConnectionResponse(const RadioResponseInfo& i) override {
        last.set(i);
        return ScopedAStatus::ok();
    }
    ScopedAStatus sendUssdResponse(const RadioResponseInfo& i) override {
        last.set(i);
        return ScopedAStatus::ok();
    }
};

// A proxy to a local object: BpX parcels every call, unlike fromBinder(),
// which returns the object itself.
template <typename Proxy, typename Object>
std::shared_ptr<Proxy> proxy(const std::shared_ptr<Object>& o) {
    return ::ndk::SharedRefBase::make<Proxy>(o->asBinder());
}
template <typename Delegator, typename Impl>
std::shared_ptr<Delegator> served(const std::shared_ptr<Impl>& impl) {
    return ::ndk::SharedRefBase::make<Delegator>(impl);
}

static void put(const std::string& path, const std::string& text) {
    std::ofstream(path) << text;
}
static std::string slurp(const std::string& path) {
    std::ifstream f(path);
    return {std::istreambuf_iterator<char>(f), {}};
}
static std::string telephony(const char* sim, const char* numeric) {
    return std::string(R"({"sim_state_name":")") + sim + R"(","network_operator_name":"Net",)" +
           R"("network_operator_numeric":")" + numeric + R"(","sim_operator_name":"Net",)" +
           R"("sim_operator_numeric":")" + numeric + R"(","is_network_roaming":false})";
}

int main() {
    char dir_template[] = "/data/local/tmp/vine_radio_test.XXXXXX";
    CHECK(mkdtemp(dir_template));
    const std::string dir = dir_template, state = dir + "/telephony.json", req = dir + "/dial.req";
    std::string imei;  // what persist.vine.imei would hold
    put(state, telephony("READY", "40410"));

    auto radio = std::make_shared<Radio>(dir, [&] { return imei; });
    const Services s = make_services(radio);

    auto mc = ::ndk::SharedRefBase::make<ModemClient>();
    auto me = ::ndk::SharedRefBase::make<ModemEvents>();
    auto nc = ::ndk::SharedRefBase::make<NetworkClient>();
    auto ne = ::ndk::SharedRefBase::make<NetworkEvents>();
    auto sc = ::ndk::SharedRefBase::make<SimClient>();
    auto se = ::ndk::SharedRefBase::make<SimEvents>();
    auto vc = ::ndk::SharedRefBase::make<VoiceClient>();
    auto modem = proxy<hal::modem::BpRadioModem>(s.modem);
    auto network = proxy<hal::network::BpRadioNetwork>(s.network);
    auto sim = proxy<hal::sim::BpRadioSim>(s.sim);
    auto voice = proxy<hal::voice::BpRadioVoice>(s.voice);

    // Requests before setResponseFunctions must not crash.
    CHECK(voice->getCurrentCalls(1).isOk());

    CHECK(network->setResponseFunctions(
                         proxy<hal::network::BpRadioNetworkResponse>(
                                 served<hal::network::IRadioNetworkResponseDelegator>(nc)),
                         proxy<hal::network::BpRadioNetworkIndication>(
                                 served<hal::network::IRadioNetworkIndicationDelegator>(ne)))
                  .isOk());
    CHECK(sim->setResponseFunctions(proxy<hal::sim::BpRadioSimResponse>(
                                            served<hal::sim::IRadioSimResponseDelegator>(sc)),
                                    proxy<hal::sim::BpRadioSimIndication>(
                                            served<hal::sim::IRadioSimIndicationDelegator>(se)))
                  .isOk());
    CHECK(voice->setResponseFunctions(
                       proxy<hal::voice::BpRadioVoiceResponse>(
                               served<hal::voice::IRadioVoiceResponseDelegator>(vc)),
                       proxy<hal::voice::BpRadioVoiceIndication>(
                               served<hal::voice::IRadioVoiceIndicationDelegator>(
                                       ::ndk::SharedRefBase::make<
                                               V5<hal::voice::IRadioVoiceIndicationDefault>>())))
                  .isOk());
    CHECK(modem->setResponseFunctions(
                       proxy<hal::modem::BpRadioModemResponse>(
                               served<hal::modem::IRadioModemResponseDelegator>(mc)),
                       proxy<hal::modem::BpRadioModemIndication>(
                               served<hal::modem::IRadioModemIndicationDelegator>(me)))
                  .isOk());
    CHECK(me->connected == 1 && me->state == hal::modem::RadioState::OFF);

    int32_t version = 0;
    CHECK(modem->getInterfaceVersion(&version).isOk() && version == 5);

    // Before the IMEI is published: no IMEI, and no SIM built on a bad seed.
    CHECK(modem->getImei(2).isOk() && mc->last.is(2, RadioError::NO_SUCH_ELEMENT) && !mc->imei);
    CHECK(sim->getIccCardStatus(3).isOk() && sc->last.is(3));
    CHECK(sc->card.cardState == hal::sim::CardStatus::STATE_ABSENT && sc->card.iccid.empty());

    imei = "353000348851166";
    s.poll(*radio);
    CHECK(me->imei == imei && se->changed == 1);
    CHECK(modem->getImei(4).isOk() && mc->last.is(4) && mc->imei->imei == imei);
    CHECK(mc->imei->type == hal::modem::ImeiInfo::ImeiType::PRIMARY);
    CHECK(modem->getDeviceIdentity(5).isOk() && mc->last.is(5));
    CHECK(mc->identity_imei == imei && mc->meid.empty());
    CHECK(modem->nvReadItem(6, hal::modem::NvItem::CDMA_MEID).isOk());
    CHECK(mc->last.is(6, RadioError::REQUEST_NOT_SUPPORTED));

    // SIM
    CHECK(sim->getIccCardStatus(7).isOk() && sc->last.is(7));
    CHECK(sc->card.cardState == hal::sim::CardStatus::STATE_PRESENT);
    CHECK(sc->card.applications.size() == 1 && sc->card.gsmUmtsSubscriptionAppIndex == 0);
    CHECK(sc->card.applications[0].appState == hal::sim::AppStatus::APP_STATE_READY);
    CHECK(sc->card.iccid == derive_iccid(imei, "40410"));
    CHECK(sim->getImsiForApp(8, "").isOk() && sc->last.is(8) && sc->imsi.substr(0, 5) == "40410");
    hal::sim::IccIo io;
    io.command = 0xC0;
    io.fileId = 0x2FE2;
    io.p3 = 15;
    CHECK(sim->iccIoForApp(9, io).isOk() && sc->last.is(9) && sc->io.sw1 == 0x90);
    CHECK(sc->io.simResponse.size() == 30);
    CHECK(sim->iccOpenLogicalChannel(10, "A00000015141434C00", 0).isOk());
    CHECK(sc->last.is(10, RadioError::NO_SUCH_ELEMENT));

    // Registration follows radio power.
    CHECK(network->getVoiceRegistrationState(11).isOk());
    CHECK(nc->reg.regState == hal::network::RegState::NOT_REG_MT_NOT_SEARCHING_OP);
    CHECK(modem->setRadioPower(12, true, false, false).isOk() && mc->last.is(12));
    CHECK(me->state == hal::modem::RadioState::ON);
    CHECK(network->getVoiceRegistrationState(13).isOk() && nc->last.is(13));
    CHECK(nc->reg.regState == hal::network::RegState::REG_HOME);
    CHECK(nc->reg.cellIdentity.get<hal::network::CellIdentity::Tag::lte>().mcc == "404");
    CHECK(network->getOperator(14).isOk() && nc->numeric == "40410");
    CHECK(network->getDataRegistrationState(15).isOk() && nc->last.is(15));
    CHECK(nc->reg.regState == hal::network::RegState::NOT_REG_MT_NOT_SEARCHING_OP);
    CHECK(network->getSignalStrength(16).isOk() && nc->signal_lte == 0x7FFFFFFF);

    // Dial: handed off, then no call and a normal clearing.
    hal::voice::Dial dial;
    dial.address = "+15551234567";
    CHECK(voice->dial(17, dial).isOk() && vc->last.is(17, RadioError::CANCELLED));
    CHECK(slurp(req) == "+15551234567\n");
    CHECK(voice->getCurrentCalls(18).isOk() && vc->last.is(18) && vc->calls == 0);
    CHECK(voice->getLastCallFailCause(19).isOk() && vc->last.is(19));
    CHECK(vc->cause.causeCode == hal::voice::LastCallFailCause::NORMAL);
    CHECK(voice->hangup(20, 1).isOk() && vc->last.is(20));
    dial.address = "112";
    CHECK(voice->emergencyDial(21, dial, 0, {}, hal::voice::EmergencyCallRouting::UNKNOWN, false,
                               false)
                  .isOk());
    CHECK(vc->last.is(21, RadioError::CANCELLED) && slurp(req) == "112\n");
    dial.address = "not a number";
    CHECK(voice->dial(22, dial).isOk() && vc->last.is(22, RadioError::INTERNAL_ERR));
    CHECK(slurp(req) == "112\n");
    CHECK(voice->getLastCallFailCause(23).isOk());
    CHECK(vc->cause.causeCode == hal::voice::LastCallFailCause::ERROR_UNSPECIFIED);
    CHECK(voice->sendUssd(24, "*123#").isOk());
    CHECK(vc->last.is(24, RadioError::REQUEST_NOT_SUPPORTED));

    // Host changes: silence while nothing changes or the file is torn, and a
    // swapped SIM passes through ABSENT.
    const int sims = se->changed, nets = ne->changed;
    s.poll(*radio);
    put(state, "{\"sim_state");
    s.poll(*radio);
    CHECK(se->changed == sims && ne->changed == nets);
    put(state, telephony("READY", "310410"));
    s.poll(*radio);
    CHECK(sim->getIccCardStatus(25).isOk());
    CHECK(sc->card.cardState == hal::sim::CardStatus::STATE_ABSENT);
    s.poll(*radio);
    CHECK(sim->getIccCardStatus(26).isOk());
    CHECK(sc->card.iccid == derive_iccid(imei, "310410") && se->changed == sims + 2);
    put(state, telephony("PIN_REQUIRED", "310410"));
    s.poll(*radio);
    CHECK(sim->getIccCardStatus(27).isOk());
    CHECK(sc->card.applications[0].appState == hal::sim::AppStatus::APP_STATE_DETECTED);

    unlink(state.c_str());
    unlink(req.c_str());
    CHECK(rmdir(dir.c_str()) == 0);
    puts("radio_hal_test: OK");
}
