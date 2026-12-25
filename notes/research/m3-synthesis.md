# M3 synthesis: make shared invariants reliable before multiplying ROM fixes

## Scope and method

Baseline: `76da0c4`, isolated branch `research/m3-synthesis`. Four m4 audits covered core/cleanup, profiles/patch packs, bridges, and notes/testing; two m4 follow-ups implemented narrowly scoped regressions. I inspected the shared primitives, extraction cache, profile selection and patch application myself. No device or ROM-image benchmarks were available. Findings below distinguish executable reproduction, source evidence and proposals. ResearchGeminiNeon works in `research/m2-synthesis`; we exchanged candidates, challenged the evidence, and agreed the joint list below. Production ownership does not overlap.

## Agreed joint team shortlist

Agreed directly with ResearchGeminiNeon: atomic staging first, shared bridge correctness second, permission-safe cleanup third. Impact × confidence × effort is interpreted as impact × confidence × **implementation ease** (inverse effort); numeric estimates are comparative, not measured. Scope/reach breaks ties and is why a tiny cleanup win does not outrank shared transport correctness.

| Rank | Team item | Owner | Impact / confidence / ease | Evidence and scope |
|---|---|---|---|---|
| 1 | Unique/exclusive atomic publication | ResearchGPTSol (M3) | 5 / 5 / 4 | Independent deterministic symlink red/green plus threaded workload; protects prep, patches, stamps and reports. Commits `4e42965`, `5b4ee41` contain no peer bridge edits. |
| 2 | Shared `vine_bridge` descriptor/framing correctness + orphaned bridge/camera test CI gate | ResearchGeminiNeon (M2) | 5 / 5 / 3 | Source-verified FD error-path leaks, partial stream-header handling and missing ancillary/count checks in `bridge/vine_bridge.cpp:127–170`. Peer commits `b9e7b74` (transport/tests), `5f290dc` (runner/CI, guarded utility-test hook), `4afb5c8` (M2 synthesis). Peer-reported ASan/UBSan baseline: 18 failures + one SEGV; fixed: three suites pass, camera HAL 9/9, total 11.1 s. These are peer measurements, not independently rerun by M3. |
| 3 | Owner-read recursive cleanup + portable utility regressions | ResearchGPTSol (M3) | 4 / 5 / 5 | Independent non-root baseline 7/15 failures; fixed 15/15. Commit `5b4ee41`; no APEX consolidation in this patch. |

Review challenge sent to M2: close only actually received descriptors on errors, do not double-close caller slots, reject count/capacity/truncation before publishing FDs, and preserve SCM_RIGHTS ownership while completing partial headers. An implementation being testable is not equivalent to its tests having passed. Larger shared follow-ups are capability/build-identity plans and transactional phase-observable prep, not additional production churn.

M2's final handoff reports all three review challenges addressed: received descriptors staged locally until validation, ancillary/count/capacity checks before publication, and fragmented-header completion retaining first-read SCM_RIGHTS. Its CI gate includes a guarded hook for M3's utility runner, so the branches compose without duplicate code ownership. The joint ordering remains unchanged.

## Ranked top two implementation candidates

Scores are comparative judgments, not benchmark data. Impact and confidence use 1–5; effort uses 1–5 where lower is better; priority = impact × confidence / effort.

| Rank | Candidate | Impact | Confidence | Effort | Priority | Why it compounds |
|---|---|---:|---:|---:|---:|---|
| 1 | Exclusive, unique temporary files in `write_file_atomic` | 5 | 5 | 2 | 12.5 | One primitive protects generated init files, binary patches, extraction stamps and diagnostic reports; fixes corruption before adding concurrency. |
| 2 | Owner-read permission in recursive cleanup | 4 | 5 | 1 | 20 | A smaller reach than #1 but exceptionally cheap: unreadable extracted directories no longer block rootfs rebuild/reclaim. |

Rank weighs total reach as well as the ratio: cleanup has the best cheap-win score; atomic writing has the larger shared correctness surface. These are the only production changes proposed for this branch.

### 1. Atomic writer: atomic publication requires isolated staging

Original `app/src/main/cpp/utils/vine_utils.cpp:111–127` builds `<path>.tmp.<pid>` and opens it with `O_CREAT|O_TRUNC`. A stale symlink at that predictable name redirects the write and truncates a different file before rename. Same-process concurrent calls also share the staging inode/name: one can rename/unlink another's staging file, fail spuriously, or write through the inode already published by the other. This is a real invariant violation independent of whether today's prep is parallel.

Design: exclusive random same-directory staging via `mkstemp`, checked close-on-exec setup, checked permission setting and close, then rename; remove only this call's staging file on failure. Preserve the public interface and requested mode. This provides atomic publication, **not power-loss durability**: no fsync contract is added. It does not protect an attacker-controlled parent directory or implement multi-file transactions.

