# Patch-pack design: a Morphe-style swarm of micro patches

The data layer (`strategies/patch-packs/*.json`, WayonPacks) is meant to fix almost
anything a new OEM GSI throws at us **without shipping new code**. The principle is
the same as Morphe/ReVanced: many small, independent, composable patches — a swarm —
not a few big ones.

## Rules for a pack (a micro patch)

- **One purpose per pack.** One byte patch, one prop, one feature removal, one init
  service tweak. If you catch yourself adding a second unrelated change, make a
  second pack. (`originos16-libbinder-shutdown-keep-key` is the upper bound: three
  words of one function that must change together.)
- **Target-aware, tight `match`.** Match the exact ROM/build it was derived for
  (`prop` + `equals`/`contains`/`prefix`, or a `signature`, combined with `any`/`all`)
  so it is a no-op on every other build. A patch that cannot `match` must report
  `skipped`, never half-apply.
- **Byte-exact.** `expect` pins the bytes; the runner skips when they differ.
  Only offsets derived from a real artifact, with the evidence recorded.
- **Explain yourself.** `name` (short), `description` (one line: the symptom it
  fixes) and a `notes`/source URL pointing at the artifact or AOSP path.
- **Composable.** Patches must not assume another pack ran; if a fix needs a prop
  and a byte patch, express both in the same pack or declare the dependency.
- **Reversible** — the runner backs up the file before patching
  (`rootless/patch-backups/`); a pack must not rely on on-device state.

## Naming

    <scope>-<subsystem>-<what>.json

- scope: `generic` (applies to a version family, e.g. `android11-`, `android17-`) or
  `<rom>` (`coloros17-`, `oneui95-`, `originos16-`, `nothing16-`, `derpfest17-`,
  `risingos-`).
- subsystem: `init`, `zygote`, `netd`, `bpf`, `linker`, `graphics`, `vold`, `camera`, ...
- what: the one small change (`ringbuf-abort`, `abi-list`, `lcd-density`, ...).

## Version families (Android 11 → 17 and beyond)

A generic micro patch matches a *version window* through build props
(`ro.build.version.sdk` equals/prefix), not a single build, when the change is a
platform-wide AOSP behaviour (e.g. 16 KB page size from A15, `ro.sf.init.lcd_density`
from A17). ROM-specific builds get their own scope so they can be removed or replaced
without touching the generic swarm.

## Shape of the swarm

- expected count: **dozens to hundreds** of small packs; each ROM profile/recipe
  selects a subset.
- selection = `match` (fingerprint) → packs; no manual enable list needed.
- a new ROM symptom should become a new tiny pack (data only) — if it truly cannot
  be data (needs a syscall emulation change), it belongs in the engine (tawcroot).
