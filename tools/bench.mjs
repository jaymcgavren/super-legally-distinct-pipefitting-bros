// Time a cart's frame call (CartHost#runFrame) headlessly, with SoftGL
// standing in for the GPU and not rasterizing, so the number is the cart's
// own work plus the GL calls it makes (not the GPU's drawing).
//   node tools/bench.mjs <cart.wasc> <frames>
// Use a bench build (see tools/build.sh) to time a busy moment.
import { readFileSync } from 'node:fs';
import { CartHost } from '../node_modules/wasmcart/src/CartHost.js';
import { SoftGL } from './softgl.mjs';
const [cart, frames] = process.argv.slice(2);
const host = new CartHost();
await host.load(new Uint8Array(readFileSync(cart)), { deterministic: { seed: 1 }, glBackend: new SoftGL(1280, 720) });
const times = [];
for (let f = 1; f <= +frames; f++) {
  const t0 = performance.now();
  host.runFrame([{ connected: true, buttons: 0 }]);
  times.push(performance.now() - t0);
}
const warm = times.slice(60).sort((a, b) => a - b);
const mean = warm.reduce((a, b) => a + b, 0) / warm.length;
console.log(`${(mean).toFixed(3)} ms/frame mean, ${warm[Math.floor(warm.length * 0.5)].toFixed(3)} median, ${warm[Math.floor(warm.length * 0.99)].toFixed(3)} p99`);
