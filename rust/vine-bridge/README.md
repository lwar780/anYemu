# `vine-bridge` (Rust Parity Port Experiment)

Standalone Rust parity port of `app/src/main/cpp/bridge/vine_bridge.{h,cpp}` for
evaluation purposes. The original C++ files are **unmodified**, and this crate is
**not** integrated into Gradle/CMake.

## Candidate Survey

| Component | Lines | Bytes | Notes |
|---|---:|---:|---|
| `app/src/main/cpp/bridge/vine_bridge.{h,cpp}` | 256 (79+177) | 9,339 (3,391+5,948) | **Selected**: self-contained framed Unix-domain socket protocol + `SCM_RIGHTS` fd passing; only caller is `vine_camera_main.cpp`. |
| `app/src/main/cpp/rootless/iptables_shim.c` | 225 | 8,323 | Guest-side multi-call CLI shim for tawcroot/netd; tightly coupled to Android guest environment. |
| `app/src/main/cpp/rootless/vine_lmkd.c` | 263 | 8,263 | Guest-side Android lmkd replacement (`/dev/socket/lmkd`, `/proc` scanning, `kill`). |
| `app/src/main/cpp/camera/vine_camera_main.cpp` | 1,065 | 40,218 | Android NDK Camera2 daemon; heavy NDK/C++ coupling, not a minimal protocol crate. |
| `tools/{autoresearch,boot_harness,gsi_factory}.py` | 793 | 31,485 | Host orchestration scripts; no perf bottleneck justifying a Rust port. |

## Parity Mapping (`vine_bridge.h` / `vine_bridge.cpp` -> `src/lib.rs`)

### Constants & Enums

| Original C | Rust | Value |
|---|---|---|
| `VINE_BRIDGE_MAGIC` | `VINE_BRIDGE_MAGIC` | `0x5642_5247` (`"VBRG"`) |
| `VINE_BRIDGE_VERSION` | `VINE_BRIDGE_VERSION` | `1` |
| `VINE_BRIDGE_MAX_FDS` | `VINE_BRIDGE_MAX_FDS` | `4` |
| `VINE_BRIDGE_MAX_PAYLOAD` | `VINE_BRIDGE_MAX_PAYLOAD` | `1 << 20` (1 MiB) |
| `VINE_FLAG_RESPONSE` | `VINE_FLAG_RESPONSE` | `1 << 0` |
| `VINE_FLAG_ERROR` | `VINE_FLAG_ERROR` | `1 << 1` |
| `VINE_FLAG_EVENT` | `VINE_FLAG_EVENT` | `1 << 2` |
| `vine_bridge_subsys_t` | `VineSubsys` (`#[repr(u16)]`) | `Ctrl=0..Haptics=7` |
| `VINE_CTRL_{HELLO,PING,ERROR}` | `ctrl_op::VINE_CTRL_*` | `1, 2, 3` |
| `VINE_CAM_{LIST,OPEN,CONFIGURE,CAPTURE,CLOSE}` | `cam_op::VINE_CAM_*` | `1, 2, 3, 4, 5` |

### Structs & Functions

| Original C/C++ | Rust (Idiomatic) | Rust (C ABI) | Notes |
|---|---|---|---|
| `vine_bridge_hdr_t` | `VineBridgeHdr` | `VineBridgeHdr` | `#[repr(C, packed)]`, 24 bytes, host endian. Offsets: `0, 4, 6, 8, 10, 12, 16, 20, 22`. |
| `vine_bridge_listen(path, mode)` | `listen(path, mode)` | `vine_bridge_listen` | Unlinks existing path, binds, chmods, listens(8). Returns fd or `-1`. |
| `vine_bridge_accept(listen_fd)` | `accept(listen_fd)` | `vine_bridge_accept` | `accept4(..., SOCK_CLOEXEC)` on Linux/Android; `accept` + `fcntl(FD_CLOEXEC)` + `SO_NOSIGPIPE` on Darwin. |
| `vine_bridge_connect(path)` | `connect(path)` | `vine_bridge_connect` | Connects with `CLOEXEC` and `NOSIGNAL`/`SO_NOSIGPIPE`. Returns fd or `-1`. |
| `vine_bridge_send(...)` | `send(...)` | `vine_bridge_send` | Uses `sendmsg` + stack-allocated cmsg buffer `[usize; 8]` (matching C++ stack buffer) + `send_all` fallback. |
| `vine_bridge_recv(...)` | `recv(...)` | `vine_bridge_recv` | Uses `recvmsg` + `SCM_RIGHTS` extraction + payload loop. Returns `0` on EOF, `24 + payload_len` on success, `-1` on error. |
| `vine_bridge_close_fds(fds, nfds)` | `close_fds(&mut [RawFd])` | `vine_bridge_close_fds` | Closes fds `>= 0` and resets slots to `-1`. |

