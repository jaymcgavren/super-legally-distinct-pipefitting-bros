// Render a GL cart headlessly with SoftGL and save PNGs at given frames.
//
//   node tools/softgl-shots.mjs <cart.wasc> <out-prefix> <frame> [<frame> ...]
//
// Runs seeded (fixed 60 Hz clock, wc_set_seed(1)) with no input, like
// tools/bench.sh, and writes <out-prefix>-<frame>.png for each frame.
import { readFileSync, writeFileSync } from 'node:fs';
import { CartHost } from '../node_modules/wasmcart/src/CartHost.js';
import { deflateSync } from 'node:zlib';
import { SoftGL } from './softgl.mjs';

function crc32(buf) {
  let c, crc = 0xffffffff;
  for (let n = 0; n < buf.length; n++) {
    c = (crc ^ buf[n]) & 0xff;
    for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
    crc = (crc >>> 8) ^ c;
  }
  return (crc ^ 0xffffffff) >>> 0;
}
function chunk(type, data) {
  const out = Buffer.alloc(12 + data.length);
  out.writeUInt32BE(data.length, 0);
  out.write(type, 4, 'ascii');
  data.copy(out, 8);
  out.writeUInt32BE(crc32(out.subarray(4, 8 + data.length)), 8 + data.length);
  return out;
}
// RGB PNG from top-down RGBA rows
function png(rgba, w, h) {
  const raw = Buffer.alloc((w * 3 + 1) * h);
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
    const s = (y * w + x) * 4, d = y * (w * 3 + 1) + 1 + x * 3;
    raw[d] = rgba[s]; raw[d + 1] = rgba[s + 1]; raw[d + 2] = rgba[s + 2];
  }
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(w, 0); ihdr.writeUInt32BE(h, 4); ihdr[8] = 8; ihdr[9] = 2;
  return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ihdr),
    chunk('IDAT', deflateSync(raw)), chunk('IEND', Buffer.alloc(0))]);
}

const [cart, prefix, ...frameArgs] = process.argv.slice(2);
const shots = frameArgs.map(Number).sort((a, b) => a - b);
const gl = new SoftGL(1280, 720);
const host = new CartHost();
await host.load(new Uint8Array(readFileSync(cart)), { deterministic: { seed: 1 }, glBackend: gl });
const last = shots[shots.length - 1];
for (let f = 1; f <= last; f++) {
  gl.draw = shots.includes(f);
  host.runFrame([{ connected: true, buttons: 0 }]);
  if (!gl.draw) continue;
  // the host keeps the cart drawing into its redirect framebuffer: read that
  const s = (gl.drawFb && gl.drawFb.color && gl.drawFb.color.data) ? gl.drawFb.color : gl.screen, out = new Uint8Array(s.w * s.h * 4);
  for (let y = 0; y < s.h; y++) {
    for (let x = 0; x < s.w; x++) {
      const si = ((s.h - 1 - y) * s.w + x) * 4, di = (y * s.w + x) * 4;
      out[di] = s.data[si]; out[di + 1] = s.data[si + 1]; out[di + 2] = s.data[si + 2]; out[di + 3] = 255;
    }
  }
  writeFileSync(`${prefix}-${f}.png`, png(out, s.w, s.h));
  const dbg = (host.readDebugState?.() || []).map((d) => ({ name: d.name, value: JSON.stringify(host.readDebugValue(d.name).value ?? host.readDebugValue(d.name).values) }));
  console.log(`frame ${f}: ${dbg.map((d) => `${d.name}=${d.value}`).join(' ')}`);
}
