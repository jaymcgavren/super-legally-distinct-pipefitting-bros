# AGENTS.md

Super Legally Distinct Pipefitting Brothers: an original platformer, built as
a **wasmcart** cart written in **C** (`src/`). See README.md for the game,
controls and tools, and `src/README.md` for the code layout.

## Originality

Keep the game original: its own characters, art, levels and names. Don't
recreate a specific existing game, even renamed. The folder name is a joke and
doesn't set the theme.

## History and decisions

- The game was first written in Ruby on wasmcart-mruby. On 2026-12-13 the user
  had it ported to C (a separate session's output, integrated on the `c-port`
  branch) and then dropped the Ruby version entirely. The Ruby code is in the
  git history: `git log -1 --diff-filter=D -- app/main.rb` names the commit
  that removed it. The C code's comments (`Sound#new_frame`,
  `outputs.solids`) name the Ruby code each function was ported from.
- **Compilers:** build with **Emscripten's bundled LLVM** (`clang`,
  `wasm-ld`; Homebrew `emscripten`, approved by the user on 2026-11-05 and
  for the C build on 2026-12-13). `tools/build.sh` finds it on its own.
  Don't install any other compiler or toolchain (no wasi-sdk, no separate
  LLVM). The romdev MCP server's no-compiler rule doesn't override this.
  `tools/check-synth.sh` uses the system `cc` for a native check program.
- The cart is freestanding: no wasi, its own small libc (`src/libc/`). It is
  built with `-ffp-contract=off` and without the sin/cos builtins so its
  arithmetic stays exactly what it was when it matched the Ruby version.
- **Levels are hand-edited now**: `assets/levels.txt` (legend at the top).
  The Ruby level generator, reachability check and bot went with the Ruby
  version.
- `wasmcart-mruby/` (ignored) is the old runtime's clone, kept for the user's
  uncommitted `delta_ms` patch for wasmcart's author. Leave it alone.

## Environment (as of 2026-12-13)

- Node 22+ via mise. `node_modules/wasmcart` is **v0.37.0, ABI v4**; use it as
  the spec reference (`node_modules/wasmcart/SPEC.md`,
  `node_modules/wasmcart/include/`). Ignore older copies in the npx cache.
- Emscripten from Homebrew; its LLVM is at
  `$(brew --prefix emscripten)/libexec/llvm/bin`.
- The project is a git repo with a GitHub remote, `origin`. Run
  `git remote -v` rather than assuming.

## Build and check

```sh
tools/build.sh                        # build/pipefitting-bros.wasc
npx wasmcart build/pipefitting-bros.wasc   # play it in a window
tools/compare.sh [commit]             # same pictures and play as a commit? ends ALL SAME
tools/check-synth.sh                  # synth vs assets/sounds, every line "0 differ"
```

- **Behaviour must not change by accident.** Before committing anything that
  isn't meant to change the game (a refactor, a speed-up, a comment), run
  `tools/compare.sh` against the last commit and get ALL SAME. When a change
  is meant to change the game, look at what differs and say so.
- `tools/compare.sh` covers screenshots at fixed moments and 20000 frames of
  scripted play (score, player x and a hash of each frame's audio, from
  `tools/trace.mjs`). The audio hash is there because the port once played
  each sound effect only once per game, and the pictures didn't show it.
- Bench builds (`BENCH_START=title|level|arena|ending BENCH_LEVEL=n
  tools/build.sh`, see the script) start somewhere busy, for screenshots and
  `node tools/bench.mjs <cart> <frames>`.
- Assets: `node tools/make-assets.mjs` regenerates `assets/sprites/` and
  `assets/sounds/`. The cart synthesizes its sounds itself (`src/synth.c`, music
  from `src/music.h` via `node tools/gen-music.mjs`); keep it matching the WAVs
  with `tools/check-synth.sh`.
- romdev MCP: `loadMedia({platform:'wasmcart', path})`, then `input` and
  `frame({op:'stepAndShot'})` to play and look; `audioDebug({op:'record'})` for
  sound. Prefer it to one-off screenshot scripts.

## Branches and the web player

- All work (game, tools, web page source) is committed on **`main`**. (The C
  version is on **`c-port`** until the user merges it.)
- **`gh-pages`** holds only the built web player (`index.html`, `.nojekyll`,
  the `.wasc`, `vendor/`). Never commit to it directly, check it out, or merge
  `main` into it.
- The page source is `web/index.html`. To update the site after a change:
  ```sh
  tools/build-web.sh                              # builds the cart and build/web/
  tools/publish-web.sh "Web player: <what changed>"   # commits build/web/ onto gh-pages
  git push origin gh-pages                        # puts it on the web (GitHub Pages)
  ```
  `publish-web.sh` only makes a local commit. The site doesn't change until
  `gh-pages` is pushed. Push `main` too when the user asks for it.
- `gh-pages-old` is a backup of the branch from before 2026-11-04, when
  `gh-pages` still carried the full source. Don't use it.

## Working style

- Make one change at a time; check it (`tools/compare.sh`, a screenshot) and
  commit it before the next.
- Don't open a playtest window unless the user asks; verify headlessly.
