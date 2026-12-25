#!/bin/sh
# Portable host test runner for vine_bridge and camera_hal unit/client tests.
# Runs on both Linux (CI) and macOS (local development) with ASan/UBSan.
set -eu

SCRIPT_DIR="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
CPP_DIR="$(CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd)"
CXX="${CXX:-c++}"

WORK_DIR="$(mktemp -d "${TMPDIR:-/tmp}/vine_bridge_camera_tests.XXXXXX")"
cleanup() {
    rm -f "$WORK_DIR/san_probe" "$WORK_DIR/test_vine_bridge" \
          "$WORK_DIR/test_camera_hal_unit" "$WORK_DIR/test_camera_client"
    rmdir "$WORK_DIR" 2>/dev/null || true
}
trap cleanup EXIT

SAN_FLAGS=""
if [ "${NO_SANITIZE:-0}" != "1" ]; then
    if printf 'int main(){return 0;}\n' | "$CXX" -x c++ -std=c++17 -fsanitize=address,undefined - -o "$WORK_DIR/san_probe" >/dev/null 2>&1; then
        SAN_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer"
    fi
fi

COMMON_FLAGS="-std=c++17 -O1 -g -Wall -Wextra -pthread $SAN_FLAGS -I$CPP_DIR"

echo "[1/3] Building & running test_vine_bridge..."
$CXX $COMMON_FLAGS \
    "$SCRIPT_DIR/test_vine_bridge.cpp" \
    "$CPP_DIR/bridge/vine_bridge.cpp" \
    -o "$WORK_DIR/test_vine_bridge"
"$WORK_DIR/test_vine_bridge"

echo "[2/3] Building & running test_camera_hal_unit..."
$CXX $COMMON_FLAGS -I"$CPP_DIR/camera_hal" \
    "$CPP_DIR/camera_hal/test_camera_hal_unit.cpp" \
    "$CPP_DIR/camera_hal/buffer_copy.cpp" \
    "$CPP_DIR/camera_hal/camera_metadata_builder.cpp" \
    "$CPP_DIR/camera_hal/torch_control.cpp" \
    "$CPP_DIR/camera_hal/vine_camera_client.cpp" \
    "$CPP_DIR/bridge/vine_bridge.cpp" \
    -o "$WORK_DIR/test_camera_hal_unit"
"$WORK_DIR/test_camera_hal_unit"

echo "[3/3] Building & running test_camera_client..."
$CXX $COMMON_FLAGS -I"$CPP_DIR/camera_hal" \
    "$CPP_DIR/camera_hal/test_camera_client.cpp" \
    "$CPP_DIR/camera_hal/vine_camera_client.cpp" \
    "$CPP_DIR/bridge/vine_bridge.cpp" \
    -o "$WORK_DIR/test_camera_client"
"$WORK_DIR/test_camera_client"

echo "run_bridge_camera_tests: ALL 3 SUITES PASSED"
