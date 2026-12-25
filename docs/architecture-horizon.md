# Architecture horizon — anYemu, epoch N+1

Living document. It states the architecture we are building toward for the next
epoch and the contracts that keep it **optimized, secure, robust and novel**
without turning per-ROM fixes into new C++.

Companion reading: `docs/bringup-rigor.md` (evidence discipline),
`docs/patch-packs.md` (swarm schema, v2 gaps), `notes/patch-pack-taxonomy.md`
(one-pack-one-fact), `notes/research/m2-synthesis.md`,
`notes/research/m3-synthesis.md`, `notes/research/android-versions-aosp-survey.md`.

## 1. The system in one page

| Layer | Where | Owns |
|---|---|---|
| App (Kotlin/Compose) | `app/src/main/java/com/hexadecinull/vineos/` | instances, props editor, monitor, controls bar, bridges (battery/location/telephony/bluetooth/NFC/sensors/camera host side), VM display |
| Helper (C++, same uid) | `app/src/main/cpp/helper/rootless_server.cpp`, `rootless/rootless_instance.cpp` | launch/stop, prep, exec, patch-pack runner, lock, boot state |
| Engine (tawcroot) | `tawcroot/` | syscall emulation of a container rootfs: mount view, fd table, binder, BPF map stubs, netlink, proc shadow, overlay rootfs |
| GPU / display | `app/src/main/cpp/display/` (`gpu_presenter.cpp`), kumquat, vine_wl | SurfaceControl zero-copy presentation, ways of waking/input |
| Bridges | `app/src/main/cpp/bridge/` (`vine_bridge.*`), `helper/vine_host_bridge.c` | framed Unix-socket IPC, `run/*.json` state files, guest→host requests |
| Data (packs, profiles) | `strategies/rom-profiles.json`, `strategies/patch-packs/*.json` (published in WayonPacks) | which fixes select and apply for a ROM fingerprint — **data, not code** |
| Gates | `.github/workflows/build-wayondroid.yml`, `tawcroot.yml`, `tools/golden_gate.sh`, `tests/native/run_*_tests.sh` | keeping every layer's promise provable |

**Trust boundaries** (in order of the authority they hold):

1. **Host Android** — untrusted app, no root. The only authorities we have are the
   app's runtime permissions (camera, mic, location, notifications). Nothing in the
   guest or the packs may assume more.
2. **Helper** — runs under the app uid; owns the instance directory, the patch runner
   and tawcroot launch args. It writes guest-visible files (`rootless/run/*.json`).
3. **tawcroot guest** — processes inside the emulated rootfs; from the host's point
   of view every guest byte is untrusted input (a pack or ROM can make a guest
   process say anything).
4. **Data layer** — pack JSON + profiles; declarative, reviewed, never executable.
   ROM images are never bundled (WayonPacks ships only paths/offsets/few bytes).

Design consequence: a bug in guest code must never be able to make the helper write
outside the instance directory, and a malformed pack must never leave a half-patched
file behind (see §3.1).

## 2. Pillars, each with the guardrail that keeps it honest

### 2.1 Optimize — memory, boot, frames

Facts: guests on a 12 GB HyperOS host can hit swap with ~200 MB free (`free -m`
during OriginOS), which turns boots into start-timeouts and previews into tearing.
Rootfs re-extraction is the biggest user-visible cost (`rootless.stamp`).

Next epoch: instance memory is **accounted, not guessed** — PSS + SwapPss per
instance from `rootless` (`LmkdAccounting`), a host-memory guard that reports low
memory to the user before the kernel starts killing (`HostMemoryGuard`, done),
default guest RAM chosen from the host budget, a frame path that waits on the
previous release fence before acknowledging a GPU frame (done, `gpu_presenter.cpp`),
and prep time measured per phase (`extract` / `apex_flatten` / `patches`) and stored.

Guardrail: every change in this pillar needs a *before* and *after* number in the
commit message (boot seconds, RSS, frame latency or fail rate) — see "Notes as
experiments" in `notes/research/m3-synthesis.md`.

### 2.2 Enhance — features without per-ROM code

Today: camera works end to end on DerpFest 17 (preview, JPEG still + zoom), OriginOS
needs vivo vendor tags, RisingOS ANRs, Android 11 needs a `vold` symbol stub.
Each of these is a ROM quirk. The next epoch must make their *fix shape* reusable:

