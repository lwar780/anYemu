# Telephony bridge

Guest IMEI and guest dial -> host dialer. Full design, manifests and checks: `app/src/main/cpp/rootless/TELEPHONY_BRIDGE_DESIGN.md`, section 5.

| Piece | State |
|---|---|
| `vine_host_bridge`: `persist.vine.imei`, `gsm.*` mirror, `dial.req`, `vine_dial` socket | In the guest |
| `radio_hal/`: AIDL radio HALs V5 (config, data, messaging, modem, network, sim, voice) | Built and packaged as `libvine_radio_hal.so`, **not installed** |
| Prep: binary, rc, VINTF fragment, feature XML, `com.android.phone` enabled | To do |
| Boot and dial inside a guest | Never tried |

## Findings

- A HAL alone changes nothing: every ROM profile disables `com.android.phone`, and the One UI and ColorOS guests do not declare `android.hardware.telephony` or `.calling`.
- Dialing needs more than `IRadioVoice`. Without a registered voice network the call fails first, and without a SIM subscription Telecom has no account for it. So guest dialing works only while the host SIM is READY and registered.
- `getCurrentCalls()` must succeed. On an error the framework polls every 250 ms forever.
- The generated AIDL code marks binders VINTF only under `BINDER_STABILITY_SUPPORT`. The other in-tree HALs do not define it and run with system stability; this one does.

## Tests

```
cd app/src/main/cpp/radio_hal
clang++ -std=c++20 -Wall -Wextra -Werror -fsanitize=address,undefined \
  radio_state.cpp radio_state_test.cpp -o /tmp/radio_state_test && /tmp/radio_state_test
```

`radio_hal_test.cpp` (CMake target `vine_radio_hal_test`) runs from `/data/local/tmp` on any arm64 phone, without root or a guest.
