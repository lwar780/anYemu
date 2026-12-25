#!/bin/sh
# Host regressions for atomic publication and permission-safe cleanup.
# Compile the real utils implementation; macOS shims cover unused host probes.
set -e
here="$(cd "$(dirname "$0")" && pwd)"
cpp="$here/../.."
out="${VINE_TEST_OUT:-$(mktemp -d)}"
mkdir -p "$out"
cxx="${CXX:-c++}"
for test in atomic cleanup; do
    "$cxx" -std=c++17 -O1 -g -Wall -Wextra -pthread -fsanitize=address,undefined \
        -include "$here/portable_stubs/portable_shim.h" \
        -I"$here/../stubs" -I"$here/portable_stubs" -I"$cpp" -I"$cpp/utils" \
        "$here/test_utils_${test}.cpp" "$cpp/utils/vine_utils.cpp" \
        -o "$out/test_utils_${test}"
    "$out/test_utils_${test}"
done