- **Data-driven tables over C**: BPF map metadata (`bpf_meta_for_path` in
  `tawcroot/src/syscalls_control.c`), vendor tags, static-metadata rows, service
  disables → instance/data files, not rebuilds (§3.2).
- **ROM recipes**: a fingerprint selects a profile + a pack set; a new ROM should
  need a recipe and packs (Morphe-style), not a new branch in the app.
- **App inventory**: each ROM keeps its own stock apps (camera, gallery, browser);
  never replace a stock app with a substitute one.

Guardrail: a new feature lands with either a pack or a hosted test — never a manual
rootfs edit that only exists on one phone.

### 2.3 Secure — assume the data is hostile

- Packs are data; validate every field (`tools/patchpack_validate.py`) where they
  are authored **and** where they are applied (the C++ loader does its own strict
  parse).
- **Integrity**: optional `sha256` of the post-apply file (in this epoch) and later a
  detached Ed25519 `signature` over canonical pack JSON with a small trusted keyring.
  A mismatch rolls the file back from the pre-pack bytes and the report says
  `rolled-back` — never "applied".
- **Provenance**: each pack names its source artifact and the SHA-256 of that
  artifact; a validator check (`--rootfs`) proves the offsets hit the claimed bytes.
- **Least authority**: guest-initiated requests (`dial.req`, `bluetooth.req`,
  `nfc.req`, `torch.req`) are plain files in `run/` — the host consumes them only
  for a whitelisted action, never executes guest strings; camera/mic/location stay
  behind the host runtime permission.
- **Ethics/legal**: no ROM images or proprietary code in this repo or WayonPacks.

### 2.4 Robust — crash-only, idempotent, observable

- Every mutating operation (prep, patch apply, write-backup) is **crash safe**:
  atomic write through a unique staging file (`vine_utils.cpp` `write_file_atomic`
  after research commit `4e42965`), one owner for cleanup (`remove_tree` with
  owner-read chmod, `5b4ee41`), and no second `rm_rf` implementation.
- Prep identity is a tuple, not a timestamp: (image identity, helper build, profile
  id, pack set) — the stamp records it, and extraction and preparation are separate
  generations (`notes/research/m3-synthesis.md` §B). Guest `data/` is never touched
  by prep.
- Instance lifecycle is explicit: `stopped | booting | running | error`, owned by
  one lock (pid + start token) so two starts cannot run the same instance, and a
  dead lock is reclaimed on the next start.
- Bridge calls get a deadline and a maximum payload; no unbounded wait in the helper.
- Every failure is logged with the phase it failed in (pack id, file, offset,
  expected/actual) — the report JSON is the observable surface.

### 2.5 Novel — the pieces nobody else ships

- **Micro-patch swarm**: dozens of one-fact packs selected by fingerprint — the
  Morphe/ReVanced idea for the *system* layer (init, netd, surfaceflinger, zygote,
  linkerconfig) instead of for one app. Generic packs key on the SDK/version window
  (`android11-` … `android17-`), not one build.
- **Overlay rootfs** at the engine level (`tawcroot` `--overlay`): one shared base
  rootfs + per-instance copy-up diff — storage for N instances becomes ≈ one base.
- **Runtime data tables**: the swarms of BPF maps, vendor tags and metadata rows are
  read from data at startup — the fix path for the next unknown OEM is a file drop
  and a restart, not a toolchain.
- **In-guest status overlay / RRO**: SystemUI padding for host cutouts is an overlay
  APK (`strategies/overlays/systemui-statusbar-pad/`), not a display inset.

## 3. Contracts for epoch N+1

### 3.1 Patch packs

- Schema stays `1` and gains optional fields first: `sha256` (post-apply digest +
  rollback), provenance fields. Breaking additions go to `schema: 2`.
- v2 directions (design in `docs/patch-packs.md` "Proposed schema v2 extensions"):
  new matchers (`file_exists`, `sha256`, `symbol`, `pattern`), multiple `expect`
  candidates, structured actions (`prop_set`, `xml_strip_tag`, `rc_disable_service`).
- Apply is a transaction per pack: bytes verified before (`expect`), digest verified
  after (`sha256`), rollback on any failure, backup never overwritten by a later
  pack.
- `tools/patchpack_validate.py` must accept exactly what the C++ loader accepts
  (parity is a test, not a hope).

### 3.2 Engine data tables (host → tawcroot)

