#!/usr/bin/env bash

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUTPUT="${1:-$ROOT/build-wasm/browser}"

mkdir -p "$OUTPUT"

command -v em++ >/dev/null 2>&1 || {
    echo "ERROR: Emscripten toolchain not activated"
    exit 1
}

em++ \
    -std=c++17 \
    -O3 \
    -Wall \
    -Wextra \
    -Wpedantic \
    -Wconversion \
    -Werror \
    -fexceptions \
    -I"$ROOT/include" \
    --no-entry \
    -sMODULARIZE=1 \
    -sEXPORT_ES6=1 \
    -sEXPORT_NAME=createExecutionEngine \
    -sENVIRONMENT=web,worker,node \
    -sALLOW_MEMORY_GROWTH=1 \
    -sFILESYSTEM=0 \
    -sEXPORTED_FUNCTIONS='["_simulate_execution"]' \
    -sEXPORTED_RUNTIME_METHODS='["cwrap"]' \
    "$ROOT/src/wasm_bridge.cpp" \
    -o "$OUTPUT/execution_engine.mjs"

test -s "$OUTPUT/execution_engine.mjs"
test -s "$OUTPUT/execution_engine.wasm"

printf '\n===== WEBASSEMBLY BUILD ARTIFACTS =====\n'
ls -lh "$OUTPUT"

printf '\nPASS: PRODUCTION WEBASSEMBLY BUILD\n'
