#!/usr/bin/env bash
# Single-command A/B test harness for anYemu rootless instances (build-108+).
# Usage:
#   tools/ab_test.sh [ADB_SERIAL] [INSTANCE_ID]
# Example:
#   tools/ab_test.sh 192.168.1.50:42911 b60697da-f43a-4a46-921f-a5e59ab66846
set -euo pipefail

ADB="${ADB:-$(command -v adb || echo /opt/homebrew/share/android-commandlinetools/platform-tools/adb)}"
DEV="${1:-192.168.1.50:42911}"
PKG="${PKG:-com.hexadecinull.vineos.debug}"
ID="${2:-b60697da-f43a-4a46-921f-a5e59ab66846}"
OUT="/tmp/anymeu-ab-$(date +%Y%m%d-%H%M%S)"
mkdir -p "$OUT"

echo "=== anYemu A/B Test Harness ==="
echo "device=$DEV pkg=$PKG id=$ID out=$OUT"

$ADB -s "$DEV" get-state >/dev/null

LIB="$($ADB -s "$DEV" shell "pm path $PKG | sed 's/^package://;s|/base.apk||'")/lib/arm64/libvine_helper.so"
BASE="/data/user/0/$PKG/files/instances/$ID"

guest_exec() {
  local cmd="$1" timeout_ms="${2:-20000}" b64
  b64="$(printf '%s' "$cmd" | base64 | tr -d '\n\r')"
  $ADB -s "$DEV" shell "run-as $PKG sh -c 'X=\$(echo $b64 | base64 -d); $LIB --send files/rootless.sock exec $ID $timeout_ms sh -c \"\$X\"'"
}

vinefb_hdr() {
  $ADB -s "$DEV" shell "run-as $PKG sh -c 'od -An -tu4 -N 64 files/instances/$ID/shared/vinefb'" | tr -s ' '
}

{
  echo "--- [0] Build & Library Check ---"
  $ADB -s "$DEV" shell "dumpsys package $PKG | grep -E 'versionName|versionCode|lastUpdateTime' | head -5"
  $ADB -s "$DEV" shell "ls -lh \$(dirname \$(pm path $PKG | sed 's/^package://'))/lib/arm64/ | grep -E 'gfxstream|kumquat|vine_vk|vine_gralloc|vine_helper|vine_pulse|vine_wl'"

  echo ""
  echo "--- [1] Instance Status & Mode ---"
  $ADB -s "$DEV" shell "run-as $PKG sh -c '$LIB --send files/rootless.sock status $ID'" || true
  echo "vinefb_header_before:"
  vinefb_hdr || true

  echo ""
  echo "--- [A] Display Path (GPU gfxstream vs CPU wl_shm) ---"
  guest_exec 'for k in ro.hardware.gralloc ro.hardware.egl ro.hardware.vulkan ro.vendor.vine.gpu init.svc.bootanim service.bootanim.exit sys.boot_completed; do echo "$k=$(getprop $k)"; done' || true
  $ADB -s "$DEV" shell "run-as $PKG sh -c 'tail -5 files/instances/$ID/rootless/logs/vine_kumquat.log 2>/dev/null; echo --; tail -5 files/instances/$ID/rootless/logs/vine_wl.log 2>/dev/null'" || true
  $ADB -s "$DEV" exec-out screencap -p > "$OUT/host_before.png" 2>/dev/null || true

  echo ""
  echo "--- [B] Input Path (FIFO reader probe + live tap/key test) ---"
  guest_exec 'ls -la /dev/input/ 2>&1; echo --; dumpsys window 2>/dev/null | grep -E "mCurrentFocus|mFocusedApp" | head -3' || true
  # Test guest-side input delivery directly (note: --send uses id="d", so real app touches exercise cmd_agent send_only path)
  guest_exec 'input tap 437 1217' || true
  sleep 2
  echo "vinefb_header_after_tap:"
  vinefb_hdr || true
  $ADB -s "$DEV" exec-out screencap -p > "$OUT/host_after_tap.png" 2>/dev/null || true
  guest_exec 'logcat -d -t 40 2>/dev/null | grep -iE "InputFlinger|wl_touch|hwcomposer" | tail -10' || true

  echo ""
  echo "--- [C] Audio & Log Spam Check ---"
  $ADB -s "$DEV" shell "run-as $PKG sh -c 'cat files/instances/$ID/rootless/logs/vine_pulse.log 2>/dev/null'" || true
  guest_exec 'pm list packages -d 2>/dev/null | grep -E "phone|telephony" || true; echo --; logcat -d -t 100 2>/dev/null | grep -cE "com\.android\.phone|qti\.phone|listAudioPorts" || true; echo --; getprop init.svc.audioserver' || true
} | tee "$OUT/report.txt"

echo ""
echo "Report saved to $OUT/report.txt"
ls -lh "$OUT"
