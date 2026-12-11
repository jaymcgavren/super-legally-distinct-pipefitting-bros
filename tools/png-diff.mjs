// Compare two same-size RGB PNGs written by tools/softgl-shots.mjs; print
// how many pixels differ and write a diff image (differences in red).
import { readFileSync, writeFileSync } from 'node:fs';
import { inflateSync, deflateSync } from 'node:zlib';
function read(path) {
  const b = readFileSync(path);
  let p = 8, w, h; const idat = [];
  while (p < b.length) {
    const len = b.readUInt32BE(p), type = b.toString('ascii', p + 4, p + 8), data = b.subarray(p + 8, p + 8 + len);
    if (type === 'IHDR') { w = data.readUInt32BE(0); h = data.readUInt32BE(4); }
    if (type === 'IDAT') idat.push(data);
    p += 12 + len;
  }
  const raw = inflateSync(Buffer.concat(idat));
  const rows = [];
  for (let y = 0; y < h; y++) rows.push(raw.subarray(y * (w * 3 + 1) + 1, (y + 1) * (w * 3 + 1)));  // filter 0 only
  return { w, h, rows, raw };
}
const [a, b, out] = process.argv.slice(2);
const A = read(a), B = read(b);
let diff = 0;
const raw = Buffer.from(A.raw);
let minX = 1e9, minY = 1e9, maxX = -1, maxY = -1;
for (let y = 0; y < A.h; y++) for (let x = 0; x < A.w; x++) {
  const i = x * 3, ra = A.rows[y], rb = B.rows[y];
  if (ra[i] !== rb[i] || ra[i + 1] !== rb[i + 1] || ra[i + 2] !== rb[i + 2]) {
    diff++;
    const o = y * (A.w * 3 + 1) + 1 + i; raw[o] = 255; raw[o + 1] = 0; raw[o + 2] = 0;
    minX = Math.min(minX, x); maxX = Math.max(maxX, x); minY = Math.min(minY, y); maxY = Math.max(maxY, y);
  }
}
console.log(`${b.split('/').pop()}: ${diff} pixels differ` + (diff ? ` (box x ${minX}-${maxX}, y ${minY}-${maxY} from top)` : ''));
if (diff && out) {
  const src = readFileSync(a);
  // rebuild with the new IDAT
  let p = 8; const parts = [src.subarray(0, 8)];
  while (p < src.length) {
    const len = src.readUInt32BE(p), type = src.toString('ascii', p + 4, p + 8);
    if (type === 'IHDR' || type === 'IEND') parts.push(src.subarray(p, p + 12 + len));
    if (type === 'IHDR') {
      const d = deflateSync(raw), c = Buffer.alloc(12 + d.length);
      c.writeUInt32BE(d.length, 0); c.write('IDAT', 4, 'ascii'); d.copy(c, 8);
      let crc = 0xffffffff; const s = c.subarray(4, 8 + d.length);
      for (const byte of s) { crc ^= byte; for (let k = 0; k < 8; k++) crc = crc & 1 ? 0xedb88320 ^ (crc >>> 1) : crc >>> 1; }
      c.writeUInt32BE((crc ^ 0xffffffff) >>> 0, 8 + d.length);
      parts.push(c);
    }
    p += 12 + len;
  }
  writeFileSync(out, Buffer.concat(parts));
}