### Preserved Quirks / Behavioral Differences

- Original header comment says "All return 0 on success or -1", but `listen`, `accept`, and `connect` return an fd, and `recv` returns `sizeof(hdr) + payload_len` (or `0` on EOF). Rust matches the **actual C++ behavior**.
- Like C++, `recv` does not reject mismatched `hdr->fd_count` or non-zero `hdr->reserved`.
- Like C++, if `payload_len > payload_cap`, `recv` returns `EMSGSIZE` after populating received `SCM_RIGHTS` fds (caller must close them).
- Like C++, `send` does not loop on a partial header send (`sent < sizeof(hdr)` returns `-1`).
- On Darwin, `MSG_CMSG_CLOEXEC` is unavailable; Rust calls `fcntl(F_GETFD)`/`F_SETFD(FD_CLOEXEC)` on each received fd (2 extra syscalls/fd). On Linux/Android, `MSG_CMSG_CLOEXEC` is used directly with zero extra syscalls.
- `cmsg` buffer uses a stack-allocated `[usize; 8]` (64 bytes, 8-byte aligned) matching C++'s stack buffer with no heap allocation per message.

## Line & Byte Comparison

| File | Lines | Bytes |
|---|---:|---:|
| Original `vine_bridge.h` + `vine_bridge.cpp` | 256 (79 + 177) | 9,339 (3,391 + 5,948) |
| Rust `src/lib.rs` (implementation only) | 655 | 19,206 |
| Rust `src/lib.rs` (unit tests) | 204 | 7,507 |
| Rust `src/lib.rs` (total) | 859 | 26,713 |
| Rust `Cargo.toml` | 22 | 407 |

Because Rust wraps raw `libc` socket syscalls in `unsafe` plus provides both idiomatic Rust and `extern "C"` parity surfaces plus Darwin/Linux `cfg` modules, the implementation alone is **2.56× more lines** (and **2.06× more bytes**) than the C++ original.

## Build, Size & Performance Benchmarks

**Environment**: Darwin 25.6.0 (macOS, arm64), Apple M3 Pro, 36 GB RAM, `Apple clang 21.0.0 (-O3 -std=c++17)`, `rustc/cargo 1.99.1 (--release --offline, opt-level=3, lto=true, codegen-units=1)`.

**Compile Times & Binary Sizes**:

| Artifact | Compile Time | Unstripped Size | Stripped Size |
|---|---:|---:|---:|
| C++ `vine_bridge.o` | 0.658 s | 4,240 B | — |
| C++ `bench_cpp` | 1.089 s | 38,552 B | 37,472 B |
| Rust `libvine_bridge.a` | (part of below) | 8,003,392 B | — |
| Rust `bench_rust` (clean release) | 3.596 s | 441,488 B | 353,920 B |

**Unix-Domain Socket Benchmark** (3 interleaved runs per scenario, medians reported; warmup = `clamp(iters/10, 50, 1000)`):

- `ping_0B`: 50,000 RTTs (0 B payload)
- `payload_1024B`: 20,000 RTTs (1 KiB payload)
- `payload_65536B`: 5,000 RTTs (64 KiB payload)
- `payload_262144B`: 2,000 RTTs (256 KiB payload)
- `scm_rights_64B`: 10,000 RTTs (64 B payload + 1 pipe fd via `SCM_RIGHTS`)