- tawcroot keeps a small set of CLI options (`-r`, `--init`, `--all-caps`,
  `--fake-net`, `--cgroup`, `--owners`, `--overlay`), extended through
  `<instance>/debug/tawcroot_args` (`rootless_instance.cpp` launch_init).
- First table to move: **BPF map metadata** via `--bpf-maps <host-file>`
  (one line per override: `substr type key_size value_size zero_on_lookup`;
  data entries win over built-ins). Later tables follow the same shape (ownership
  overrides, vendor tag rows).
- Rule: **syscall semantics live in C; every table lives in data.**

### 3.3 Bridge protocol

- `vine_bridge` v1: `magic/version/subsys/opcode/flags/seq/payload_len/fd_count`
  framed header, SCM_RIGHTS fds, ≤ 1 MiB control payload. Version mismatch rejects
  the frame.
- State files (`run/*.json`) gain a `schema` integer written by the helper; readers
  skip an unknown schema instead of guessing. Requests (`*.req`) stay one-shot files.
- Next: version negotiation in `VINE_CTRL_HELLO`, per-subsystem deadlines, event
  subscription flag.

### 3.4 Instance lifecycle and filesystem contract

- One owner per instance (lock file, pid + start token); stale lock reclaimed.
- One atomic-write contract and one cleanup contract for the whole helper; no new
  ad-hoc `rm_rf`/`.tmp` paths.
- Instance layout is stable: `system.img` / `vendor.img` / `rootless/rootfs` (derived)
  / `rootless/data` (user data, never deleted by prep) / `rootless/run` (bridge state)
  / `debug/` (user overrides: `overlay/`, `extra_binds`, `tawcroot_args`,
  `experimental_hals`, `systemui_pad`, `patch-packs/`).

## 4. Waves and their acceptance tests

| Wave | Scope | Acceptance |
|---|---|---|
| 0 — hardening (this epoch) | pack `sha256` + rollback; `--bpf-maps` data table; atomic writer / cleanup dedupe (done); fence wait before GPU ack (done) | hosted tests in CI for each; `tools/patchpack_validate.py` on all packs; golden gate on a quiet device |
| 1 — data-only fixes | move the hardcoded `rootless_prep.cpp` patch blocks (OriginOS, tethering, `hwcomposer` patterns) into packs with `pattern`/`symbol` matchers; validator `--rootfs` proving each | a fresh rootfs with packs applied passes the same boot/launcher checks without the C block |
| 2 — lifecycle & identity | prep identity tuple + generation stamps + per-phase timings; single lock; crash-only cleanup | kill -9 during prep leaves the previous generation usable; boot-time report shows phases |
| 3 — security | detached pack signatures + trusted keyring; provenance + artifact SipHash in recipes; validator CI gate | signed-pack tamper test fails closed; unsigned packs warn only |
| 4 — ROM breadth | Android 11–17 generic micro packs (`android11-vold-ice-symbol` …), stock-app inventory per ROM, RisingOS/OriginOS camera completion | one recipe per ROM reaches launcher (+camera/bridge) with no per-ROM C++ |
| 5 — next platform | other named quirks (OneUI, ColorOS, NothingOS) move from `rootless_prep.cpp` into recipes/packs; engine changes only for syscall semantics | `git diff --stat` of a new ROM release touches only data files |

## 5. Non-goals

- No root, no SELinux bypass, no KVM; no attempting to hide the container from
  Play Integrity (documented constraint, not a goal).
- No ROM images, GApps packages or proprietary APKs in the repo or WayonPacks.
- No per-ROM C or Kotlin branches: ROM-specific behaviour is profile + packs + data.
- No feature that cannot be verified on the device with evidence in `notes/`.

## 6. Open decisions (RFC)

1. Pack signing key ring custody and rotation (and whether signing is optional).
2. `sha256` semantics: per pack (current proposal) vs per patch; behaviour when a
   file is shared by two packs.
3. Whether `--bpf-maps` (and future tables) are passed by prep automatically or only
   via `debug/tawcroot_args` during experiments.
4. Where the WayonPacks pull happens: at pack install time only, or also checked
   for drift in CI (`tools/patchpack_validate.py` against a pinned registry hash).
5. Whether `vine_bridge` v2 introduces a length-prefixed JSON control channel or
   keeps binary opcodes and a version-negotiated extension area.
