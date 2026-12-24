#!/usr/bin/env bash
# Decides whether a booted guest is good enough to call a build golden.
# Every check is measured in the running guest; exit status is the number of
# failed checks.
#
# Usage: DEV=ip:port ID=<instance uuid> tools/golden_gate.sh [soak_seconds]
# Needs: adb, the NDK (ANDROID_NDK_HOME), a debug build with the helper running.
set -uo pipefail

: "${DEV:?set DEV=ip:port}" "${ID:?set ID=<instance uuid>}"
ADB=${ADB:-adb}
PKG=${PKG:-com.hexadecinull.vineos.debug}
SOAK=${1:-300}
APK_DIR=$("$ADB" -s "$DEV" shell pm path "$PKG" | tr -d '\r' | sed -n '1s/^package://;1s#/base.apk$##p')
HELPER="$APK_DIR/lib/arm64/libvine_helper.so"
FAILED=0

guest() { # guest <timeout_ms> <script without single quotes>
  "$ADB" -s "$DEV" shell "run-as $PKG $HELPER --send files/rootless.sock exec $ID $1 sh -c '$2'" 2>/dev/null |
    tr -d '\r' | grep -vE '^(WARNING: linker|Warning: failed to find|exit=)'
}
check() { # check <name> <ok:0|1> <detail>
  if [ "$2" -eq 1 ]; then echo "PASS  $1  ($3)"; else echo "FAIL  $1  ($3)"; FAILED=$((FAILED + 1)); fi
}
is() { [ "$1" = "$2" ] && echo 1 || echo 0; }

echo "== waiting for boot"
for _ in $(seq 60); do
  [ "$(guest 8000 'getprop sys.boot_completed')" = 1 ] && break
  sleep 5
done
check boot_completed "$(is "$(guest 8000 'getprop sys.boot_completed')" 1)" "sys.boot_completed"

# Post-boot hooks (package disables, density reset) run right after boot.
sleep 30
guest 10000 'logcat -b crash -c' >/dev/null
starts_before=$(guest 8000 'getprop sys.system_server.start_count')
audio_before=$(guest 8000 'getprop init.svc_debug_pid.audioserver')

echo "== sound"
tone=$(mktemp -d)
cat >"$tone/t.c" <<'EOF'
#include <aaudio/AAudio.h>
#include <stdio.h>
int main(void) {
    AAudioStreamBuilder *b; AAudioStream *s; static short f[960]; long n = 0;
    if (AAudio_createStreamBuilder(&b)) return 1;
    AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_I16);
    AAudioStreamBuilder_setChannelCount(b, 2);
    AAudioStreamBuilder_setSampleRate(b, 48000);
    if (AAudioStreamBuilder_openStream(b, &s) || AAudioStream_requestStart(s)) return 2;
    for (int i = 0; i < 960; i++) f[i] = (i / 2 / 55) % 2 ? 250 : -250; /* quiet square wave */
    for (int i = 0; i < 100; i++) {
        int r = AAudioStream_write(s, f, 480, 500000000LL);
        if (r < 0) return 3;
        n += r;
    }
    printf("played=%ld\n", n);
    return AAudioStream_getFramesRead(s) > 0 ? 0 : 4;
}
EOF
"$ANDROID_NDK_HOME"/toolchains/llvm/prebuilt/*/bin/aarch64-linux-android30-clang -O2 "$tone/t.c" -o "$tone/t" -laaudio
"$ADB" -s "$DEV" push "$tone/t" /data/local/tmp/vine_tone >/dev/null 2>&1
ROOTFS="files/instances/$ID/rootless/rootfs"
"$ADB" -s "$DEV" shell "run-as $PKG sh -c 'cp /data/local/tmp/vine_tone $ROOTFS/system/bin/vine_tone; chmod 755 $ROOTFS/system/bin/vine_tone'"
played=$(guest 15000 'timeout 8 vine_tone')
"$ADB" -s "$DEV" shell "run-as $PKG rm -f $ROOTFS/system/bin/vine_tone; rm -f /data/local/tmp/vine_tone"
rm -f "$tone/t.c" "$tone/t"; rmdir "$tone"
check sound_plays "$([[ $played == played=* ]] && echo 1 || echo 0)" "${played:-no frames}"

echo "== apps"
for app in com.android.settings com.sec.android.app.myfiles com.android.chrome com.samsung.android.dialer com.samsung.android.app.contacts; do
  [ -n "$(guest 8000 "pm path $app")" ] || continue
  guest 10000 "monkey -p $app -c android.intent.category.LAUNCHER 1 >/dev/null 2>&1" >/dev/null
  sleep 6
  pid=$(guest 8000 "pidof $app || ps -A -o PID,ARGS | grep -F $app | grep -v grep")
  dead=$(guest 8000 "logcat -b crash -d | grep -aF \"Process: $app,\" | wc -l" | tr -d ' ')
  check "app:$app" "$([ -n "$pid" ] && [ "$dead" = 0 ] && echo 1 || echo 0)" "crashes=$dead"
done
guest 10000 'input keyevent 3' >/dev/null

echo "== soak ${SOAK}s"
sleep "$SOAK"
focus=$(guest 10000 'timeout 6 dumpsys window | grep -m1 mCurrentFocus')
check launcher_focused "$([[ $focus == *auncher* ]] && echo 1 || echo 0)" "${focus:-dumpsys timed out}"
starts_after=$(guest 8000 'getprop sys.system_server.start_count')
check system_server_stable "$([ -n "$starts_after" ] && [ "$starts_before" = "$starts_after" ] && echo 1 || echo 0)" "start_count $starts_before -> $starts_after"
audio_after=$(guest 8000 'getprop init.svc_debug_pid.audioserver')
check audioserver_stable "$([ -n "$audio_after" ] && [ "$audio_before" = "$audio_after" ] && echo 1 || echo 0)" "pid $audio_before -> $audio_after"
crashes=$(guest 15000 'logcat -b crash -d | grep -aE "Process: |>>> "' | sed -E 's/.*Process: ([^,]+),.*/\1/; s/.*>>> ([^ ]+) <<<.*/\1/' | sort | uniq -c | sort -rn)
check no_crashes "$([ -z "$crashes" ] && echo 1 || echo 0)" "$(echo ${crashes:-none})"
fix=$(guest 10000 'dumpsys location | grep -m1 -aE "last location=Location\["' | sed -E 's/(-?[0-9]+\.[0-9])[0-9]*/\1xxx/g' | cut -c1-70)
check location_fix "$([ -n "$fix" ] && echo 1 || echo 0)" "${fix:-no fix}"
cams=$(guest 10000 'dumpsys media.camera | grep -m1 "Number of camera devices" | grep -oE "[0-9]+$"')
check cameras_visible "$([ "${cams:-0}" -gt 0 ] && echo 1 || echo 0)" "count=${cams:-0}"

echo "== $FAILED failed"
exit "$FAILED"
