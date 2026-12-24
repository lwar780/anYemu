#!/usr/bin/env sh
# Single-command bounded diagnostic probe for anYemu rootless instances.
# Usage:
#   ADB=/path/to/adb tools/probe.sh [DEVICE_SERIAL] [INSTANCE_ID]
# Env overrides:
#   ADB     path to adb binary
#   ADB_DEV default device serial (192.168.1.50:44931)
#   PKG     host app package (com.hexadecinull.vineos.debug)
set -eu

ADB="${ADB:-$(command -v adb 2>/dev/null || echo /opt/homebrew/share/android-commandlinetools/platform-tools/adb)}"
DEV="${1:-${ADB_DEV:-192.168.1.50:44931}}"
PKG="${PKG:-com.hexadecinull.vineos.debug}"
ID="${2:-11111111-2222-4333-8444-555555555555}"
SHOT="${PROBE_SCREENSHOT:-/tmp/anymeu_probe.png}"
ADB_TIMEOUT=10
GUEST_TIMEOUT_MS=8000

run_t() {
  if command -v timeout >/dev/null 2>&1; then
    timeout "$ADB_TIMEOUT" "$@"
  elif command -v gtimeout >/dev/null 2>&1; then
    gtimeout "$ADB_TIMEOUT" "$@"
  else
    "$@"
  fi
}

adb_cmd() {
  run_t "$ADB" -s "$DEV" "$@"
}

echo "=== anYemu Probe ==="
echo "adb=$ADB dev=$DEV pkg=$PKG id=$ID"

echo ""
echo "--- [1] Device List ---"
run_t "$ADB" devices -l 2>&1 || true

if ! adb_cmd get-state >/dev/null 2>&1; then
  echo "ERROR: device $DEV unreachable (or timed out after ${ADB_TIMEOUT}s)"
  exit 1
fi

echo ""
echo "--- [2] App PID ---"
adb_cmd shell "pidof $PKG || echo NOT_RUNNING" 2>&1 || true

NATIVE_LIB="$(adb_cmd shell "pm path $PKG 2>/dev/null | head -n 1 | sed 's/^package://;s|/base.apk||'" 2>/dev/null | tr -d '\r' || true)"
HELPER="${NATIVE_LIB}/lib/arm64/libvine_helper.so"

echo ""
echo "--- [3] Helper Status ---"
if [ -z "$NATIVE_LIB" ]; then
  echo "ERROR: could not resolve pm path for $PKG"
else
  echo "helper=$HELPER"
  adb_cmd shell "run-as $PKG $HELPER --send files/rootless.sock status $ID" 2>&1 || true
fi

guest_exec() {
  _cmd="$1"
  if [ -z "$NATIVE_LIB" ]; then
    echo "(skipped: no helper path)"
    return 0
  fi
  adb_cmd shell "run-as $PKG $HELPER --send files/rootless.sock exec $ID $GUEST_TIMEOUT_MS sh -c '$_cmd'" 2>&1 || true
}

echo ""
echo "--- [4] Guest Boot / SurfaceFlinger Props ---"
guest_exec 'for k in sys.boot_completed init.svc.bootanim service.bootanim.exit init.svc.surfaceflinger init.svc.zygote init.svc.system_server ro.hardware.gralloc ro.hardware.egl ro.hardware.vulkan ro.build.display.id; do echo "$k=$(getprop $k)"; done'

echo ""
echo "--- [5] mCurrentFocus ---"
guest_exec 'dumpsys window 2>/dev/null | grep -E "mCurrentFocus|mFocusedApp" | head -n 4'

echo ""
echo "--- [6] Last 5 Dropbox Crash Files ---"
adb_cmd shell "run-as $PKG sh -c '
DIR=files/instances/$ID/rootless/data/system/dropbox
if [ ! -d \"\$DIR\" ]; then
  echo \"(missing: \$DIR)\"
  exit 0
fi
FILES=\$(ls -1t \"\$DIR\" 2>/dev/null | grep -iE \"crash|anr\" | head -n 5)
if [ -z \"\$FILES\" ]; then
  echo \"(none)\"
  exit 0
fi
for f in \$FILES; do
  P=\"\$DIR/\$f\"
  case \"\$f\" in
    *.gz) CONTENT=\$(gzip -dc \"\$P\" 2>/dev/null) ;;
    *)    CONTENT=\$(cat \"\$P\" 2>/dev/null) ;;
  esac
  PROC=\$(printf \"%s\n\" \"\$CONTENT\" | grep -m1 \"^Process:\" || true)
  EXC=\$(printf \"%s\n\" \"\$CONTENT\" | grep -m1 -E \"Exception|Error|FATAL|Caused by\" || true)
  echo \"FILE: \$f\"
  echo \"  \${PROC:-Process: (unknown)}\"
  echo \"  EXC: \${EXC:-(none)}\"
done
'" 2>&1 || true

echo ""
echo "--- [7] Last 5 Tombstones ---"
adb_cmd shell "run-as $PKG sh -c '
DIR=files/instances/$ID/rootless/data/tombstones
if [ ! -d \"\$DIR\" ]; then
  echo \"(missing: \$DIR)\"
  exit 0
fi
FILES=\$(ls -1t \"\$DIR\"/tombstone_* 2>/dev/null | grep -v \"\.pb\$\" | head -n 5)
if [ -z \"\$FILES\" ]; then
  echo \"(none)\"
  exit 0
fi
for p in \$FILES; do
  f=\$(basename \"\$p\")
  CMD=\$(grep -m1 \"^Cmdline:\" \"\$p\" 2>/dev/null || true)
  echo \"FILE: \$f\"
  echo \"  \${CMD:-Cmdline: (unknown)}\"
  grep -E \"^ *#0[01] \" \"\$p\" 2>/dev/null | head -n 2 | sed \"s/^/  /\" || true
done
'" 2>&1 || true

echo ""
echo "--- [8] Screenshot ---"
if adb_cmd exec-out screencap -p > "$SHOT" 2>/dev/null && [ -s "$SHOT" ]; then
  echo "saved=$SHOT ($(wc -c < "$SHOT" | tr -d ' ') bytes)"
else
  rm -f "$SHOT"
  echo "WARNING: failed to capture screenshot to $SHOT"
fi
