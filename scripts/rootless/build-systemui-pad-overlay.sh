#!/usr/bin/env bash
set -euo pipefail

# Build and sign the opt-in SystemUI status-bar padding RRO APK
# (com.anymeu.overlay.sbpad).
#
# Usage:
#   scripts/rootless/build-systemui-pad-overlay.sh [output.apk]
#
# Environment overrides:
#   ANDROID_SDK_ROOT / ANDROID_HOME  Android SDK root
#   BUILD_TOOLS_DIR                  Path to build-tools/<version>
#   ANDROID_JAR                      Path to platforms/android-<api>/android.jar
#   KEYSTORE_PATH                    Optional keystore path (default: fresh throwaway)
#   KEYSTORE_PASS                    Keystore password (default: android)
#   KEY_ALIAS                        Key alias (default: sbpad)

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/../.." && pwd)"
OVERLAY_DIR="${REPO_ROOT}/strategies/overlays/systemui-statusbar-pad"
OUT_APK="${1:-${OVERLAY_DIR}/SystemUIStatusBarPad.apk}"

SDK_CANDIDATES=()
[[ -n "${ANDROID_SDK_ROOT:-}" ]] && SDK_CANDIDATES+=("${ANDROID_SDK_ROOT}")
[[ -n "${ANDROID_HOME:-}" ]] && SDK_CANDIDATES+=("${ANDROID_HOME}")
SDK_CANDIDATES+=("/opt/homebrew/share/android-commandlinetools")

if [[ -z "${BUILD_TOOLS_DIR:-}" ]]; then
    for root in "${SDK_CANDIDATES[@]}"; do
        if [[ -x "${root}/build-tools/36.0.0/aapt2" ]]; then
            BUILD_TOOLS_DIR="${root}/build-tools/36.0.0"
            break
        fi
        candidate="$(ls -1d "${root}"/build-tools/* 2>/dev/null | sort -V | tail -n 1 || true)"
        if [[ -n "${candidate}" && -x "${candidate}/aapt2" ]]; then
            BUILD_TOOLS_DIR="${candidate}"
            break
        fi
    done
fi

if [[ -z "${BUILD_TOOLS_DIR:-}" || ! -x "${BUILD_TOOLS_DIR}/aapt2" ]]; then
    echo "error: aapt2 not found (set BUILD_TOOLS_DIR or ANDROID_SDK_ROOT)" >&2
    exit 1
fi

AAPT2="${BUILD_TOOLS_DIR}/aapt2"
ZIPALIGN="${BUILD_TOOLS_DIR}/zipalign"
APKSIGNER="${BUILD_TOOLS_DIR}/apksigner"

if [[ -z "${ANDROID_JAR:-}" ]]; then
    for root in "${SDK_CANDIDATES[@]}"; do
        for api in android-36 android-35 android-34 android-37.0; do
            if [[ -f "${root}/platforms/${api}/android.jar" ]]; then
                ANDROID_JAR="${root}/platforms/${api}/android.jar"
                break 2
            fi
        done
        candidate="$(ls -1 "${root}"/platforms/*/android.jar 2>/dev/null | sort -V | tail -n 1 || true)"
        if [[ -n "${candidate}" && -f "${candidate}" ]]; then
            ANDROID_JAR="${candidate}"
            break
        fi
    done
fi

if [[ -z "${ANDROID_JAR:-}" || ! -f "${ANDROID_JAR}" ]]; then
    echo "error: android.jar not found (set ANDROID_JAR or ANDROID_SDK_ROOT)" >&2
    exit 1
fi

KEYTOOL="$(command -v keytool || true)"
if [[ -z "${KEYTOOL}" && -x /opt/homebrew/opt/openjdk@17/bin/keytool ]]; then
    KEYTOOL=/opt/homebrew/opt/openjdk@17/bin/keytool
fi
if [[ -z "${KEYTOOL}" ]]; then
    echo "error: keytool not found on PATH" >&2
    exit 1
fi

TMP_DIR="$(mktemp -d)"
RES_ZIP="${TMP_DIR}/res.zip"
UNSIGNED_APK="${TMP_DIR}/unsigned.apk"
ALIGNED_APK="${TMP_DIR}/aligned.apk"
THROWAWAY_KS="${TMP_DIR}/throwaway.p12"
cleanup() {
    rm -f "${RES_ZIP}" "${UNSIGNED_APK}" "${ALIGNED_APK}" "${THROWAWAY_KS}"
    rmdir "${TMP_DIR}" 2>/dev/null || true
}
trap cleanup EXIT

KS_PASS="${KEYSTORE_PASS:-android}"
KS_ALIAS="${KEY_ALIAS:-sbpad}"

if [[ -n "${KEYSTORE_PATH:-}" ]]; then
    KEYSTORE="${KEYSTORE_PATH}"
else
    KEYSTORE="${THROWAWAY_KS}"
    "${KEYTOOL}" -genkeypair \
        -storetype PKCS12 \
        -keystore "${KEYSTORE}" \
        -storepass "${KS_PASS}" \
        -keypass "${KS_PASS}" \
        -alias "${KS_ALIAS}" \
        -keyalg RSA \
        -keysize 2048 \
        -validity 10000 \
        -dname "CN=anYemu SystemUI StatusBar Pad Overlay,O=anYemu,C=US" \
        >/dev/null 2>&1
fi

mkdir -p "$(dirname "${OUT_APK}")"

echo "Building with:"
echo "  aapt2:       ${AAPT2}"
echo "  android.jar: ${ANDROID_JAR}"
echo "  output:      ${OUT_APK}"

"${AAPT2}" compile \
    --dir "${OVERLAY_DIR}/res" \
    -o "${RES_ZIP}"

"${AAPT2}" link \
    -o "${UNSIGNED_APK}" \
    -I "${ANDROID_JAR}" \
    --manifest "${OVERLAY_DIR}/AndroidManifest.xml" \
    -R "${RES_ZIP}" \
    --auto-add-overlay \
    --min-sdk-version 29 \
    --target-sdk-version 35

"${ZIPALIGN}" -f -p 4 "${UNSIGNED_APK}" "${ALIGNED_APK}"

"${APKSIGNER}" sign \
    --ks "${KEYSTORE}" \
    --ks-key-alias "${KS_ALIAS}" \
    --ks-pass "pass:${KS_PASS}" \
    --key-pass "pass:${KS_PASS}" \
    --v1-signing-enabled true \
    --v2-signing-enabled true \
    --v3-signing-enabled true \
    --out "${OUT_APK}" \
    "${ALIGNED_APK}"

rm -f "${OUT_APK}.idsig"

echo "--- verify: zipalign ---"
"${ZIPALIGN}" -c -v 4 "${OUT_APK}"

echo "--- verify: apksigner ---"
"${APKSIGNER}" verify --verbose "${OUT_APK}"

echo "--- verify: badging ---"
"${AAPT2}" dump badging "${OUT_APK}"

echo "--- verify: resources ---"
"${AAPT2}" dump resources "${OUT_APK}"

echo "Built: ${OUT_APK}"
