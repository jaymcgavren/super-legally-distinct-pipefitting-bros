#!/bin/sh
# Check that the game still plays and looks the same as at a git commit
# (default HEAD): builds that commit and the working tree, then compares
#   - screenshots at fixed moments (seeded, no input, rendered with SoftGL):
#     every pair must be byte-identical
#   - tools/trace.mjs's scripted play, 20000 frames of score, player x and a
#     hash of the audio: every line must match
#
#   tools/compare.sh [ref]
#
# Run it before committing anything that shouldn't change the game (a
# refactor, a speed-up). The images and traces are kept for a look.
set -e
cd "$(dirname "$0")/.."
command -v wasm-ld >/dev/null || PATH="$(brew --prefix emscripten)/libexec/llvm/bin:$PATH"
export PATH
ref=${1:-HEAD}
here=$PWD
out=$(mktemp -d)
git worktree add -q --detach "$out/src" "$ref"
trap 'git worktree remove --force "$out/src"' EXIT
ln -s "$here/node_modules" "$out/src/node_modules"

# name  start  level  frames
SHOTS='
title         title   0  300
1a_start      level   0  400
1b_start      level   1  400,1500
2b_fight      arena   5  700
2d_fight      arena   7  700,2000
ending        ending  0  300,600,1200,2400
'
TRACE_FRAMES=20000

# build <tree> <cart> [start level]: the cart, or a bench build that starts there
# (commits from before the Ruby version was dropped have tools/build-c.sh,
# which reads the levels with host Ruby)
build() {
  script=tools/build.sh; [ -f "$1/$script" ] || script=tools/build-c.sh
  (cd "$1" && BENCH_START=${3:-} BENCH_LEVEL=${4:-0} OUT="$2" "$script" >/dev/null)
}

fails=0
for side in ref new; do
  [ $side = ref ] && tree=$out/src || tree=$here
  echo "building $side ($( [ $side = ref ] && echo "$ref" || echo 'working tree'))"
  mkdir -p "$out/$side"
  echo "$SHOTS" | while read -r name start level frames; do
    [ -z "$name" ] && continue
    build "$tree" "$out/$side/$name.wasc" "$start" "$level"
    node tools/softgl-shots.mjs "$out/$side/$name.wasc" "$out/$side/$name" $(echo "$frames" | tr ',' ' ') >/dev/null
  done
  build "$tree" "$out/$side/game.wasc"
  node tools/trace.mjs "$out/$side/game.wasc" $TRACE_FRAMES play > "$out/$side/trace.txt"
done

for f in "$out"/ref/*.png; do
  n=$(basename "$f")
  if cmp -s "$f" "$out/new/$n"; then echo "SAME  $n"; else echo "DIFF  $n"; fails=$((fails + 1)); fi
done
if cmp -s "$out/ref/trace.txt" "$out/new/trace.txt"; then echo "SAME  trace ($TRACE_FRAMES frames)"
else
  echo "DIFF  trace, from frame $(diff "$out/ref/trace.txt" "$out/new/trace.txt" | sed -n 's/^< \([0-9]*\) .*/\1/p' | head -1)"
  fails=$((fails + 1))
fi
echo "images and traces in $out (ref/, new/)"
[ $fails -eq 0 ] && echo "ALL SAME" || { echo "$fails DIFFERENT"; exit 1; }