| Scenario | Impl | msgs/s | MB/s | p50 (µs) | p95 (µs) | p99 (µs) | Peak RSS (KB) |
|---|---|---:|---:|---:|---:|---:|---:|
| `ping_0B` | C++ | 302,912.8 | 6.93 | 7.25 | 7.83 | 9.08 | 2,816 |
| `ping_0B` | Rust | 304,049.6 | 6.96 | 6.96 | 7.96 | 9.54 | 2,304 |
| `payload_1024B` | C++ | 328,322.7 | 167.83 | 5.67 | 8.79 | 10.96 | 2,576 |
| `payload_1024B` | Rust | 343,845.9 | 175.76 | 5.33 | 7.67 | 9.38 | 1,824 |
| `payload_65536B` | C++ | 45,371.5 | 1,418.90 | 43.83 | 51.42 | 59.29 | 2,528 |
| `payload_65536B` | Rust | 43,740.7 | 1,367.90 | 45.12 | 53.29 | 60.75 | 1,696 |
| `payload_262144B` | C++ | 12,495.2 | 1,562.18 | 158.58 | 186.62 | 221.83 | 2,688 |
| `payload_262144B` | Rust | 12,739.4 | 1,592.72 | 158.33 | 185.88 | 318.12 | 2,048 |
| `scm_rights_64B` | C++ | 352,987.1 | 18.85 | 5.17 | 8.04 | 10.38 | 2,496 |
| `scm_rights_64B` | Rust | 305,867.3 | 16.34 | 6.50 | 8.83 | 10.54 | 1,664 |

**Key Findings & Regressions**:
- **Raw socket throughput/latency is a tie** (within ±5% noise on `ping`, `1K`, `64K`, `256K`) because both implementations are syscall/kernel-bound on `sendmsg`/`recvmsg`.
- **`scm_rights_64B` regressed by -13.3% msgs/s (+25.7% p50 latency)** on macOS because Darwin lacks `MSG_CMSG_CLOEXEC`: the Rust port executes `fcntl(F_GETFD)` + `fcntl(F_SETFD)` on every received fd (safer), whereas the temporary C++ macOS compat shim skipped it. On Linux/Android both use `MSG_CMSG_CLOEXEC` directly.
- **`payload_262144B` p99 tail latency** was higher in Rust (`318.12 µs` vs `221.83 µs`).
- **Peak RSS** was 18%–33% lower in Rust (`1.66–2.30 MB` vs `2.50–2.82 MB`), largely due to `libc++` + `std::thread` runtime overhead in `bench_cpp`.
- **Binary size & compile time regressed significantly**: stripped Rust binary is **9.4× larger** (`345.6 KB` vs `36.6 KB`), unstripped `libvine_bridge.a` is `7.63 MB` vs `4.1 KB` `.o`, and clean release build is **3.3× slower** (`3.60 s` vs `1.09 s`).

## Verification

```sh
cd rust/vine-bridge && cargo test --offline
# Result: 6 passed; 0 failed; 0 warnings
```

Tests cover: constant/enum values, packed struct size & exact field offsets, header round-trip and invalid magic/version rejection, error validation (`EINVAL`, `ENAMETOOLONG`, `EMSGSIZE`), live Unix-domain socket ping + payload + `SCM_RIGHTS` fd passing (`pipe`), and clean EOF.

## Recommendation

**Do NOT switch callers from C++ to Rust.**

`vine_bridge.cpp` is only 177 lines of syscall-bound C++ with a single caller (`vine_camera_main.cpp`). The Rust port:
- Shows **no meaningful throughput/latency win** (essentially tied, with a Darwin `scm_rights` regression due to `fcntl(FD_CLOEXEC)` and a higher 256 KiB p99 spike).
- Increases **code size (2.56×)**, **compile time (3.3×)**, **stripped binary size (9.4×)**, and **APK/build-graph complexity** (requiring Cargo/NDK integration).
- Still relies heavily on `unsafe` `libc` calls for `sendmsg`/`recvmsg`/`cmsghdr`.

Keep `app/src/main/cpp/bridge/vine_bridge.{h,cpp}` as the production implementation. Retain this crate only as a documented experiment (or discard if no Rust host daemon is planned).
