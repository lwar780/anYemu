# Epoch autoresearch snapshot — 2026-12-25

Evidence-backed improvement snapshot for the next anYemu epoch. Every claim below is
backed by a file:line or by tool output. Produced with `python3 tools/autoresearch.py`
(HEAD `be0e3bf docs: architecture horizon for epoch N+1`). The tool's root-level
`research-report.md` / `research-report.json` were quoted here and then deleted.

## 1. Tool run (honest result)

`python3 tools/autoresearch.py` → exit 0, stdout `{"boxes": 7, "discoveryQueries": 4}`
(8.3 s wall). `tools/autoresearch.py:1-152` iterates `boxes/*.box.json` (`research.rss`,
`include`) plus WayDroid OTA, 3 upstream repos and 4 discovery queries.

Feed facts from that run (`research-report.json`):

- RSS resolved: `coloros17`, `crdroid938`, `nothingos16`, `oneui` (entries Sep–Dec 2026).
- No feed/latest: `oneui95` (HF ShortGSI img), `oxygenos11` (`configuredSource: None`).
- WayDroid OTA: system `lineage-20.0-20260927-VANILLA`, vendor `lineage-20.0-20261022-MAINLINE`.
- `waydroid/waydroid` latest release `1.6.3` (2026-05-28); ATV build `20261017` =
  LineageOS 24.0 / Android 17 QPR0.
- Discovery hit: `shxd0ww/C17VM` (only new upstream signal; low value, not adopted).

## 2. Coverage

Read: `notes/research/android-versions-aosp-survey.md` (169 lines),
`notes/research/m2-synthesis.md` (81), `notes/research/m3-synthesis.md` (100),
`notes/patch-pack-taxonomy.md` (51), `docs/patch-packs.md` (293, incl. §v2 gaps and
Signing), `docs/architecture-horizon.md` (200), plus live code in `app/src/main/cpp`,
`tawcroot/src`, `.github/workflows`. Owned: only this file. No code edited;
`docs/architecture-horizon.md`, `tawcroot`, `app/src` untouched.

## 3. Claims (each with evidence)

1. **Pack integrity is declared but not enforced.** `docs/patch-packs.md:286-292`
   states `signature` is "reserved for future detached signing … the loader currently
   records it without enforcing verification"; a key scan of all 39 packs in
   `strategies/patch-packs/*.json` returns exactly `{schema, id, name, description,
   version, match, patches}` — no `sha256`, no provenance/source URL, no `notes`.
   `tools/patchpack_validate.py:31-44` allow-lists the same v1 keys only.
2. **Hardcoded patches still shadow the swarm.** `docs/patch-packs.md:255-259` records
   duplicate `patch_at` calls for OriginOS 16 + generic tethering; confirmed live at
   `app/src/main/cpp/rootless/rootless_prep.cpp:2490-2571` (libbinder `0x96254/0x96258`
   double-expect, netd `0x57a2c/0x57a74`). Two sources of truth for the same fact.
3. **Version-window ROM breadth is missing.** `notes/patch-pack-taxonomy.md:37-43`
   defines `android11-`…`android17-` generic scopes, but `ls strategies/patch-packs |
   grep -c "^android"` → **0**; all 15 generic packs are `generic-tethering-*`
   (one subsystem). `docs/architecture-horizon.md` §2.2 lists Android 11 `vold` stub as
   an open ROM quirk (`vold` appears only in `tawcroot/src/syscalls_fs.c`,
   `syscalls_socket.c`), so A11 has no pack coverage.
4. **Doc drift in the swarm count.** `docs/patch-packs.md:199` says "Current bundled
   swarm (38 atomic patches)"; the directory holds 39 pack files.
5. **CI protects only one test lane.** `.github/workflows/build-wayondroid.yml:147-150`
   runs `run_rootless_tests.sh`, `run_bridge_camera_tests.sh` and (conditionally)
   `run_utils_tests.sh`. `.github/workflows/tawcroot.yml` is 49 lines and contains
   **zero** test steps (build + artifact upload only) — matching
   `notes/research/m2-synthesis.md` §3.2 ("runs zero unit/hosted tests").
6. **Performance pillar is implemented but unmeasured in-repo.** `gpu_presenter.cpp:28`
   bounds the previous release-fence wait (`kReleaseFenceWaitMs = 100`) and `:90` logs
   the timeout; memory accounting lives in `rootless_instance.cpp` / `rootless_prep.cpp`
   (lmkd/Pss references). Horizon §2.1 demands a before/after number per change; no
   such number is committed here.

## 4. Ranked proposals (Impact / Confidence / Effort, 1–5; lower effort better)

| # | Proposal | I | C | E | Evidence |
|---:|---|---:|---:|---:|---|
| 1 | Add optional `sha256` post-apply digest + `rolled-back` reporting to loader and validator (schema 1, additive) | 5 | 4 | 2 | C1, `docs/patch-packs.md:260-269` |
| 2 | Delete duplicate C++ `patch_at` blocks now covered by packs (single source of truth) | 4 | 5 | 2 | C2 |
| 3 | Author 3–5 `android11-`/`android17-` generic micro-packs (netd/init/linkerconfig; A11 `vold` stub path) | 4 | 3 | 3 | C3, taxonomy §Version families |
| 4 | Add a `tawcroot/tests` step to `tawcroot.yml` (hosted tests on ubuntu runner) | 4 | 4 | 2 | C5, m2-synthesis §3.2 |
| 5 | Record before/after boot & RSS numbers for the memory pillar in the commit + note | 3 | 3 | 2 | C6, horizon §2.1 guardrail |
| 6 | Reconcile the bundled-swarm count with the directory (38 vs 39) | 1 | 5 | 1 | C4 |

Proposal 1 first: it is additive, keeps schema `1`, and closes the only security gap
named in both `docs/patch-packs.md:286-292` and `docs/architecture-horizon.md` §2.3.
Proposals 2–4 are the cheapest way to make the swarm the single fix path.

## 5. Skill gaps (`~/.omp/agent/managed-skills`, 23 `anymeu-*`)

Installed coverage is ROM bring-up, camera, CI/build, userdata reclaim, golden gate.
Missing (≥2, with justification):

- **`anymeu-patch-pack-authoring`** — no skill covers pack authorship despite the
  strict taxonomy (`notes/patch-pack-taxonomy.md`, one fact per pack, exact `expect`,
  reversible backups) and the v2 gap list (`docs/patch-packs.md:260-269`). Proposals 1
  and 3 depend on it.
- **`anymeu-android11-rootless`** — survey spans A11–A17 (`notes/research/
  android-versions-aosp-survey.md:21-33`), but every installed skill names Android
  16/17 ROMs; A11 needs a `vold` stub and has zero packs (C3).
- (also missing) **`anymeu-memory-frame-perf`** — the memory/frame pillar has no
  measurement procedure, so its guardrail (before/after numbers) is unverifiable (C6).

## 6. Follow-up

Next epoch should take proposals 1, 2 and 4 together (integrity → dedup → CI gate),
then propose the A11 generic packs. Re-run `tools/autoresearch.py` at the next epoch
boundary; today's feeds surfaced no actionable ROM change beyond ATV Android 17 QPR0.