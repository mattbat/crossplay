#!/bin/bash
# Unit, sandbox, behavioral parity, and performance benchmark suite for
# CrossPlay's SD-card WebAssembly app loader (`src/apps_local/sdapps/`).
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
SDAPPS="$ROOT/src/apps_local/sdapps"
WASM3="$SDAPPS/wasm3"
BUILD="${TMPDIR:-/tmp}/crossplay-host-sdapps"
mkdir -p "$BUILD"

# Compile vendored wasm3 core once
WASM3_OBJS=()
for c in "$WASM3"/*.c; do
  obj="$BUILD/$(basename "$c" .c).o"
  if [ ! -f "$obj" ] || [ "$c" -nt "$obj" ]; then
    gcc -std=c99 -O2 -I"$WASM3" -c "$c" -o "$obj"
  fi
  WASM3_OBJS+=("$obj")
done

CORE_SRCS=(
  "$SDAPPS/SdAppManifest.cpp"
  "$SDAPPS/SdAppSandbox.cpp"
  "$SDAPPS/WasmRuntime.cpp"
)

g++ -std=gnu++2a -O2 -Wall -Wextra -Werror \
  -I"$SDAPPS" -I"$HERE" \
  "$HERE/test_sdapps.cpp" "${CORE_SRCS[@]}" "${WASM3_OBJS[@]}" \
  -o "$BUILD/test_sdapps" -lm

"$BUILD/test_sdapps" "$HERE/fixtures/sandbox_probe.wasm"

if [ -f "$ROOT/examples/sd-apps/connectfour/app.wasm" ]; then
  g++ -std=gnu++2a -O2 -Wall -Wextra -Werror \
    -I"$SDAPPS" -I"$HERE" \
    -I"$ROOT/src/apps_local/pomodoro" \
    -I"$ROOT/src/apps_local/connectfour" \
    -I"$ROOT/src/apps_local/sign" \
    "$HERE/test_parity_and_perf.cpp" "${CORE_SRCS[@]}" "${WASM3_OBJS[@]}" \
    -o "$BUILD/test_parity_and_perf" -lm

  "$BUILD/test_parity_and_perf" "$ROOT/examples/sd-apps"
fi
