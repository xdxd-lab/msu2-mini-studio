#!/bin/bash
set -euo pipefail
APP_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
WORKSPACE_ROOT="$(cd "$APP_ROOT/.." && pwd)"
CORE_ROOT="$WORKSPACE_ROOT/msu2_linux_v0_3"
: "${BUILD_DIR:?Set BUILD_DIR to an isolated project-local directory}"
OUTPUT_DIR="${OUTPUT_DIR:-$BUILD_DIR/evidence}"
if [[ "${SANITIZERS:-0}" != 0 ]]; then
    echo "resource probe must use a non-sanitized build (SANITIZERS=0)" >&2
    exit 2
fi
mkdir -p "$BUILD_DIR/obj" "$BUILD_DIR/tests" "$OUTPUT_DIR"
CXX="${CXX:-clang++}"
FLAGS=(-std=c++17 -O1 -g -Wall -Wextra -Wpedantic -mmacosx-version-min=13.0 -pthread -I"$APP_ROOT/include" -I"$CORE_ROOT/include")
OBJECTS=()
for source in protocol delta image session transport priority; do
    object="$BUILD_DIR/obj/core_$source.o"
    "$CXX" "${FLAGS[@]}" -c "$CORE_ROOT/src/$source.cpp" -o "$object"
    OBJECTS+=("$object")
done
for source in controller diagnostic_log serial_guard flash preview; do
    object="$BUILD_DIR/obj/$source.o"
    "$CXX" "${FLAGS[@]}" "-DMSU2_WORKSPACE_ROOT=\"$WORKSPACE_ROOT\"" -c "$APP_ROOT/src/$source.cpp" -o "$object"
    OBJECTS+=("$object")
done
"$CXX" "${FLAGS[@]}" -fobjc-arc -c "$APP_ROOT/src/platform.mm" -o "$BUILD_DIR/obj/platform.o"
OBJECTS+=("$BUILD_DIR/obj/platform.o")
FRAMEWORKS=(-framework Cocoa -framework ScreenCaptureKit -framework CoreMedia -framework CoreVideo -framework ImageIO -framework IOKit -framework CoreGraphics)
"$CXX" "${FLAGS[@]}" "$APP_ROOT/tests/controller_resource_probe.cpp" "${OBJECTS[@]}" "${FRAMEWORKS[@]}" -o "$BUILD_DIR/tests/controller_resource_probe"
"$BUILD_DIR/tests/controller_resource_probe" "$OUTPUT_DIR" "${DURATION_SECONDS:-120}" "${DIAGNOSTICS_LEVEL:-0}"
