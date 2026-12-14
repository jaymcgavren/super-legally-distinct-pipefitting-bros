#!/bin/sh
# Build the game into a wasmcart cart.
#
#   tools/build.sh                   -> build/pipefitting-bros.wasc
#   OUT=x.wasc tools/build.sh        -> x.wasc
#   BENCH_START=arena BENCH_LEVEL=5 tools/build.sh
#                                    -> a bench build (for tools/compare.sh,
#                                       tools/bench.mjs) that starts elsewhere:
#     title   the normal title screen
#     level   a game in level BENCH_LEVEL (0-7); the player idles at its start
#     arena   the same, but every (re)start puts the player in Big Rusty's
#             arena, so the klaxon, gate and fight keep happening
#     ending  straight to the ending sequence (Rusty gone, valve turned)
#   Bench builds set lives to 99 so a run stays in play.
#
# Needs clang and wasm-ld with the wasm32 target (LLVM, any recent version;
# Emscripten's bundled LLVM is used if they aren't on PATH) and node with the
# wasmcart package installed (npm install).
set -e
cd "$(dirname "$0")/.."
command -v wasm-ld >/dev/null || PATH="$(brew --prefix emscripten)/libexec/llvm/bin:$PATH"
mkdir -p build/c
node tools/c-assets.mjs

case "${BENCH_START:-}" in
  "") mode=0 ;; title) mode=0 ;; level) mode=1 ;; arena) mode=2 ;; ending) mode=3 ;;
  *) echo "unknown BENCH_START: $BENCH_START" >&2; exit 1 ;;
esac
out=${OUT:-build/pipefitting-bros.wasc}

clang --target=wasm32 -nostdlib -ffreestanding -Oz -ffp-contract=off -fno-builtin-sin -fno-builtin-cos \
  -Wall -Wno-unused-function -Wno-unused-variable \
  -Isrc/libc -Inode_modules/wasmcart/include \
  -DBENCH_MODE=$mode -DBENCH_LEVEL=${BENCH_LEVEL:-0} \
  -c src/main.c -o build/c/main.o
clang --target=wasm32 -nostdlib -ffreestanding -Oz -ffp-contract=off \
  -Isrc/libc -c src/libc/libc.c -o build/c/libc.o
wasm-ld --no-entry --allow-undefined --strip-all --gc-sections \
  --initial-memory=16777216 --max-memory=67108864 \
  -o build/c/main.wasm build/c/main.o build/c/libc.o
npx wasmcart pack --wasm build/c/main.wasm --assets build/c-assets \
  --name pipefitting-bros --width 1280 --height 720 -o "$out" >/dev/null
ls -l build/c/main.wasm "$out" | awk '{print $5, $9}'
