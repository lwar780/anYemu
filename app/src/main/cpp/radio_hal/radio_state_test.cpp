// Host test of the binder-free half. Not part of the app build:
//   clang++ -std=c++20 -Wall -Wextra -Werror -fsanitize=address,undefined \
//     radio_state.cpp radio_state_test.cpp -o /tmp/radio_state_test && /tmp/radio_state_test
#include "radio_state.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>

#include <unistd.h>

using namespace vine::radio;

#define CHECK(cond)                                                    \
    do {                                                               \
        if (!(cond)) {                                                 \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #cond); \
            exit(1);                                                   \
        }                                                              \
    } while (0)

static const char kImei[] = "353000348851166";

static std::string telephony(const std::string& sim, const std::string& numeric) {
    return R"({"timestamp_ms":1,"present":true,"sim_state":5,"sim_state_name":")" + sim +
           R"(","network_operator_name":"A \"T\" \u0026 T\/x","network_operator_numeric":"310410",)"
           R"("sim_operator_name":"Carrier","sim_operator_numeric":")" + numeric +
           R"(","is_network_roaming":true,"network_type":13})";
}

static std::string slurp(const std::string& path) {
    std::ifstream f(path);
    return {std::istreambuf_iterator<char>(f), {}};
}

int main() {
    // JSON
    CHECK(json_value(R"({"a":"x","b":{"c":"no"},"c":"yes"})", "c") == "yes");
    CHECK(json_value(R"({"a":"c","c": 12 })", "c") == "12");
    CHECK(!json_value(R"({"a":"c"})", "c"));
    CHECK(!json_value(R"({"c":"unterminated)", "c"));
    CHECK(!json_value("", "c"));

    // Host state
    const auto h = parse_host_telephony(telephony("READY", "40410"));
    CHECK(h && h->sim == SimState::Ready && h->sim_numeric == "40410" && h->roaming);
    CHECK(h->network_name == "A \"T\" & T/x" && h->registered());
    CHECK(parse_host_telephony(telephony("READY", ""))->sim == SimState::NotReady);
    CHECK(parse_host_telephony(telephony("PIN_REQUIRED", "40410"))->sim == SimState::NotReady);
    CHECK(!parse_host_telephony(telephony("PIN_REQUIRED", "40410"))->registered());
    CHECK(parse_host_telephony(telephony("ABSENT", ""))->sim == SimState::Absent);
    CHECK(parse_host_telephony(telephony("UNKNOWN", ""))->sim == SimState::Absent);
    CHECK(!parse_host_telephony("{\"timestamp_ms\":1"));

    // Identity
    CHECK(is_valid_imei(kImei) && is_valid_imei("358994700700968"));
    CHECK(!is_valid_imei("353000348851167") && !is_valid_imei("") && !is_valid_imei("35300034885116a"));
    const std::string iccid = derive_iccid(kImei, "40410");
    CHECK(iccid.size() == 19 && iccid.substr(0, 2) == "89");
    CHECK(iccid == derive_iccid(kImei, "40410") && iccid != derive_iccid(kImei, "310410"));
    CHECK(derive_imsi(kImei, "40410").size() == 15 && derive_imsi(kImei, "310410").size() == 15);
    CHECK(derive_imsi(kImei, "310410").substr(0, 6) == "310410");

    // SIM files
    SimIo r = sim_io(0xC0, 0x2FE2, 0, 0, 15, kImei, *h);
    CHECK(r.sw1 == 0x90 && r.response == "0000000A2FE204000000000102" "0000");
    r = sim_io(0xB0, 0x2FE2, 0, 0, 10, kImei, *h);
    CHECK(r.sw1 == 0x90 && r.response.size() == 20);
    std::string bcd;
    for (size_t i = 0; i < 20; i += 2) bcd += {r.response[i + 1], r.response[i]};
    CHECK(bcd == iccid + "F");
    CHECK(sim_io(0xB0, 0x6FAD, 0, 0, 4, kImei, *h).response == "00000002");
    CHECK(sim_io(0xB0, 0x6F46, 0, 0, 17, kImei, *h).response ==
          "0043617272696572FFFFFFFFFFFFFFFFFF");
    CHECK(sim_io(0xB0, 0x6F46, 0, 1, 7, kImei, *h).response == "43617272696572");
    CHECK(sim_io(0xB0, 0x6F46, 1, 0, 7, kImei, *h).sw1 == 0x6B);
    CHECK(sim_io(0xC0, 0x6F40, 0, 0, 15, kImei, *h).sw1 == 0x94);  // MSISDN: not shared
    CHECK(sim_io(0xD6, 0x6FAD, 0, 0, 4, kImei, *h).sw1 == 0x6D);
    CHECK(sim_io(0xB0, 0x6FAD, 0, 0, 4, kImei, HostTelephony()).sw1 == 0x6F);

    // Dial numbers: the cases of vine_host_bridge_selftest.py and the edges
    CHECK(normalize_dial_number(" tel:+1 (650) 555-0123 \n") == "+1 (650) 555-0123");
    CHECK(normalize_dial_number("*#06#") == "*#06#");
    for (const char* bad : {"", "   ", "tel:", "+", "abc", "123\n456", "123;rm -rf /", "12\"3"})
        CHECK(!normalize_dial_number(bad));
    CHECK(!normalize_dial_number(std::string("12\0" "3", 4)));
    CHECK(normalize_dial_number(std::string(64, '1')) && !normalize_dial_number(std::string(65, '1')));

    // dial.req
    char dir[] = "/tmp/vine_radio_test.XXXXXX";
    CHECK(mkdtemp(dir));
    const std::string req = std::string(dir) + "/dial.req";
    std::string error;
    CHECK(write_dial_request(dir, "tel:123", &error) && slurp(req) == "123\n");
    CHECK(write_dial_request(dir, "+456", &error) && slurp(req) == "+456\n");
    CHECK(!write_dial_request(dir, "x", &error) && slurp(req) == "+456\n");
    CHECK(!write_dial_request(std::string(dir) + "/missing", "1", &error) && !error.empty());
    CHECK(unlink(req.c_str()) == 0);
    CHECK(rmdir(dir) == 0);  // fails if a temporary file was left behind

    puts("radio_state_test: OK");
}
