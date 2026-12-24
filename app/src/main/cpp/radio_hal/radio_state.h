// Binder-free half of the radio HAL: host state, guest identity, SIM files and
// the dial.req writer. Built on the host by radio_state_test.cpp.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace vine::radio {

enum class SimState {
    Absent,
    Ready,
    NotReady,    // present, but not usable (also PIN/PUK/network lock, see parse_sim_state)
    Error,
    Restricted,
};

struct HostTelephony {
    SimState sim = SimState::Absent;
    std::string sim_numeric;       // MCC+MNC of the host SIM
    std::string sim_name;
    std::string network_numeric;   // empty when the host is not registered
    std::string network_name;
    bool roaming = false;

    bool registered() const { return sim == SimState::Ready && !network_numeric.empty(); }
    bool operator==(const HostTelephony& o) const {
        return sim == o.sim && sim_numeric == o.sim_numeric && sim_name == o.sim_name &&
               network_numeric == o.network_numeric && network_name == o.network_name &&
               roaming == o.roaming;
    }
    bool same_sim(const HostTelephony& o) const {
        return sim == o.sim && sim_numeric == o.sim_numeric && sim_name == o.sim_name;
    }
};

// A top-level scalar of a flat JSON object, unquoted and unescaped.
std::optional<std::string> json_value(const std::string& json, const std::string& key);

SimState parse_sim_state(const std::string& name);

// nullopt when `json` is not a complete telephony.json.
std::optional<HostTelephony> parse_host_telephony(const std::string& json);

bool is_valid_imei(const std::string& imei);

// Guest-only subscription identity: a function of the guest IMEI and the
// operator, never of the host's ICCID or IMSI (the host never sends those).
std::string derive_iccid(const std::string& imei, const std::string& sim_numeric);
std::string derive_imsi(const std::string& imei, const std::string& sim_numeric);

// Contents of the transparent EF `file_id` on the emulated SIM; nullopt when
// the card does not have it.
std::optional<std::vector<uint8_t>> read_sim_file(int32_t file_id, const std::string& imei,
                                                  const HostTelephony& host);

struct SimIo {
    int32_t sw1;
    int32_t sw2;
    std::string response;  // hex
};
// iccIoForApp: GET RESPONSE and READ BINARY, everything else is refused.
SimIo sim_io(int32_t command, int32_t file_id, int32_t p1, int32_t p2, int32_t p3,
             const std::string& imei, const HostTelephony& host);

// Same rules as vine_host_bridge.c normalize_dial_number().
std::optional<std::string> normalize_dial_number(const std::string& raw);

// Atomically writes "<number>\n" to <state_dir>/dial.req, the plain-text form
// HostHardwareBridge.handleDialRequest() accepts. False with *error set.
bool write_dial_request(const std::string& state_dir, const std::string& raw,
                        std::string* error);

}  // namespace vine::radio
