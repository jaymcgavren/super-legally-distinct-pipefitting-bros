#!/bin/sh
# Render the screenshot set of tools/shots.sh from both the Ruby cart (app/
# on the stock runtime) and the C cart, through SoftGL (tools/softgl.mjs, no
# GPU needed), and report how many pixels differ in each pair.
#
#   tools/compare-c.sh <outdir>
set -e
cd "$(dirname "$0")/.."
out=${1:?usage: tools/compare-c.sh <outdir>}
mkdir -p "$out"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
SHOTS='
title   0  300
level   0  400
level   1  400,1500
arena   5  700
arena   7  700,2000
ending  0  300,600,1200,2400
'
echo "$SHOTS" | while read -r start level frames; do
  [ -z "$start" ] && continue
  name="${start}${level}"
  rm -rf "$tmp/app"; cp -R app "$tmp/app"
  sed -e "s/BENCH_LEVEL/$level/" -e "s/BENCH_START/$start/" tools/bench_start.rb >> "$tmp/app/main.rb"
  npx wasmcart pack --wasm main.wasm --assets "$tmp/app" --name bench --width 1280 --height 720 -o "$tmp/ruby.wasc" >/dev/null
  BENCH_START=$start BENCH_LEVEL=$level OUT="$tmp/c.wasc" tools/build-c.sh >/dev/null
  f=$(echo "$frames" | tr ',' ' ')
  node tools/softgl-shots.mjs "$tmp/ruby.wasc" "$out/$name-ruby" $f | sed 's/^/ruby /'
  node tools/softgl-shots.mjs "$tmp/c.wasc" "$out/$name-c" $f | sed 's/^/c    /'
  for n in $f; do node tools/png-diff.mjs "$out/$name-ruby-$n.png" "$out/$name-c-$n.png" "$out/$name-diff-$n.png"; done
done
