# Shared Base Rootfs + Per-Instance Overlay (App Integration)

This documents how the app wires `tawcroot --overlay <dir>` (see
`tawcroot/docs/overlay-rootfs.md`) into the rootless instance lifecycle.

## Directory Layout

Previously, every instance extracted and patched its own full copy of the ROM
at `<instance>/rootless/rootfs`.

Now, the rootfs is split into a **shared content-addressed read-only base** and
a small **per-instance writable copy-on-write overlay**:

```
<files>/
├── rootfs-base/
│   ├── <base_key>.lock                # flock serializing concurrent base builds
│   └── <base_key>/
│       ├── rootfs/                    # extracted + statically patched ROM (read-only after build)
│       ├── owners                     # base ownership table produced by vine_ext4_extract + apex_flatten
│       ├── extract.stamp              # image stamp (written only by standalone extract_rootfs)
│       └── rootfs.stamp               # holds <base_key>; written atomically after extract + base patches succeed
└── instances/
    └── <id>/
        ├── system.img, vendor.img, ...
        └── rootless/
            ├── overlay/               # per-instance writable CoW overlay (replaces rootfs/)
            ├── tawcroot/              # per-instance link store, owners, mounts, cgroup (<overlay>/../tawcroot)
            ├── data/                  # guest /data (preserved across base rebuilds & migration)
            ├── rootfs.stamp           # holds the <base_key> that overlay/ and tawcroot/ were seeded from
            ├── binderfs/, run/, logs/, input/, battery/
            └── ...
```

If an instance path is not directly under a directory named `instances`,
`base_root` defaults to `<dirname(instance)>/rootfs-base` so host tests and
custom layouts still keep the base outside the instance directory.

## Content-Addressed Base Key

`compute_base_key(layout, opts)` computes a 64-character hex SHA-256 over:

- `kStampVersion` (`"vine-rootfs 4-overlay"`)
- Present ROM images (`system.img`, `vendor.img`, `product.img`,
  `system_ext.img`, `odm.img`): name, file size, mtime, and sampled content
  (first 1 MB + middle 1 MB + last 1 MB)
- `PrepOptions::host_has_32bit`
- `PrepOptions::rom_profiles_path` content (if present)
- `<instance>/debug/rom-profile.json` content (if present)
- `<instance>/debug/experimental_hals` existence
- `<instance>/debug/FossBrowser.apk` sampled content (if present)
- `PrepOptions::patch_packs_bundled_path` and `patch_packs_user_path` entry
  metadata (names, sizes, mtimes)
- `PrepOptions::lib_dir` shim metadata (`libvine_*`, `libwaydroid_*`,
  `libcryptfs_hw.so`)

Per-instance settings (`dpi`, `ram_mb`, `gpu`, `<instance>/props.json`) are
**intentionally excluded** from the base key so multiple instances with
different DPI, RAM budget, GPU mode, or user props share the same base rootfs.

## Base vs. Overlay vs. `/data`

| Layer | Contents | Written when |
| --- | --- | --- |
| **Shared base** (`<base_key>/rootfs`) | Extracted ext4 images, relativized symlinks, flattened APEX files, `strip_reboot_on_failure`, static `libvine_*` / `libwaydroid_*` shims, 32-bit service/HAL stripping, ROM profile init-wait strips, strategy patch packs, audio effects configs, bundled FossBrowser | Once per unique `<base_key>`, serialized by `<base_key>.lock`. Never modified after `<base_key>/rootfs.stamp` is written. |
| **Per-instance overlay** (`<instance>/rootless/overlay`) | `dev/kmsg`, `dev/loop-control`, `product/etc/init/vine-rootless.rc` (or `system/product/...`), `vendor/waydroid.prop`, spliced `vendor/build.prop` marker block, GPU shims (`vulkan.gfxstream.so`, `gralloc.vine.so`) when `gpu=true`, `<instance>/debug/overlay/**`, and all runtime guest writes | Every boot (prep writes) and during guest execution (`tawcroot --overlay`). |
| **Instance store** (`<instance>/rootless/tawcroot`) | Ownership table (`owners`, seeded from base `<base_key>/owners`), hardlink store, per-session mount/cgroup/uts/ids files | Seeded when overlay is created/reset; session files cleared each boot. |
| **Guest data** (`<instance>/rootless/data`) | User apps & data, `appops.xml`, `locksettings.db` / `spblob` reset check, `misc/vine_factory` debug APKs, `keep_guest_awake`, ColorOS boot monitor reset | Preserved across base rebuilds and migrations. |

## Launching `tawcroot`

`Instance::start()` computes `base_key` and calls `set_base_rootfs(layout_, key)`
**before** `fork()` so both parent and prep child agree on `layout_.rootfs`
(the base path) and `layout_.overlay`.

Both `launch_init()` and `exec_argv()` invoke `libtawcroot.so` with:

```
libtawcroot.so -r <base_rootfs> --overlay <instance>/rootless/overlay ...
```

Because `tawcroot` derives the per-instance store directory from
`<overlay>/../tawcroot`, the existing `layout_.store` path requires no change.

Host-side reads that observe runtime or per-instance files check the overlay
first and fall back to the base:

- `Instance::diagnostics()`: `<overlay>/dev/kmsg`, fallback `<base>/dev/kmsg`
- `rootless_server.cpp` touch FIFO probe: `<overlay>/dev/input/wl_touch_events`,
  fallback `<base>/dev/input/wl_touch_events`
- Post-boot `build.prop` read for profile package disables: `<overlay><prop_file>`,
  fallback `<base><prop_file>`
- `apply_debug_overlay()`: copies `<instance>/debug/overlay/**` into
  `<overlay>`, never into the shared base.

## Invalidation, Migration, and Backward Compatibility

- **Missing base**: Built automatically on first boot under
  `<base_key>.lock`. Not `chmod 555`'d so the app can delete stale bases when
  reclaiming storage; immutability is enforced by never writing to a base once
  `<base_key>/rootfs.stamp` matches.
- **Image or base-input change**: Produces a new `<base_key>`. The instance's
  `<instance>/rootless/rootfs.stamp` no longer matches, so its `overlay/` and
  `tawcroot/` are wiped and re-seeded with the new base's `owners` table (per
  `tawcroot/docs/overlay-rootfs.md`: rebuilt base requires empty overlays).
  `/data` is preserved.
- **Missing overlay**: Recreated and re-seeded automatically from the base's
  `owners` table.
- **Legacy `<instance>/rootless/rootfs`**: Deleted automatically during
  `prepare_instance_overlay()` since it is rebuildable; `<instance>/rootless/data`
  is untouched.

## Left to Verify on Device

1. First boot with a ROM creates `<files>/rootfs-base/<key>/{rootfs,owners,rootfs.stamp}`
   and `<instance>/rootless/overlay`, and boots to the launcher cleanly.
2. Second instance created from the same ROM reuses the existing
   `<files>/rootfs-base/<key>/rootfs` (skips extraction and base patching) and
   gets its own independent `overlay/` and `data/`.
3. Changing DPI, RAM budget, or GPU mode on an instance does **not** rebuild the
   shared base and takes effect on the next boot via `overlay/`.
4. Upgrading an existing instance that has legacy `<instance>/rootless/rootfs`
   removes the old dir, preserves `/data`, and boots with `--overlay`.
5. `git status` / `ls` confirms base files' mtimes do not change across guest
   boots, app installs, or `debug/overlay` pushes.
6. Confirm host-side `wl_touch_events` FIFO probe and `kmsg` diagnostics work
   from `overlay/`.
