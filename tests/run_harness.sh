#!/bin/sh
# Builds and runs the headless checks (tests/harness.cpp plus the module self-tests). Linux x64 only.
# RACK_DIR is an unpacked Rack SDK for lin-x64 (CI downloads it; locally use any 2.6.x SDK).
set -eu
cd "$(dirname "$0")/.."
RACK_DIR="$(cd "${RACK_DIR:-Rack-SDK}" && pwd)"
OUT="${OUT:-/tmp/xfx-harness}"
mkdir -p "$OUT"
SAN_FLAGS=""
MATH_FLAGS="-funsafe-math-optimizations"
if [ -n "${SANITIZE:-}" ]; then
	SAN_FLAGS="-fsanitize=$SANITIZE"
	if [ "$SANITIZE" = "thread" ]; then
		MATH_FLAGS=""
	fi
fi
# shellcheck disable=SC2086
g++ -std=c++11 -O1 -pthread -march=nehalem $MATH_FLAGS -fno-strict-aliasing \
  $SAN_FLAGS \
  -DCHAIN_SELF_TEST -DSAMPLER_SELF_TEST \
  -I src -I "$RACK_DIR/include" -I "$RACK_DIR/dep/include" \
  tests/harness.cpp src/*.cpp -L"$RACK_DIR" -lRack -Wl,-rpath,"$RACK_DIR" -o "$OUT/harness"
CHAIN_PLUGIN_DIR="$PWD" SAMPLER_PLUGIN_DIR="$PWD" "$OUT/harness"
