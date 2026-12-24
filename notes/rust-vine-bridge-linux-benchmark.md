# Rust vs C++ vine_bridge — Linux benchmark (2026-12-24)

Ran on ubuntu-latest via `.github/workflows/rust-bridge-bench.yml` against branch
`experiment/rust-vine-bridge` (no local macOS execution). Medians of 3 interleaved runs.

| Scenario | Impl | msgs/s | MB/s | p50 µs | p99 µs | Peak RSS |
|---|---:|---:|---:|---:|---:|---:|
| ping | C++ | 180117 | 4.12 | 10.54 | 18.11 | 5068 KB |
| ping | Rust | 180441 | 4.13 | 10.42 | 19.71 | 2972 KB |
| 1 KiB | C++ | 150935 | 77.15 | 13.11 | 22.82 | 4780 KB |
| 1 KiB | Rust | 150509 | 76.94 | 12.96 | 22.13 | 2464 KB |
| 64 KiB | C++ | 69633 | 2177.6 | 26.58 | 44.06 | 4812 KB |
| 64 KiB | Rust | 78612 | 2458.4 | 25.76 | 39.29 | 2464 KB |
| 256 KiB | C++ | 44708 | 5589.5 | 42.76 | 67.06 | 4940 KB |
| 256 KiB | Rust | 45058 | 5633.2 | 42.52 | 61.75 | 2720 KB |
| SCM_RIGHTS 64 B | C++ | 143634 | 7.67 | 13.69 | 22.81 | 4780 KB |
| SCM_RIGHTS 64 B | Rust | 150247 | 8.02 | 12.46 | 20.23 | 2460 KB |

## Findings
- The macOS SCM_RIGHTS regression (-13.3% msgs/s, +25.7% p50) was Darwin-only
  (missing `MSG_CMSG_CLOEXEC` -> extra `fcntl` per fd). On Linux Rust is +4.6% msgs/s,
  -9.0% p50 and -11.3% p99 for SCM_RIGHTS; 64 KiB is +12.9% throughput; 256 KiB p99 is -7.9%;
  ping and 1 KiB are parity.
- Peak RSS is consistently 41-49% lower in Rust (2.46-2.97 MB vs 4.78-5.07 MB).
- Build/size cost remains on the Rust side: on macOS Rust stripped binary was 9.4x larger
  (345.6 KB vs 37.5 KB) and compile was 3.60 s vs 1.09 s.

## Decision (per Rust policy)
Keep `app/src/main/cpp/bridge/vine_bridge.cpp` as the production implementation: it is 177
lines with one caller and Linux gains are modest, while Rust adds crate/build-graph and
binary-size cost. Use Rust only for new self-contained host bridge/daemon/protocol code.
Experiment remains isolated on branch `experiment/rust-vine-bridge`; not merged.
