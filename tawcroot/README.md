tawcroot — fast rootless chroot via systrap

The default guest identity is virtual root. `--host-user` uses the launching
process's UID and GID instead, for desktop sessions and Unix socket credential
authentication. Neither mode grants Android privileges. The ARM64 namespace
startup model is an incomplete compatibility layer, not kernel isolation.
Additional application seccomp filters report unsupported. Android's own
sandbox remains active; tawcroot is not a replacement security boundary.

Layout:
- `src/`, `include/`              — production C sources (no libc, freestanding)
- `tests/{unit,handler,integration}/` — cleat-orchestrated test suite
- `tests/testhost/`               — sources for the test-driving twin binary
- `Makefile`                      — host-incremental build
- `build.sh`, `build-fixtures.sh` — cross-ABI NDK build scripts (Android packaging too)
- `test.sh`                       — runs the cleat orchestrator on the host, or
                                    cross-builds and pushes the orchestrator +
                                    tawcroot + testhost + fixtures to a device
                                    and runs it there (`--device`)
- `perf/`                         — micro-benchmark harness comparing backends
- `binderd/`                      — userspace binder driver for Android guests
                                    (../docs/rootless.md "Binder emulation")

Fake BPF map sizes (`--bpf-maps FILE`):

In `--init` sessions bpf(2) is a stub, and the type, key size and value size
of each map must match what the ROM expects. The table built into
`src/syscalls_control.c` covers the known ROMs. FILE, a text file on the host,
adds or overrides entries without a rebuild:

    # <substring> <type> <key_size> <value_size> <zero_on_lookup>
    ingress_discard_map 1 16 4 0
    configuration_map   2 4  4 1

- `substring` matches anywhere in the map path (up to 95 bytes, no spaces).
  The first match wins: FILE from top to bottom, then the built-in table. Put
  specific names before generic ones (`iface_stats_map` before `stats_map`).
- `type` is the kernel's `enum bpf_map_type` (1 hash, 2 array, 11 LPM trie).
  It and the sizes are decimal and nonzero.
- `zero_on_lookup` is 0 or 1. With 1, a lookup returns a zeroed value instead
  of ENOENT; this works for values of up to 64 bytes.
- Blank lines and lines starting with `#` are ignored. Malformed lines are
  skipped silently. Only the first 128 entries count.
- If FILE cannot be read, tawcroot prints a notice and uses the built-in table.
- Entries set the metadata only. They do not make further paths openable:
  BPF_OBJ_GET still accepts only `netd_shared/`, `net_shared/` and GPU memory
  maps.

FILE is read once at startup. The parsed table is kept in the store dir
(`<rootfs>/../tawcroot/bpf_maps`), where guest processes find it after an exec.
Sessions that run at the same time on one store share that copy, so the last
one started with `--bpf-maps` wins.

Design + plan: ../docs/tawcroot/README.md

Imported from TAWC (https://github.com/yoro1836/tawc, commit 1f6368a),
MIT, see LICENSE.MIT. Developed here from now on.