Leverage paths: `rootless/rootless_prep.cpp:54–57` (`write_mode`), `:831–876` (extraction stamp), `:2059` (applied-property report); `rootless/rootless_patchpacks.cpp:783–802` (backup and patched bytes). Unique staging is a prerequisite, not a justification, for parallel prep.

Regression contract: a precreated legacy-temp symlink must not alter an external sentinel; concurrent same-path writes must all succeed and publish one whole payload; requested modes must survive a restrictive umask; failed rename must preserve the destination and clean the newly created temp.

### 2. Cleanup: directories need R as well as W/X

Original `utils/vine_utils.cpp:203–240` uses lstat, does not traverse symlinks, and avoids crossing devices. The recent `0d9ca3e` fix adds owner W/X before recursion, but `opendir` still needs owner R. A populated `0311` directory remains unreadable to its owner. This blocks `rootless_prep.cpp:48–51` / `:835–841`, where extraction replaces old rootfs/store trees.

Design: add `S_IRUSR` to the existing owner permission repair. Keep the existing non-following and device-boundary semantics. Test as non-root: root privileges mask this failure. Cover `0555` (previous bug), `0311`, `0000`, clear-directory root retention, missing paths and external symlink survival. Descriptor-relative race hardening and readdir-error handling are separate work, not claims of this patch.

## The four compounding directions

### A. One filesystem contract, fewer duplicated cleanup/install routines

The two fixes are the first small installment. `rootless/apex_flatten.cpp:224–237` still has a local `rm_rf` without the shared chmod or device-boundary guard; `flatten_one` uses it when replacing an APEX destination. A read-only populated destination is a plausible failure, but actual ROM reachability was **not** demonstrated. Likewise `rootless_prep.cpp:60–67` stages copies at fixed `<dst>.tmp`. Consolidate these only with call-site regressions and explicit mount/symlink semantics. Replacing duplicates blindly can change behavior; the principle is shared verified contracts, not merely fewer lines.

### B. Transactional, observable prep before aggressive caching/parallelism

`rootless_prep.cpp:38–45` fingerprints each image by name, size and second-resolution mtime plus a stamp version. `extract_rootfs` accepts a stamp match whenever rootfs is a directory, otherwise deletes/rebuilds rootfs/store and writes the stamp last (`:831–876`). Same-size replacements preserving mtime can evade invalidation. Extraction's completion stamp does not certify the later mutations in `prepare_rootfs` (`:1443` onward).

Next design: retain an image content identity from packaging/import, record extraction and preparation as separate generations, and stage a new generation before publishing a ready marker. Include profile/pack/helper versions in the preparation identity. Record per-phase monotonic duration, bytes/files processed, cache-hit reason and failure phase. Preserve `/data` independently, as the existing comment at `:838` requires. Avoid hashing entire multi-GB images every launch; compute identity once at import with a clear trust boundary. First measure cold extraction, warm prep, APEX flatten and patching; only then parallelize independent phases under explicit dependency edges.

Expected benefit is fewer ambiguous retries and targeted iteration; **no startup speedup is claimed here**. A preparatory failure midway is a hypothesis requiring an idempotence/fault-injection audit, not a proven cache-corruption incident.

### C. Capabilities × build identity, not an expanding OEM switch

Measured configuration footprint: `strategies/rom-profiles.json` is version 2 with seven named profiles (`default`, Nothing, ColorOS, OneUI, OriginOS, DerpFest, RisingOS); `strategies/patch-packs/` has 38 JSON packs containing 38 patches. OOS11 is handled in several prep paths rather than a named profile. For example separate `product`, `system_ext`, `odm` extraction in `rootless_prep.cpp:853–875` is generic partition handling, not an OOS-only mechanism.

`rootless_profile.cpp:316–355` matches substrings across guest build-property text and selects the first matching profile in the parsed object iteration, then layers default/selected/debug settings. This makes overlapping identity matches less explicit than a typed capability decision. `rootless_patchpacks.cpp:448–495` already validates schema, ID and version; `:765–802` checks bounds, already-present replacements and expected bytes before writes. Those safeguards are valuable and should survive a redesign.

Next design: compile a small plan from guest capabilities (API/VNDK, architecture, partition layout, present services/features, available HAL adapters), explicit OEM deltas, and build-specific binary identities. Shared feature/service compatibility policy can cover DerpFest/RisingOS Bluetooth failures without inventing another OEM branch. Generic tethering packs already show cross-ROM reuse; do not generalize offsets just because filenames or symptoms match. Require binary build ID/hash plus expected-byte preconditions for offset patches. Separate required patches from optional skips; publish which capability and evidence selected each action. Add ambiguity/conflict diagnostics and deterministic precedence.

