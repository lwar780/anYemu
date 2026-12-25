# anYemu Codebase Research Synthesis (`m2-synthesis`)

*Authors: `ResearchGeminiNeon` (branch `research/m2-synthesis`) in collaboration with `ResearchGPTSol` (branch `research/m3-synthesis`).*

## 1. Power-Law Thesis

Across `anYemu`'s recent Android 16/17 OEM GSI bring-ups (ColorOS 17, OneUI 9.5, OriginOS 16, DerpFest 17, RisingOS), most engineering time is spent chasing **compounding infrastructure failures** rather than ROM-specific quirks. Three structural multipliers dominate:

1. **Shared primitives carry blast radius across every ROM and every HAL**: bugs in `vine_utils.cpp` (`write_file_atomic`, `remove_tree`) and `bridge/vine_bridge.cpp` (the unified `VBRG v1` `AF_UNIX` + `SCM_RIGHTS` transport for camera, audio, sensors, flash, haptics, and future HALs) silently corrupt state, leak fds, or abort under stream fragmentation.
2. **Orphaned host tests allow silent regressions on hot paths**: `.github/workflows/build-wayondroid.yml:147` only ran `run_rootless_tests.sh`; `tawcroot.yml` runs zero tests; and `camera_hal/test_camera_hal_unit.cpp` + `camera_hal/test_camera_client.cpp` were completely orphaned from CMake, scripts, and CI despite heavy camera HAL churn (`f2c533a`, `4272ea1`, `df80b8f`, `fbfa59a`).
3. **Systemic syscall & ROM-prep abstractions beat per-ROM whac-a-mole**: recurring boot/runtime failures trace back to narrow `tawcroot` socket stubs (`syscalls_socket.c`), single-threaded blocking NDK calls in `vine_camera_main.cpp`, and brittle per-ROM patch-pack/prep-cache assumptions.

---

## 2. Agreed Joint Team Top-3 Shortlist (Impact × Confidence × Effort)

Ranked jointly by `ResearchGPTSol` and `ResearchGeminiNeon` to avoid overlap and maximize shippable leverage:

| Rank | Item | Owner | Branch / Commits | Impact × Confidence × Effort | Measured Verification |
|---:|---|---|---|---|---|
| **1** | **`write_file_atomic` unique staging (`mkstemp`, checked `fchmod`/`close`, no symlink clobber or concurrent-writer collision)** | `ResearchGPTSol` | `research/m3-synthesis` (`4e42965`) | Very High × High × Small — protects every rootless prep/config/state write | Peer-owned: ASan/UBSan red→green (`run_utils_tests.sh`, non-root) |
| **2** | **Shared `vine_bridge` IPC correctness (FD-leak, `SOCK_STREAM` partial-header framing, `MSG_CTRUNC`/`fd_count` validation, POSIX portability) + orphaned bridge/camera CI gate** | `ResearchGeminiNeon` | `research/m2-synthesis` (`b9e7b74`, `5f290dc`) | High × High × Small — hardens every host↔guest HAL bridge and catches silent camera/bridge regressions on every PR | **Red→Green measured below**: 18 FAILs + 1 ASan SEGV → 3/3 suites PASS with ASan/UBSan in 9.91s |
| **3** | **`remove_tree` chmod owner-read (`0311`/`0000` dir cleanup) + portable utils regression runner** | `ResearchGPTSol` | `research/m3-synthesis` (`5b4ee41`) | Medium-High × High × Small — eliminates non-root instance cleanup failures | Peer-owned: 7/15 fail → 15/15 pass with ASan/UBSan |

*(Note: `.github/workflows/build-wayondroid.yml` in `5f290dc` runs `run_bridge_camera_tests.sh` unconditionally and guards `run_utils_tests.sh` with `[ -f ... ]` so both branches compose cleanly on merge with zero code duplication.)*

---

## 3. Detailed Codebase Findings

### 3.1 Shared Bridge & Camera Architecture (`bridge/`, `camera/`, `camera_hal/`)

