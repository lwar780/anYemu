#!/usr/bin/env bash
# Fetch and SHA-256 verify FOSS Browser (de.baumann.browser) from F-Droid for
# bundling into anYemu rootless guests (OneUI 9.5, ColorOS 17, NothingOS 16).
#
# License: GPL-3.0-or-later
# Source:  https://github.com/scoute-dich/browser
# F-Droid: https://f-droid.org/packages/de.baumann.browser/
#
# Usage:
#   scripts/rootless/fetch-browser.sh                 # -> strategies/browser/FossBrowser.apk
#   scripts/rootless/fetch-browser.sh --lib-so        # -> app/src/main/jniLibs/arm64-v8a/libvine_browser.so
#   scripts/rootless/fetch-browser.sh --out PATH      # -> custom destination
#   scripts/rootless/fetch-browser.sh --verify-only   # verify existing file without downloading
#   scripts/rootless/fetch-browser.sh --force         # re-download even if destination already matches
set -euo pipefail

BROWSER_PKG="de.baumann.browser"
BROWSER_VERSION_NAME="25.2"
BROWSER_VERSION_CODE="162"
BROWSER_URL="https://f-droid.org/repo/${BROWSER_PKG}_${BROWSER_VERSION_CODE}.apk"
BROWSER_SHA256="d21708690e2e3ccea584e64b628b8f0d162843089eba77b5980f4f1f289a9293"

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/../.." && pwd)"

OUT_PATH="${REPO_ROOT}/strategies/browser/FossBrowser.apk"
VERIFY_ONLY=0
FORCE=0

usage() {
  sed -n '2,12p' "${BASH_SOURCE[0]}" | sed 's/^# \?//'
}

while [ $# -gt 0 ]; do
  case "$1" in
    --out)
      [ $# -ge 2 ] || { echo "ERROR: --out requires a path" >&2; exit 2; }
      OUT_PATH="$2"
      shift 2
      ;;
    --lib-so)
      OUT_PATH="${REPO_ROOT}/app/src/main/jniLibs/arm64-v8a/libvine_browser.so"
      shift
      ;;
    --verify-only)
      VERIFY_ONLY=1
      shift
      ;;
    --force)
      FORCE=1
      shift
      ;;
    -h|--help)
      usage
      exit 0
      ;;
    *)
      echo "ERROR: unknown argument: $1" >&2
      usage >&2
      exit 2
      ;;
  esac
done

calc_sha256() {
  local file="$1"
  if command -v sha256sum >/dev/null 2>&1; then
    sha256sum "${file}" | awk '{print $1}'
  elif command -v shasum >/dev/null 2>&1; then
    shasum -a 256 "${file}" | awk '{print $1}'
  else
    echo "ERROR: neither sha256sum nor shasum found" >&2
    exit 1
  fi
}

verify_file() {
  local file="$1"
  local actual
  actual="$(calc_sha256 "${file}")"
  if [ "${actual}" != "${BROWSER_SHA256}" ]; then
    echo "ERROR: SHA-256 mismatch for ${file}" >&2
    echo "  expected: ${BROWSER_SHA256}" >&2
    echo "  actual:   ${actual}" >&2
    return 1
  fi
  return 0
}

if [ "${VERIFY_ONLY}" -eq 1 ]; then
  if [ ! -f "${OUT_PATH}" ]; then
    echo "ERROR: file not found: ${OUT_PATH}" >&2
    exit 1
  fi
  verify_file "${OUT_PATH}"
  echo "OK: ${OUT_PATH} (${BROWSER_PKG} ${BROWSER_VERSION_NAME}/${BROWSER_VERSION_CODE}) matches SHA-256 ${BROWSER_SHA256}"
  exit 0
fi

if [ "${FORCE}" -eq 0 ] && [ -f "${OUT_PATH}" ]; then
  if verify_file "${OUT_PATH}" 2>/dev/null; then
    echo "OK: ${OUT_PATH} already present and verified (${BROWSER_PKG} ${BROWSER_VERSION_NAME}/${BROWSER_VERSION_CODE})"
    exit 0
  fi
  echo "WARN: existing ${OUT_PATH} failed verification; re-downloading" >&2
fi

if ! command -v curl >/dev/null 2>&1; then
  echo "ERROR: curl is required to download ${BROWSER_URL}" >&2
  exit 1
fi

mkdir -p "$(dirname "${OUT_PATH}")"
tmp_file="$(mktemp "$(dirname "${OUT_PATH}")/.foss-browser.XXXXXX")"
trap 'rm -f "${tmp_file}"' EXIT

echo "Fetching ${BROWSER_PKG} ${BROWSER_VERSION_NAME} (${BROWSER_VERSION_CODE}) from F-Droid..."
curl -fsSL --retry 3 --retry-delay 2 -o "${tmp_file}" "${BROWSER_URL}"
verify_file "${tmp_file}"
chmod 0644 "${tmp_file}"
mv -f "${tmp_file}" "${OUT_PATH}"
trap - EXIT

echo "Installed verified browser APK: ${OUT_PATH} (sha256: ${BROWSER_SHA256})"