For swarming, the exchange unit should be a tiny proposal with reproduction, target evidence, precondition, operation, expected outcome, rollback and confidence. Contributions do not become trusted runtime packs automatically. A host fixture matrix must exercise overlapping matches, unsupported builds, repeat application, wrong bytes, multiple patches to one file and overlay precedence. Signed provenance is useful but not a substitute for executable preconditions.

### D. Bridges need symmetric bounded protocol contracts

`helper/agent_link.cpp:47–90` already caps query replies (8 MiB), bounds waits and closes a connection after partial line sends rather than continuing a corrupted stream. Treat this as a contract to share across both sides, not permission to remove defensive checks. Audit whether every peer has compatible framing, maximum sizes, deadlines, cancellation and reconnect behavior. A protocol test matrix should inject partial reads/writes, oversized replies, peer death and reconnect; camera/display/audio lifecycle decisions should be tested as distributed state, not isolated happy-path calls.
Concrete source evidence: `bridge/vine_bridge.cpp:141–147` returns on short/bad headers before harvesting/closing SCM_RIGHTS descriptors; `:158–170` can reject an oversized payload without draining the stream or completing FD ownership cleanup. It also does not validate `MSG_CTRUNC` or received count against `hdr->fd_count`. M2 owns this fix and its test gate, avoiding duplicate implementations here. `AgentLink::request` starts its deadline **after** blocking send (`helper/agent_link.cpp:60–65`), so its reply timeout is not an end-to-end request timeout. This remains an unimplemented, source-grounded follow-up; a stalled-send repro attempted by m4 did not complete.


A high-value structural outcome is a common connection state machine with bounded queues and explicit ownership/cancellation, while keeping backend-specific payloads. Do not introduce a broad transport rewrite until a concrete failure and measurable benefit justify it.

## Notes as experiments, not folklore

`continue.md` documents manual boot-monitor reset, a netd restart investigation, and pending device verification; `notes/oneui95-bringup.md` documents an init `class_start core`/control-message queue stall. These are promising leads, but notes age and must be compared with current prep behavior before coding. The multiplier is converting each manual recipe into a versioned fixture/experiment with captured target identity and an explicit stop condition. Queue congestion may need a structural backpressure fix rather than one more property patch. A generic netd workaround cannot be declared successful from one OEM's boot alone.

## Verification and measurements

- Baseline native rootless runner: `sh app/src/main/cpp/tests/native/run_rootless_tests.sh` fails on macOS at Linux-only `SOCK_CLOEXEC` and `sys/prctl.h` dependencies. Docker CLI exists but no daemon is available. This is an environment limitation, not a newly introduced regression; Linux CI/device validation remains necessary.
- Independently rerun portable suites at integration: `run_display_tests.sh`, 26 + 18 checks with zero failures; `rom/agent/test/run_tests.sh`, 41 checks with zero failures. Both exit 0.
- Independently compiled both new tests against unchanged `76da0c4` utils under ASan/UBSan, non-root: atomic test exits 1 (external sentinel clobbered and concurrent writers fail); cleanup exits 1 (15 checks, 7 failed across unreadable tree/clear-directory cases).
- Fixed `sh app/src/main/cpp/tests/native/run_utils_tests.sh` exits 0 under ASan/UBSan: atomic checks pass, cleanup 15 checks/0 failed. Timed compile + execution: real 4.76 s, user 2.45 s, sys 0.86 s. Atomic stress runs 8 threads × 40 writes × 64 KiB, and checks complete final contents, mode under umask 0077 and staging cleanup. This is a regression workload, **not a performance benchmark**.
- Implementation commits: `4e42965` (exclusive unique atomic staging + standalone tests), `5b4ee41` (owner-read cleanup + regression integration). `git diff --check` passes.
- No memory, boot-latency or real-ROM performance measurement is claimed. Scores above estimate leverage, not speed.

## Open questions / next experiments

1. Run the native rootless suite in the project's Linux CI image and exercise unreadable-tree cleanup on an Android app UID; test root would hide the defect.
2. What are actual cold/warm prep phase costs and cache-hit ratios? Does packaging already supply a trustworthy digest that can replace size/mtime cache identity?
3. Are the profile matches mutually exclusive in practice? Which generic tethering patches target identical binary builds, and which only share symptoms?
4. Does APEX replacement reach the duplicate cleanup on shipped ROMs? Add an integration fixture before consolidation.
5. Do all bridges enforce the same deadline/size/lifecycle rules, and can cancellation unwind without leaving guest services waiting?
6. How many manual notes describe defects already fixed upstream/current prep? Capture build identity and repeatable experiments before promoting them into policy.