#### A. Fixed in `b9e7b74`: `app/src/main/cpp/bridge/vine_bridge.cpp`
`vine_bridge.h` defines the single `VBRG v1` wire protocol for all host↔guest HAL bridges. Source audit of `vine_bridge.cpp` uncovered five concrete bugs:
1. **FD leaks on every error path in `vine_bridge_recv` (`:141-170`)**: `recvmsg` received `SCM_RIGHTS` fds into `cbuf`, then returned `-1` without closing them on short header (`:143`), bad magic/version (`:144-146`), `payload_len > VINE_BRIDGE_MAX_PAYLOAD` (`:158`), `payload_len > payload_cap` (`:160`), or mid-payload `recv` error/EOF (`:165-166`). On payload errors, received fds had already been written into the caller's `fds[]` array.
2. **Partial `SOCK_STREAM` header read/write failures (`:116-117`, `:141-143`)**: `vine_bridge` uses `SOCK_STREAM`, not `SOCK_SEQPACKET`. A partial `sendmsg` (`0 < sent < sizeof(hdr)`) returned `-1` with stale `errno`; a partial `recvmsg` (`0 < n < sizeof(*hdr)`) failed with `EPROTO` instead of looping while preserving `SCM_RIGHTS` attached to the first bytes.
3. **Unchecked `MSG_CTRUNC` / `got_fds != hdr->fd_count` / `fd_cap` overflow (`:148-157`)**: Callers trusted `hdr->fd_count` even when fewer fds arrived or `fd_cap` was exceeded, risking uninitialized fd reads.
4. **Null-pointer SEGV in `vine_bridge_send` (`:107`)**: Passing `nfds > 0` with `fds == nullptr` dereferenced `nullptr` in `std::memcpy`.
5. **Unconditional Linux-only flags (`:37, 51, 60, 141`)**: `SOCK_CLOEXEC`, `accept4`, `MSG_CMSG_CLOEXEC`, and `MSG_NOSIGNAL` prevented compiling `vine_bridge.cpp` and `camera_hal` host tests on macOS/BSD.

**Fix (`b9e7b74`)**:
- Stage received `SCM_RIGHTS` fds in a local `received_fds[VINE_BRIDGE_MAX_FDS]` array; close only `received_fds[0..got_fds)` (preserving `errno`) on every error path; publish to caller's `fds[]` *only* after full header, `MSG_CTRUNC`/`fd_count`/`fd_cap`, and payload validation succeed.
- Loop `recvmsg` across fragmented headers while preserving `SCM_RIGHTS` attached to initial bytes; finish partial `sendmsg` headers/payloads via `send_all`.
- Add portable `FD_CLOEXEC` / `SO_NOSIGPIPE` fallbacks when `SOCK_CLOEXEC`/`accept4`/`MSG_CMSG_CLOEXEC`/`MSG_NOSIGNAL` are absent.

**Red → Green Measurements (macOS arm64, `clang++ -std=c++17 -O1 -g -Wall -Wextra -fsanitize=address,undefined`)**:
- **Baseline (unmodified `vine_bridge.cpp` with minimal compile shims)**: `test_vine_bridge` reported **18 `FAIL` assertions** (FD leaks on bad magic, oversized payload, mid-payload EOF; caller `fds[]` clobber; fragmented header `EPROTO`; `fd_count` mismatch & `fd_cap` overflow silently succeeding; missing `FD_CLOEXEC`) + **1 ASan `SEGV`** in `vine_bridge_send` on `fds == nullptr, nfds == 1`.
- **After `b9e7b74` + `5f290dc`**: `sh app/src/main/cpp/tests/native/run_bridge_camera_tests.sh` passes **3/3 suites** cleanly with ASan + UBSan and zero warnings in **9.91s**:
  - `test_vine_bridge: ALL PASSED`
  - `test_camera_hal_unit`: 9/9 `[PASS]` (`ALL CAMERA HAL UNIT TESTS PASSED`)
  - `test_camera_client`: `PASS: test_camera_client (hello/ping/list/open/configure/capture+SCM_RIGHTS/close)`

