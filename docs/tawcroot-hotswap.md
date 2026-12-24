# tawcroot Fast Hot-Swap

Rebuild and deploy `libtawcroot.so` without running Gradle, downloading a full APK, or reinstalling the app.

## 1. Local build (fastest)

Requires `ANDROID_NDK_HOME` (auto-detected if installed at `/opt/homebrew/share/android-commandlinetools/ndk/<ver>` or `$ANDROID_HOME/ndk/<ver>`).

```bash
scripts/tawcroot-hotswap.sh <device-serial> com.hexadecinull.vineos.debug --build
```

This runs `tawcroot/build.sh --abi=aarch64`, copies the app's native libs into `files/libtest`, overwrites `libtawcroot.so`, restarts the helper with a FIFO-backed stdin, and prints `status`.

## 2. CI artifact path

Push changes under `tawcroot/**` (or manually dispatch `.github/workflows/tawcroot.yml`). That workflow only builds `libtawcroot.so` for `aarch64` and uploads artifact `libtawcroot-aarch64` (no Gradle, no APK).

```bash
gh run download --name libtawcroot-aarch64 --dir /tmp/tawcroot-ci
scripts/tawcroot-hotswap.sh <device-serial> com.hexadecinull.vineos.debug --apk-dir /tmp/tawcroot-ci
```

`--apk-dir` accepts a directory containing `libtawcroot.so` directly or under `lib/arm64-v8a/` / `lib/arm64/` / `arm64-v8a/`.

## 3. Start an instance & run guest shell commands

Start an existing instance and check status:

```bash
PKG=com.hexadecinull.vineos.debug
adb -s <serial> shell run-as $PKG files/libtest/libvine_helper.so --send files/rootless.sock start <instance-id>
adb -s <serial> shell run-as $PKG files/libtest/libvine_helper.so --send files/rootless.sock status
```

Execute a script inside the guest by writing it under `files/instances/<id>/rootless/run/`:

```bash
adb -s <serial> shell run-as $PKG sh -c \
  'cat > files/instances/<instance-id>/rootless/run/gx_01.sh << "SH"
uname -a
id
SH
chmod +x files/instances/<instance-id>/rootless/run/gx_01.sh'

adb -s <serial> shell run-as $PKG files/libtest/libvine_helper.so \
  --send files/rootless.sock exec <instance-id> 15000 sh /run/user/1000/gx_01.sh
```

## Notes

- Instance images under `files/instances/` are never modified or deleted by `tawcroot-hotswap.sh`.
- Helper output is logged to `files/rootless.log`:
  ```bash
  adb -s <serial> shell run-as $PKG tail -f files/rootless.log
  ```
- Because Android apps cannot `exec` from app-private storage, the helper runs via `run-as` using the staged libs in `files/libtest/`.
