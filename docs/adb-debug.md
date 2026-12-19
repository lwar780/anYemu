# ADB debug knobs (debuggable builds)

The debug APK exposes per-instance debug hooks under
`files/instances/<id>/debug/` inside the app sandbox. They are read at every
boot (`Instance::launch_init`) and let you iterate without rebuilding the APK.

Use `run-as` with the debug package (`com.hexadecinull.vineos.debug`):

```bash
PKG=com.hexadecinull.vineos.debug
ID=4b2192b6-d5b7-45a4-b7de-9054d8a71486   # files/instances/<id>
run() { adb shell "run-as $PKG sh -c '$*'"; }
run "mkdir -p files/instances/$ID/debug"

# push a local file into the instance debug dir
adb push local.sh /data/local/tmp/x
run "cat /data/local/tmp/x > files/instances/$ID/debug/preboot.sh"
```

## Files

| File | Effect |
|---|---|
| `overlay/` | Directory tree copied over the extracted rootfs before boot (e.g. `debug/overlay/system/bin/init`, `debug/overlay/system/etc/init/hw/init.rc`, `debug/overlay/vendor/build.prop`). Fastest way to push a patched binary or config without rebuilding. |
| `preboot.sh` | Shell hook run as the app user (busybox/toybox `sh`) before guest init. Env: `INSTANCE`, `WORK`, `ROOTFS`. Output goes to `rootless/logs/preboot.log`. Non-zero exit aborts boot and shows the error. |
| `init_cmd` | Whitespace-separated guest command + args. Default: `/system/bin/init second_stage`. Useful: `/system/bin/sh -c '...'`. |
| `tawcroot_args` | Extra `libtawcroot.so` flags inserted before `-b`/`--`. |
| `extra_binds` | One `src:dst[:ro]` bind per line, added with `-b`. |
| `env` | One `NAME=VALUE` per line, merged into the guest environment. |

Example `preboot.sh` to inspect/patch the extracted rootfs:

```sh
#!/system/bin/sh
set -e
echo "preboot on $INSTANCE" >&2
ls -l "$ROOTFS/system/bin/init" >&2
# e.g. copy a patched init.rc
# cp /data/local/tmp/init.rc "$ROOTFS/system/etc/init/hw/init.rc" 2>/dev/null || true
```

`/data/local/tmp` is not visible inside the app sandbox by default; use
`run-as ... cat /data/local/tmp/file > files/instances/$ID/debug/...` from the
host shell, or embed the file in `preboot.sh`.

## Reading logs

```bash
run "cat files/instances/$ID/rootless/logs/init.log"
run "cat files/instances/$ID/rootless/logs/preboot.log"
run "tr '\0' '\n' < files/instances/$ID/rootless/rootfs/dev/kmsg | tail -60"
```

Other logs in `rootless/logs/`: `prepare.log`, `binderd.log`, `vine_wl.log`,
`vine_pulse.log`, `vine_kumquat.log`.
