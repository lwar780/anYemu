#!/usr/bin/env bash
# Fast tawcroot hot-swap onto a rooted-free Android device via run-as.
# Safe: only replaces files/libtest and restarts the manual helper; never touches files/instances/*.
set -euo pipefail

usage() {
    cat <<'EOF'
Usage: scripts/tawcroot-hotswap.sh <device-serial> <pkg> [--build] [--apk-dir DIR]

Options:
  --build         Build tawcroot locally (aarch64) via tawcroot/build.sh before pushing.
  --apk-dir DIR   Directory containing a downloaded CI artifact (or extracted APK) with libtawcroot.so.
  -h, --help      Show this help message.

Examples:
  scripts/tawcroot-hotswap.sh 12345678 com.hexadecinull.vineos.debug --build
  scripts/tawcroot-hotswap.sh 12345678 com.hexadecinull.vineos.debug --apk-dir ./artifact
EOF
}

if [ $# -lt 2 ]; then
    usage >&2
    exit 1
fi

case "${1:-}" in
    -h|--help) usage; exit 0 ;;
esac

SERIAL="$1"
PKG="$2"
shift 2

DO_BUILD=0
APK_DIR=""

while [ $# -gt 0 ]; do
    case "$1" in
        --build)
            DO_BUILD=1
            shift
            ;;
        --apk-dir)
            if [ $# -lt 2 ]; then
                echo "ERROR: --apk-dir requires a directory argument" >&2
                exit 1
            fi
            APK_DIR="$2"
            shift 2
            ;;
        --apk-dir=*)
            APK_DIR="${1#*=}"
            shift
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            echo "ERROR: unknown option: $1" >&2
            usage >&2
            exit 1
            ;;
    esac
done

if [ "$DO_BUILD" -eq 1 ] && [ -n "$APK_DIR" ]; then
    echo "ERROR: specify either --build or --apk-dir, not both" >&2
    exit 1
fi

if [ "$DO_BUILD" -eq 0 ] && [ -z "$APK_DIR" ]; then
    echo "ERROR: specify either --build or --apk-dir DIR" >&2
    usage >&2
    exit 1
fi

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ADB=(adb -s "$SERIAL")

resolve_ndk() {
    if [ -n "${ANDROID_NDK_HOME:-}" ] && [ -d "$ANDROID_NDK_HOME" ]; then
        echo "$ANDROID_NDK_HOME"
        return 0
    fi
    local candidate_root
    for candidate_root in \
        "/opt/homebrew/share/android-commandlinetools/ndk" \
        "${ANDROID_HOME:-}/ndk" \
        "${ANDROID_SDK_ROOT:-}/ndk" \
        "$HOME/Library/Android/sdk/ndk" \
        "$HOME/Android/Sdk/ndk"
    do
        if [ -n "$candidate_root" ] && [ -d "$candidate_root" ]; then
            local latest
            latest="$(ls -1 "$candidate_root" | sort -V | tail -1)"
            if [ -n "$latest" ] && [ -d "$candidate_root/$latest" ]; then
                echo "$candidate_root/$latest"
                return 0
            fi
        fi
    done
    return 1
}

if [ "$DO_BUILD" -eq 1 ]; then
    if ! ANDROID_NDK_HOME="$(resolve_ndk)"; then
        echo "ERROR: ANDROID_NDK_HOME not set and no NDK found in standard locations." >&2
        exit 1
    fi
    export ANDROID_NDK_HOME
    echo "==> Building tawcroot (aarch64) with NDK: $ANDROID_NDK_HOME"
    bash "$REPO_ROOT/tawcroot/build.sh" --abi=aarch64
    NEW_LIB="$REPO_ROOT/build/tawcroot-aarch64/libtawcroot.so"