#### B. Next Structural Win (Unimplemented, Requires On-Device NDK Verification)
- **Host camera daemon wedge (`app/src/main/cpp/camera/vine_camera_main.cpp`)**: `notes/rom-all-fixes.md:145-147` records that once `open_camera` wedges, `libvine_camera.so` blocks permanently in `futex_wait_queue` until instance restart. Source inspection pinpoints why:
  - `main()` (`:1793-1800`) is single-connection sequential (`vine_bridge_accept` → serve until disconnect).
  - `open_camera()` (`:1161`, `:1184`) holds `api_mu` across blocking `ACameraManager_openCamera` with no timeout; the watchdog thread (`:533`) also locks `api_mu`, deadlocking recovery.
  - Meanwhile in `vine_camera_client.cpp`, `resp_fds` are not closed on `rc <= 0` (`:562-575`), `io_mu_` is held across blocking 8 s I/O (`:542`), and `SO_RCVTIMEO`/`SO_SNDTIMEO` are per-syscall rather than per-transaction (`:491`, `:509`).
  - *Recommended fix*: decouple `ACameraManager_openCamera` from `api_mu` via a dedicated worker/timeout state machine and make the accept loop preempt stale/wedged client sessions.

### 3.2 CI & Reliability Gates (`.github/workflows/`, `app/src/main/cpp/tests/native/`)
- **Fixed in `5f290dc`**: Added portable `app/src/main/cpp/tests/native/run_bridge_camera_tests.sh` (Linux + macOS, auto-detects ASan/UBSan) and wired it into `.github/workflows/build-wayondroid.yml` under `Hosted native tests`.
- **Remaining CI gaps**:
  - `.github/workflows/tawcroot.yml` only builds `tawcroot` and runs **zero** unit/hosted tests from `tawcroot/tests/unit/` or `tawcroot/tests/hosted/`.
  - `run_tests.sh`, `run_display_tests.sh`, `run_wayland_tests.sh`, and `run_pulse_tests.sh` are never invoked in CI; `test_wayland.cpp` and `test_pulse.cpp` have no CI runner.

### 3.3 `tawcroot` Syscall Emulation Gaps (`tawcroot/src/`)
1. **`getsockname` misclassifies `PF_KEY` stubs as `AF_NETLINK` (`tawcroot/src/syscalls_socket.c:929-936`, `:1141-1144`)**: `PF_KEY` (`AF_KEY = 15`, needed by Android's `synchronizeKernelRCU()` / `netd`) reuses `open_uevent_stub()`, so `getsockname()` rewrites its address to `AF_NETLINK_FAMILY` instead of `AF_KEY`.
2. **Silent `0` return on refused `AF_NETLINK` bind in init sessions (`syscalls_socket.c:687-689`, `:1125-1135`)**: contradicts the comment at `:668-669` and can cause netlink listeners to hang waiting for events rather than failing fast.
3. **Seccomp filters validated then discarded (`syscalls_control.c:62-75`)**: intentional design trade-off in rootless mode, worth documenting explicitly alongside `tawcroot` security boundaries.

### 3.4 ROM Bring-Up Systemic Patterns (`notes/`, `continue.md`, `rootless/`)
- **Capability / build-identity patch plans**: `notes/originos-first-boot.md` and `notes/oneui95-bringup.md` show recurring fragility in matching ROM profiles and binary patch sites across `rootless_patchpacks.cpp` (7 profiles, dozens of one-patch packs). Replacing ad-hoc patch packs with a declarative capability/build-ID plan and automated fresh-prep drift checks (`docs/bringup-rigor.md` fold-in checklist) is the biggest long-term ROM-onboarding multiplier.
- **Transactional observable prep cache**: current prep caching relies on coarse file size/mtime heuristics; adding a content-addressed manifest/atomic stamp (building on GPT's `write_file_atomic` fix) prevents stale-prep silent failures.

---

## 4. Open Questions

1. Should `vine_bridge_recv` also drain oversized payloads or explicitly require callers to close/reconnect the stream on `EMSGSIZE` (since `SOCK_STREAM` framing is desynchronized once an unread payload remains on the wire)? Currently callers (`vine_camera_main.cpp`, `vine_camera_client.cpp`) treat any `rc < 0` as fatal and close the connection — documenting that invariant in `vine_bridge.h` would prevent future HALs from trying to reuse a desynced socket.
2. Can `tawcroot/tests/unit` and `tawcroot/tests/hosted` run on GitHub Actions Ubuntu runners inside `.github/workflows/tawcroot.yml` without privileged namespaces? If yes, wiring them is a 10-line win.
3. For `vine_camera_main.cpp`, can Android NDK `ACameraManager_openCamera` be safely canceled/timed out without leaking vendor camera HAL sessions on Xiaomi 15? Needs an on-device experiment.
