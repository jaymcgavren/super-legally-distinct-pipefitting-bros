#!/bin/sh
# Build the C version of the game into a wasmcart cart.
#
#   tools/build-c.sh                 -> build/pipefitting-bros.wasc
#   BENCH_START=arena BENCH_LEVEL=5 tools/build-c.sh
#                                    -> a bench build that starts where
#                                       tools/bench_start.rb does
#
# Needs clang and wasm-ld (LLVM, any recent version) and node with the
# wasmcart package installed (npm install).
set -e
cd "$(dirname "$0")/.."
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