else
    if [ ! -d "$APK_DIR" ]; then
        echo "ERROR: --apk-dir does not exist: $APK_DIR" >&2
        exit 1
    fi
    NEW_LIB=""
    for cand in \
        "$APK_DIR/libtawcroot.so" \
        "$APK_DIR/lib/arm64-v8a/libtawcroot.so" \
        "$APK_DIR/lib/arm64/libtawcroot.so" \
        "$APK_DIR/arm64-v8a/libtawcroot.so"
    do
        if [ -f "$cand" ]; then
            NEW_LIB="$cand"
            break
        fi
    done
    if [ -z "$NEW_LIB" ]; then
        NEW_LIB="$(find "$APK_DIR" -maxdepth 4 -type f -name 'libtawcroot.so' -print -quit)"
    fi
fi

if [ -z "$NEW_LIB" ] || [ ! -s "$NEW_LIB" ]; then
    echo "ERROR: could not locate non-empty libtawcroot.so" >&2
    exit 1
fi
echo "==> Using $NEW_LIB ($(ls -lh "$NEW_LIB" | awk '{print $5}'))"

# Resolve the installed APK's native library directory.
PM_LINE="$("${ADB[@]}" shell pm path "$PKG" | tr -d '\r' | grep '^package:' | head -n 1 || true)"
if [ -z "$PM_LINE" ]; then
    echo "ERROR: package '$PKG' not found on device $SERIAL" >&2
    exit 1
fi
APK_PATH="${PM_LINE#package:}"
APP_LIB_DIR="$(dirname "$APK_PATH")/lib/arm64"
echo "==> App lib dir: $APP_LIB_DIR"

TMP_REMOTE="/data/local/tmp/libtawcroot.so.$$"
trap '"${ADB[@]}" shell rm -f "$TMP_REMOTE" >/dev/null 2>&1 || true' EXIT

echo "==> Pushing libtawcroot.so to device"
"${ADB[@]}" push "$NEW_LIB" "$TMP_REMOTE" >/dev/null

echo "==> Staging libs in files/libtest via run-as (instances untouched)"
"${ADB[@]}" shell "run-as '$PKG' sh -c '
    set -eu
    if [ ! -d \"$APP_LIB_DIR\" ]; then
        echo \"ERROR: app lib dir missing: $APP_LIB_DIR\" >&2
        exit 1
    fi
    rm -rf files/libtest
    mkdir -p files/libtest
    cp -f \"$APP_LIB_DIR\"/*.so files/libtest/
    cp -f \"$TMP_REMOTE\" files/libtest/libtawcroot.so
    chmod 0755 files/libtest/libtawcroot.so files/libtest/libvine_helper.so
'"

echo "==> Restarting helper via run-as with FIFO stdin"
"${ADB[@]}" shell "run-as '$PKG' sh -c '
    set -eu
    # Stop any previous manual helper instance listening on files/rootless.sock.
    pkill -f \"files/rootless.sock\" >/dev/null 2>&1 || true
    rm -f files/rootless.sock files/rootless.fifo
    mkfifo files/rootless.fifo
    # Hold FIFO write end open so helper stdin never hits EOF, detached from adb fds.
    nohup sh -c \"tail -f /dev/null > files/rootless.fifo\" </dev/null >/dev/null 2>&1 &
    nohup files/libtest/libvine_helper.so --rootless --base files/instances --debug-socket files/rootless.sock \
        < files/rootless.fifo > files/rootless.log 2>&1 &
    i=0
    while [ \$i -lt 50 ]; do
        if [ -S files/rootless.sock ]; then
            break
        fi
        sleep 0.1
        i=\$((i + 1))
    done
    if [ ! -S files/rootless.sock ]; then
        echo \"ERROR: files/rootless.sock did not appear; tail of files/rootless.log:\" >&2
        tail -n 30 files/rootless.log >&2 || true
        exit 1
    fi
'"

echo "==> Helper status:"
"${ADB[@]}" shell "run-as '$PKG' files/libtest/libvine_helper.so --send files/rootless.sock status" || true

cat <<EOF

Hot-swap complete. Instance images under files/instances/ were not touched.
Logs: adb -s $SERIAL shell run-as $PKG tail -f files/rootless.log
Start: adb -s $SERIAL shell run-as $PKG files/libtest/libvine_helper.so --send files/rootless.sock start <instance-id>
EOF
