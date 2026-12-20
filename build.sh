#!/usr/bin/env bash
# Cross-compiles KeyToMouse.exe on Linux with a MinGW-w64 toolchain
# (llvm-mingw or mingw-w64-gcc) and runs the unit tests natively.
#
#   ./build.sh                 # uses x86_64-w64-mingw32-* from PATH
#   MINGW_ROOT=~/llvm-mingw ./build.sh
#   ./build.sh --test-wine     # also runs the Windows tests under Wine
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD="$ROOT/build-win"

echo "== Unit tests (native) =="
cmake -S "$ROOT" -B "$ROOT/build-native" -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build "$ROOT/build-native" --target unit_tests -j
"$ROOT/build-native/unit_tests"

echo "== Windows build =="
cmake -S "$ROOT" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_TOOLCHAIN_FILE="$ROOT/cmake/mingw-w64-x86_64.cmake" ${MINGW_ROOT:+-DMINGW_ROOT="$MINGW_ROOT"} >/dev/null
cmake --build "$BUILD" -j

mkdir -p "$ROOT/dist"
cp "$BUILD/KeyToMouse.exe" "$ROOT/dist/KeyToMouse.exe"
echo "Built: $ROOT/dist/KeyToMouse.exe"

if [[ "${1:-}" == "--test-wine" ]]; then
    echo "== Windows tests under Wine =="
    wine "$BUILD/unit_tests.exe"
    wine "$BUILD/integration_test.exe" "$(winepath -w "$ROOT/dist/KeyToMouse.exe")"
fi
