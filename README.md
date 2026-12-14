# Super Legally Distinct Pipefitting Brothers

![Title screen](docs/title.png)

Play now in your desktop browser! <https://jay.mcgavren.com/super-legally-distinct-pipefitting-bros/>

Definitely not a clone of a more popular 8-bit platformer. Pick your favorite
Pipefitting Brother, Dez or Ozzie, and run and jump your way to the main shutoff
valve before your shift runs out. Along the way, collect brass nuts and smash
crates. But watch out for the baddies!

*Any resemblance to plumbers living or dead is purely coincidental.*

It's a [wasmcart](https://wasmcart.org) cart written in C. It was first
written in Ruby on [wasmcart-mruby](https://github.com/wasmcart/wasmcart-mruby);
that version is in the git history (`git log -1 --diff-filter=D -- app/main.rb`
names the commit that removed it), and the C version plays exactly the same.

## Controls

| Action                 | Gamepad | Keyboard   |
|------------------------|---------|------------|
| Move                   | D-pad   | Arrow keys |
| Jump (hold to go higher) | A     | Space or X |
| Run / throw wrench     | B       | Z          |
| Pause                  | Start   | Enter      |

## Building and running

You need Node 22 or later, and clang and wasm-ld with the wasm32 target (any
recent LLVM). On a Mac, `brew install emscripten` brings both; the build finds
them there if they aren't on your PATH.

```sh
npm install                              # the wasmcart CLI and host
tools/build.sh                           # builds build/pipefitting-bros.wasc
npx wasmcart build/pipefitting-bros.wasc # play it
```

The high score is saved to `build/pipefitting-bros.wasc.sav` next to the cart.

## Layout

```
src/               the game, in C (see src/README.md)
assets/levels.txt  level maps (ASCII; the legend is at the top of the file)
assets/sprites/    generated PNGs
assets/sounds/     generated WAVs (the cart synthesizes its own; these are
                   the reference tools/check-synth.sh compares it with)
web/index.html     the web player page (GitHub Pages)
tools/             build, asset generators, checks, web build
```

## Tools

- `node tools/make-assets.mjs` regenerates every sprite and sound in `assets/`.
  The art is drawn at 2600 resolution, and the sounds are synthesized in the
  style of the 2600's TIA chip. Rerun it after editing, then
  `node tools/gen-music.mjs` if the music changed.
- `tools/compare.sh [commit]` checks that the game still looks and plays the
  same as at a commit (default `HEAD`): screenshots at fixed moments, and 20000
  frames of scripted play (score, player position and sound). Run it before
  committing anything that shouldn't change the game.
- `tools/check-synth.sh` checks the cart's built-in synth against the WAVs in
  `assets/sounds/`, sample for sample.
- `node tools/trace.mjs <cart> <frames> play` prints the score, player position
  and a hash of the sound every frame of a scripted run, to diff two builds.
- `node tools/bench.mjs <cart> <frames>` times frames. `tools/build.sh`
  describes the bench builds that start somewhere busy.
- `tools/build-web.sh` builds the cart and the web player in `build/web/`.
  Serve that folder to try it, e.g. `python3 -m http.server -d build/web`.
- `tools/publish-web.sh "message"` commits `build/web/` as the next commit on
  the `gh-pages` branch without checking it out. That branch holds only the
  built web player; all source lives on `main`.

## License

MIT. See [LICENSE.txt](LICENSE.txt), which also includes the license for the
wasmcart code the cart and web player use.
