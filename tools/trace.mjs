// Print a cart's debug fields (score, aux = player x) and a hash of its audio
// every frame, without drawing: for finding the first frame where two builds
// part ways.
//   node tools/trace.mjs <cart.wasc> <frames> [play]
// With `play`, a fixed input script runs: start, then right + run held,
// jumping on a rhythm, throwing now and then, and an occasional left turn.
import { readFileSync } from 'node:fs';
import { createHash } from 'node:crypto';
import { CartHost } from '../node_modules/wasmcart/src/CartHost.js';
import { SoftGL } from './softgl.mjs';
const [cart, frames, mode] = process.argv.slice(2);
const A = 1, B = 2, X = 4, START = 64, LEFT = 1 << 10, RIGHT = 1 << 11, UP = 1 << 8, DOWN = 1 << 9;
function input(f) {
  if (mode !== 'play') return 0;
  if (f % 1200 > 1180) return 0;                 // let go now and then
  let b = 0;
  if (f % 400 === 30) b |= START;                // start (title, intro, final, pause)
  if (f % 400 === 33) b |= START;                // and unpause straight away
  b |= f % 700 < 90 ? LEFT : RIGHT;
  if (f % 300 < 250) b |= B;
  const j = f % 47;
  if (j < (f % 3 === 0 ? 18 : 6)) b |= A;
  if (f % 97 === 5) b |= X;
  if (f % 2000 < 40) b |= [UP, UP, DOWN, DOWN, LEFT, RIGHT, LEFT, RIGHT][Math.floor((f % 2000) / 5)] || 0;
  return b;
}
const host = new CartHost();
await host.load(new Uint8Array(readFileSync(cart)), { deterministic: { seed: 1 }, glBackend: new SoftGL(1280, 720) });
for (let f = 1; f <= +frames; f++) {
  const r = host.runFrame([{ connected: true, buttons: input(f) }]);
  const a = r && r.audio ? Buffer.from(r.audio.buffer, r.audio.byteOffset, r.audio.byteLength) : Buffer.alloc(0);
  console.log(f, host.readDebugValue('score').value, host.readDebugValue('aux').value,
    createHash('md5').update(a).digest('hex').slice(0, 12));
}
