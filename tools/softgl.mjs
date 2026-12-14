// SoftGL: a small software stand-in for a WebGL2 context, for rendering
// wasmcart GL carts headlessly where no GPU or GL driver exists. It covers
// what 2D quad renderers use (one textured, vertex-coloured triangle
// program, alpha blending, texture-backed framebuffers, blits, readPixels)
// and treats everything else as a no-op. It rasterizes only while `draw` is
// true, so a long run costs little until the frame you want to look at.
//
// The fragment stage is the one both games' shaders compute:
//   colour = v_color * texture(u_tex, v_uv)            (no u_textured uniform)
//   u_textured 0: v_color, 1: v_color * texel, 2: alpha *= texel.r

const C = {
  DEPTH_BUFFER_BIT: 0x100, STENCIL_BUFFER_BIT: 0x400, COLOR_BUFFER_BIT: 0x4000,
  TRIANGLES: 4, TRIANGLE_STRIP: 5, ZERO: 0, ONE: 1, SRC_ALPHA: 0x302, ONE_MINUS_SRC_ALPHA: 0x303,
  BLEND: 0xBE2, SCISSOR_TEST: 0xC11, DEPTH_TEST: 0xB71, CULL_FACE: 0xB44, STENCIL_TEST: 0xB90,
  VIEWPORT: 0xBA2, SCISSOR_BOX: 0xC10, COLOR_CLEAR_VALUE: 0xC22, UNPACK_ALIGNMENT: 0xCF5, PACK_ALIGNMENT: 0xD05,
  MAX_TEXTURE_SIZE: 0xD33, MAX_VIEWPORT_DIMS: 0xD3A, TEXTURE_2D: 0xDE1, BYTE: 0x1400, UNSIGNED_BYTE: 0x1401,
  UNSIGNED_SHORT: 0x1403, INT: 0x1404, UNSIGNED_INT: 0x1405, FLOAT: 0x1406, ALPHA: 0x1906, RGB: 0x1907,
  RGBA: 0x1908, LUMINANCE: 0x1909, LUMINANCE_ALPHA: 0x190A, RED: 0x1903, R8: 0x8229, RGBA8: 0x8058, RGB8: 0x8051,
  VENDOR: 0x1F00, RENDERER: 0x1F01, VERSION: 0x1F02, SHADING_LANGUAGE_VERSION: 0x8B8C,
  NEAREST: 0x2600, LINEAR: 0x2601, TEXTURE_MAG_FILTER: 0x2800, TEXTURE_MIN_FILTER: 0x2801,
  TEXTURE_WRAP_S: 0x2802, TEXTURE_WRAP_T: 0x2803, CLAMP_TO_EDGE: 0x812F, TEXTURE0: 0x84C0,
  ACTIVE_TEXTURE: 0x84E0, TEXTURE_BINDING_2D: 0x8069, ARRAY_BUFFER: 0x8892, ELEMENT_ARRAY_BUFFER: 0x8893,
  STATIC_DRAW: 0x88E4, DYNAMIC_DRAW: 0x88E8, STREAM_DRAW: 0x88E0, FRAGMENT_SHADER: 0x8B30, VERTEX_SHADER: 0x8B31,
  COMPILE_STATUS: 0x8B81, LINK_STATUS: 0x8B82, VALIDATE_STATUS: 0x8B83, ACTIVE_UNIFORMS: 0x8B86,
  ACTIVE_ATTRIBUTES: 0x8B89, ACTIVE_UNIFORM_BLOCKS: 0x8A36, CURRENT_PROGRAM: 0x8B8D,
  FLOAT_VEC2: 0x8B50, FLOAT_VEC3: 0x8B51, FLOAT_VEC4: 0x8B52, FLOAT_MAT4: 0x8B5C, SAMPLER_2D: 0x8B5E,
  FRAMEBUFFER: 0x8D40, RENDERBUFFER: 0x8D41, READ_FRAMEBUFFER: 0x8CA8, DRAW_FRAMEBUFFER: 0x8CA9,
  FRAMEBUFFER_BINDING: 0x8CA6, READ_FRAMEBUFFER_BINDING: 0x8CAA, RENDERBUFFER_BINDING: 0x8CA7,
  FRAMEBUFFER_COMPLETE: 0x8CD5, COLOR_ATTACHMENT0: 0x8CE0, DEPTH_ATTACHMENT: 0x8D00,
  STENCIL_ATTACHMENT: 0x8D20, DEPTH_STENCIL_ATTACHMENT: 0x821A, DEPTH24_STENCIL8: 0x88F0,
  DEPTH_COMPONENT16: 0x81A5, NO_ERROR: 0, ARRAY_BUFFER_BINDING: 0x8894, VERTEX_ARRAY_BINDING: 0x85B5,
  MAX_VERTEX_ATTRIBS: 0x8869, MAX_TEXTURE_IMAGE_UNITS: 0x8872, MAX_COMBINED_TEXTURE_IMAGE_UNITS: 0x8B4D,
  MAX_RENDERBUFFER_SIZE: 0x84E8, MAX_SAMPLES: 0x8D57, SAMPLES: 0x80A9, BLEND_SRC_RGB: 0x80C9,
};
const UNIFORM_TYPES = { sampler2D: C.SAMPLER_2D, int: C.INT, float: C.FLOAT, vec2: C.FLOAT_VEC2, vec3: C.FLOAT_VEC3, vec4: C.FLOAT_VEC4, mat4: C.FLOAT_MAT4 };

function declarations(src, kind) {
  const out = [];
  const re = new RegExp(`(?:^|[;\\n])\\s*(?:layout\\s*\\([^)]*\\)\\s*)?${kind}\\s+(?:(?:lowp|mediump|highp)\\s+)?(\\w+)\\s+(\\w+)`, 'g');
  let m;
  while ((m = re.exec(src))) out.push({ type: m[1], name: m[2] });
  return out;
}

class Texture {
  constructor() { this.w = 0; this.h = 0; this.data = new Uint8Array(0); this.min = C.NEAREST; this.mag = C.LINEAR; }
}

export class SoftGL {
  constructor(width, height) {
    this.drawingBufferWidth = width;
    this.drawingBufferHeight = height;
    this.draw = false;
    this.screen = { w: width, h: height, data: new Uint8Array(width * height * 4) };
    this.vao0 = this.createVertexArray();
    this.vao = this.vao0;
    this.arrayBuffer = null;
    this.program = null;
    this.units = [];
    this.unit = 0;
    this.drawFb = null; this.readFb = null; this.rb = null;
    this.vp = [0, 0, width, height];
    this.sc = [0, 0, width, height];
    this.clearValue = [0, 0, 0, 0];
    this.caps = new Set();
    this.unpackAlign = 4;
    Object.assign(this, C);
    return new Proxy(this, {
      get(t, k) {
        if (k in t) return t[k];
        if (typeof k === 'string' && /^[A-Z][A-Z0-9_]*$/.test(k)) return 0;
        if (typeof k === 'string') return () => null;   // unsupported call: no-op
        return undefined;
      },
    });
  }

  // ── plumbing ─────────────────────────────────────────────────────────
  getExtension() { return null; }
  getSupportedExtensions() { return []; }
  getContextAttributes() { return { alpha: true, depth: true, stencil: true, antialias: false, premultipliedAlpha: true, preserveDrawingBuffer: true }; }
  isContextLost() { return false; }
  getError() { return 0; }
  finish() {} flush() {}
  getShaderPrecisionFormat() { return { rangeMin: 127, rangeMax: 127, precision: 23 }; }
  getParameter(p) {
    switch (p) {
      case C.VIEWPORT: return new Int32Array(this.vp);
      case C.SCISSOR_BOX: return new Int32Array(this.sc);
      case C.COLOR_CLEAR_VALUE: return new Float32Array(this.clearValue);
      case C.FRAMEBUFFER_BINDING: return this.drawFb;
      case C.READ_FRAMEBUFFER_BINDING: return this.readFb;
      case C.RENDERBUFFER_BINDING: return this.rb;
      case C.TEXTURE_BINDING_2D: return this.units[this.unit] || null;
      case C.ACTIVE_TEXTURE: return C.TEXTURE0 + this.unit;
      case C.ARRAY_BUFFER_BINDING: return this.arrayBuffer;
      case C.CURRENT_PROGRAM: return this.program;
      case C.VERTEX_ARRAY_BINDING: return this.vao === this.vao0 ? null : this.vao;
      case C.MAX_TEXTURE_SIZE: case C.MAX_RENDERBUFFER_SIZE: return 8192;
      case C.MAX_VIEWPORT_DIMS: return new Int32Array([8192, 8192]);
      case C.MAX_VERTEX_ATTRIBS: return 16;
      case C.MAX_TEXTURE_IMAGE_UNITS: case C.MAX_COMBINED_TEXTURE_IMAGE_UNITS: return 16;
      case C.UNPACK_ALIGNMENT: return this.unpackAlign;
      case C.VERSION: return 'WebGL 2.0 (SoftGL)';
      case C.SHADING_LANGUAGE_VERSION: return 'WebGL GLSL ES 3.00 (SoftGL)';
      case C.VENDOR: case C.RENDERER: return 'SoftGL';
      default: return 0;
    }
  }
  enable(c) { this.caps.add(c); }
  disable(c) { this.caps.delete(c); }
  isEnabled(c) { return this.caps.has(c); }
  viewport(x, y, w, h) { this.vp = [x, y, w, h]; }
  scissor(x, y, w, h) { this.sc = [x, y, w, h]; }
  clearColor(r, g, b, a) { this.clearValue = [r, g, b, a]; }
  blendFunc(s, d) { this.blend = [s, d]; }
  pixelStorei(p, v) { if (p === C.UNPACK_ALIGNMENT) this.unpackAlign = v; }

  // ── shaders ──────────────────────────────────────────────────────────
  createShader(type) { return { type, src: '' }; }
  shaderSource(s, src) { s.src = src; }
  getShaderSource(s) { return s.src; }
  compileShader() {}
  getShaderParameter(s, p) { return p === C.COMPILE_STATUS ? true : p === 0x8B4F ? s.type : 0; }
  getShaderInfoLog() { return ''; }
  deleteShader() {}
  isShader(s) { return !!s && 'src' in s; }
  createProgram() { return { shaders: [], bound: new Map(), attribs: new Map(), uniforms: [], values: new Map() }; }
  attachShader(p, s) { p.shaders.push(s); }
  detachShader() {}
  bindAttribLocation(p, i, name) { p.bound.set(name, i); }
  linkProgram(p) {
    const vs = p.shaders.find((s) => s.type === C.VERTEX_SHADER)?.src || '';
    const all = p.shaders.map((s) => s.src).join('\n');
    p.textured = /u_textured/.test(all) ? 'mode' : 'always';
    p.attribList = declarations(vs, 'in').concat(declarations(vs, 'attribute'));
    const used = new Set(p.bound.values());
    let next = 0;
    for (const a of p.attribList) {
      if (p.bound.has(a.name)) { p.attribs.set(a.name, p.bound.get(a.name)); continue; }
      while (used.has(next)) next++;
      p.attribs.set(a.name, next); used.add(next);
    }
    const seen = new Set();
    p.uniforms = [];
    for (const u of declarations(all, 'uniform')) {
      if (seen.has(u.name)) continue;
      seen.add(u.name);
      p.uniforms.push(u);
    }
  }
  validateProgram() {}
  getProgramParameter(p, q) {
    if (q === C.LINK_STATUS || q === C.VALIDATE_STATUS) return true;
    if (q === C.ACTIVE_UNIFORMS) return p.uniforms.length;
    if (q === C.ACTIVE_ATTRIBUTES) return p.attribList.length;
    return 0;
  }
  getProgramInfoLog() { return ''; }
  getActiveUniform(p, i) { const u = p.uniforms[i]; return u && { name: u.name, type: UNIFORM_TYPES[u.type] || C.FLOAT, size: 1 }; }
  getActiveAttrib(p, i) { const a = p.attribList[i]; return a && { name: a.name, type: UNIFORM_TYPES[a.type] || C.FLOAT, size: 1 }; }
  getAttribLocation(p, name) { return p.attribs.has(name) ? p.attribs.get(name) : -1; }
  getUniformLocation(p, name) { return p.uniforms.some((u) => u.name === name) ? { p, name } : null; }
  useProgram(p) { this.program = p; }
  deleteProgram() {}
  isProgram(p) { return !!p && 'shaders' in p; }
  uniform1i(l, v) { if (l) l.p.values.set(l.name, v); }
  uniform1f(l, v) { if (l) l.p.values.set(l.name, v); }

  // ── buffers and vertex arrays ────────────────────────────────────────
  createBuffer() { return { data: new Uint8Array(0) }; }
  deleteBuffer() {}
  isBuffer(b) { return !!b && 'data' in b && !('w' in b); }
  bindBuffer(t, b) { if (t === C.ARRAY_BUFFER) this.arrayBuffer = b; else if (t === C.ELEMENT_ARRAY_BUFFER) this.vao.elements = b; }
  bufferData(t, src, usage) {
    const b = t === C.ARRAY_BUFFER ? this.arrayBuffer : this.vao.elements;
    if (!b) return;
    if (typeof src === 'number') b.data = new Uint8Array(src);
    else b.data = new Uint8Array(src.buffer ? src.buffer.slice(src.byteOffset, src.byteOffset + src.byteLength) : src);
  }
  bufferSubData(t, offset, src) {
    const b = t === C.ARRAY_BUFFER ? this.arrayBuffer : this.vao.elements;
    if (!b) return;
    const bytes = new Uint8Array(src.buffer, src.byteOffset, src.byteLength);
    if (offset + bytes.length > b.data.length) { const n = new Uint8Array(offset + bytes.length); n.set(b.data); b.data = n; }
    b.data.set(bytes, offset);
  }
  createVertexArray() { return { attribs: [], elements: null }; }
  deleteVertexArray() {}
  bindVertexArray(v) { this.vao = v || this.vao0; }
  enableVertexAttribArray(i) { (this.vao.attribs[i] ||= {}).enabled = true; }
  disableVertexAttribArray(i) { (this.vao.attribs[i] ||= {}).enabled = false; }
  vertexAttribPointer(i, size, type, normalized, stride, offset) {
    const a = (this.vao.attribs[i] ||= {});
    Object.assign(a, { buffer: this.arrayBuffer, size, type, normalized, stride, offset });
  }

  // ── textures, renderbuffers, framebuffers ────────────────────────────
  createTexture() { return new Texture(); }
  deleteTexture() {}
  isTexture(t) { return t instanceof Texture; }
  activeTexture(u) { this.unit = u - C.TEXTURE0; }
  bindTexture(t, tex) { this.units[this.unit] = tex; }
  texParameteri(t, p, v) {
    const tex = this.units[this.unit];
    if (!tex) return;
    if (p === C.TEXTURE_MIN_FILTER) tex.min = v;
    if (p === C.TEXTURE_MAG_FILTER) tex.mag = v;
  }
  texParameterf(t, p, v) { this.texParameteri(t, p, v); }
  _expand(format, type, w, h, src) {
    const out = new Uint8Array(w * h * 4);
    if (!src) return out;
    const bpp = format === C.RGBA ? 4 : format === C.RGB ? 3 : format === C.LUMINANCE_ALPHA ? 2 : 1;
    const bytes = new Uint8Array(src.buffer, src.byteOffset, src.byteLength);
    const stride = Math.ceil((w * bpp) / this.unpackAlign) * this.unpackAlign;
    for (let y = 0; y < h; y++) {
      for (let x = 0; x < w; x++) {
        const s = y * stride + x * bpp, d = (y * w + x) * 4;
        switch (format) {
          case C.RGBA: out[d] = bytes[s]; out[d + 1] = bytes[s + 1]; out[d + 2] = bytes[s + 2]; out[d + 3] = bytes[s + 3]; break;
          case C.RGB: out[d] = bytes[s]; out[d + 1] = bytes[s + 1]; out[d + 2] = bytes[s + 2]; out[d + 3] = 255; break;
          case C.RED: out[d] = bytes[s]; out[d + 3] = 255; break;
          case C.LUMINANCE: out[d] = out[d + 1] = out[d + 2] = bytes[s]; out[d + 3] = 255; break;
          case C.ALPHA: out[d + 3] = bytes[s]; break;
          case C.LUMINANCE_ALPHA: out[d] = out[d + 1] = out[d + 2] = bytes[s]; out[d + 3] = bytes[s + 1]; break;
          default: throw new Error(`SoftGL: texture format 0x${format.toString(16)}`);
        }
      }
    }
    return out;
  }
  texImage2D(t, level, ifmt, w, h, border, format, type, src) {
    const tex = this.units[this.unit];
    if (!tex || level !== 0) return;
    tex.w = w; tex.h = h;
    tex.data = this._expand(format, type, w, h, src);
  }
  texSubImage2D(t, level, x0, y0, w, h, format, type, src) {
    const tex = this.units[this.unit];
    if (!tex || level !== 0) return;
    const px = this._expand(format, type, w, h, src);
    for (let y = 0; y < h; y++) tex.data.set(px.subarray(y * w * 4, (y + 1) * w * 4), ((y0 + y) * tex.w + x0) * 4);
  }
  texStorage2D(t, levels, ifmt, w, h) { const tex = this.units[this.unit]; if (tex) { tex.w = w; tex.h = h; tex.data = new Uint8Array(w * h * 4); } }
  generateMipmap() {}
  createRenderbuffer() { return { w: 0, h: 0, data: null, rb: true }; }
  deleteRenderbuffer() {}
  isRenderbuffer(r) { return !!r && r.rb; }
  bindRenderbuffer(t, r) { this.rb = r; }
  renderbufferStorage(t, fmt, w, h) {
    const r = this.rb; if (!r) return;
    r.w = w; r.h = h;
    r.data = fmt === C.RGBA8 || fmt === C.RGB8 || fmt === 0x8056 || fmt === 0x8D62 ? new Uint8Array(w * h * 4) : null;
  }
  renderbufferStorageMultisample(t, s, fmt, w, h) { this.renderbufferStorage(t, fmt, w, h); }
  createFramebuffer() { return { color: null, fb: true }; }
  deleteFramebuffer() {}
  isFramebuffer(f) { return !!f && f.fb; }
  bindFramebuffer(t, f) {
    if (t === C.FRAMEBUFFER || t === C.DRAW_FRAMEBUFFER) this.drawFb = f;
    if (t === C.FRAMEBUFFER || t === C.READ_FRAMEBUFFER) this.readFb = f;
  }
  _fbFor(t) { return t === C.READ_FRAMEBUFFER ? this.readFb : this.drawFb; }
  framebufferTexture2D(t, att, tt, tex) { const f = this._fbFor(t); if (f && att === C.COLOR_ATTACHMENT0) f.color = tex; }
  framebufferRenderbuffer(t, att, rt, r) { const f = this._fbFor(t); if (f && att === C.COLOR_ATTACHMENT0) f.color = r; }
  checkFramebufferStatus() { return C.FRAMEBUFFER_COMPLETE; }
  invalidateFramebuffer() {}
  drawBuffers() {} readBuffer() {}
  _target(f) {
    if (!f) return this.screen;
    const c = f.color;
    return c && c.data ? c : null;
  }

  // ── drawing ──────────────────────────────────────────────────────────
  clear(mask) {
    if (!(mask & C.COLOR_BUFFER_BIT) || !this.draw) return;
    const t = this._target(this.drawFb);
    if (!t) return;
    const v = this.clearValue.map((c) => Math.round(Math.min(Math.max(c, 0), 1) * 255));
    let [x0, y0, x1, y1] = [0, 0, t.w, t.h];
    if (this.caps.has(C.SCISSOR_TEST)) {
      x0 = Math.max(x0, this.sc[0]); y0 = Math.max(y0, this.sc[1]);
      x1 = Math.min(x1, this.sc[0] + this.sc[2]); y1 = Math.min(y1, this.sc[1] + this.sc[3]);
    }
    for (let y = y0; y < y1; y++) for (let x = x0; x < x1; x++) t.data.set(v, (y * t.w + x) * 4);
  }
  blitFramebuffer(sx0, sy0, sx1, sy1, dx0, dy0, dx1, dy1, mask) {
    if (!(mask & C.COLOR_BUFFER_BIT)) return;
    const s = this._target(this.readFb), d = this._target(this.drawFb);
    if (!s || !d || s === d) return;
    const dw = dx1 - dx0, dh = dy1 - dy0;
    for (let y = 0; y < Math.abs(dh); y++) {
      for (let x = 0; x < Math.abs(dw); x++) {
        const tx = dx0 + (dw < 0 ? -x - 1 : x), ty = dy0 + (dh < 0 ? -y - 1 : y);
        if (tx < 0 || ty < 0 || tx >= d.w || ty >= d.h) continue;
        const ux = sx0 + Math.floor(((x + 0.5) * (sx1 - sx0)) / Math.abs(dw));
        const uy = sy0 + Math.floor(((y + 0.5) * (sy1 - sy0)) / Math.abs(dh));
        if (ux < 0 || uy < 0 || ux >= s.w || uy >= s.h) continue;
        const si = (uy * s.w + ux) * 4, di = (ty * d.w + tx) * 4;
        d.data[di] = s.data[si]; d.data[di + 1] = s.data[si + 1]; d.data[di + 2] = s.data[si + 2]; d.data[di + 3] = s.data[si + 3];
      }
    }
  }
  readPixels(x, y, w, h, format, type, dst) {
    const s = this._target(this.readFb);
    if (!s || !dst) return;
    for (let j = 0; j < h; j++) for (let i = 0; i < w; i++) {
      const si = ((y + j) * s.w + x + i) * 4, di = (j * w + i) * 4;
      dst[di] = s.data[si]; dst[di + 1] = s.data[si + 1]; dst[di + 2] = s.data[si + 2]; dst[di + 3] = s.data[si + 3];
    }
  }
  drawArrays(mode, first, count) {
    const idx = []; for (let i = 0; i < count; i++) idx.push(first + i);
    this._draw(mode, idx);
  }
  drawElements(mode, count, type, offset) {
    if (!this.draw) return;
    const b = this.vao.elements;
    const dv = new DataView(b.data.buffer, b.data.byteOffset);
    const size = type === C.UNSIGNED_INT ? 4 : type === C.UNSIGNED_SHORT ? 2 : 1;
    const idx = new Array(count);
    for (let i = 0; i < count; i++) {
      const o = offset + i * size;
      idx[i] = size === 4 ? dv.getUint32(o, true) : size === 2 ? dv.getUint16(o, true) : dv.getUint8(o);
    }
    this._draw(mode, idx);
  }
  _fetch(loc, v, n, out) {
    const a = this.vao.attribs[loc];
    if (!a || !a.enabled || !a.buffer) { for (let i = 0; i < n; i++) out[i] = i === 3 ? 1 : 0; return; }
    const bytes = a.type === C.FLOAT ? 4 : a.type === C.UNSIGNED_SHORT || a.type === 0x1402 ? 2 : 1;
    const stride = a.stride || a.size * bytes;
    const dv = new DataView(a.buffer.data.buffer, a.buffer.data.byteOffset);
    for (let i = 0; i < n; i++) {
      if (i >= a.size) { out[i] = i === 3 ? 1 : 0; continue; }
      const o = a.offset + v * stride + i * bytes;
      let x;
      switch (a.type) {
        case C.FLOAT: x = dv.getFloat32(o, true); break;
        case C.UNSIGNED_BYTE: x = dv.getUint8(o); if (a.normalized) x /= 255; break;
        case C.BYTE: x = dv.getInt8(o); if (a.normalized) x = Math.max(x / 127, -1); break;
        case C.UNSIGNED_SHORT: x = dv.getUint16(o, true); if (a.normalized) x /= 65535; break;
        default: x = dv.getInt16(o, true); if (a.normalized) x = Math.max(x / 32767, -1);
      }
      out[i] = x;
    }
  }
  _draw(mode, idx) {
    if (!this.draw || !this.program) return;
    const target = this._target(this.drawFb);
    if (!target) return;
    const p = this.program;
    const lp = p.attribs.get('a_pos') ?? p.attribs.get('a_position') ?? 0;
    const lu = p.attribs.get('a_uv') ?? p.attribs.get('a_texcoord') ?? 1;
    const lc = p.attribs.get('a_color') ?? 2;
    const texUnit = p.values.get('u_tex') || 0;
    const tex = this.units[texUnit];
    const textured = p.textured === 'always' ? 1 : (p.values.get('u_textured') || 0);
    const verts = new Map();
    const vertex = (v) => {
      let r = verts.get(v);
      if (r) return r;
      const pos = [0, 0, 0, 0], uv = [0, 0, 0, 0], col = [0, 0, 0, 0];
      this._fetch(lp, v, 2, pos); this._fetch(lu, v, 2, uv); this._fetch(lc, v, 4, col);
      const [vx, vy, vw, vh] = this.vp;
      r = { x: (pos[0] + 1) * vw / 2 + vx, y: (pos[1] + 1) * vh / 2 + vy, a: [uv[0], uv[1], col[0], col[1], col[2], col[3]] };
      verts.set(v, r);
      return r;
    };
    let tris = [];
    if (mode === C.TRIANGLES) for (let i = 0; i + 2 < idx.length; i += 3) tris.push([idx[i], idx[i + 1], idx[i + 2]]);
    else if (mode === C.TRIANGLE_STRIP) for (let i = 0; i + 2 < idx.length; i++) tris.push(i % 2 ? [idx[i + 1], idx[i], idx[i + 2]] : [idx[i], idx[i + 1], idx[i + 2]]);
    else return;
    let clip = [0, 0, target.w, target.h];
    if (this.caps.has(C.SCISSOR_TEST)) clip = [Math.max(0, this.sc[0]), Math.max(0, this.sc[1]), Math.min(target.w, this.sc[0] + this.sc[2]), Math.min(target.h, this.sc[1] + this.sc[3])];
    const blend = this.caps.has(C.BLEND) && this.blend;
    for (const t of tris) this._triangle(vertex(t[0]), vertex(t[1]), vertex(t[2]), target, clip, tex, textured, blend);
  }
  _sample(tex, u, v, out) {
    if (!tex || !tex.w) { out[0] = out[1] = out[2] = 0; out[3] = 1; return; }
    const w = tex.w, h = tex.h, d = tex.data;
    // magnification vs minification: these carts draw at or above 1:1 per
    // texel, and both filters they set are NEAREST except render targets
    const filter = tex.mag;
    if (filter === C.NEAREST) {
      const x = Math.min(Math.max(Math.floor(u * w), 0), w - 1), y = Math.min(Math.max(Math.floor(v * h), 0), h - 1);
      const i = (y * w + x) * 4;
      out[0] = d[i] / 255; out[1] = d[i + 1] / 255; out[2] = d[i + 2] / 255; out[3] = d[i + 3] / 255;
      return;
    }
    const fx = u * w - 0.5, fy = v * h - 0.5;
    const x0 = Math.floor(fx), y0 = Math.floor(fy), ax = fx - x0, ay = fy - y0;
    const cx = (x) => Math.min(Math.max(x, 0), w - 1), cy = (y) => Math.min(Math.max(y, 0), h - 1);
    const i00 = (cy(y0) * w + cx(x0)) * 4, i10 = (cy(y0) * w + cx(x0 + 1)) * 4, i01 = (cy(y0 + 1) * w + cx(x0)) * 4, i11 = (cy(y0 + 1) * w + cx(x0 + 1)) * 4;
    for (let c = 0; c < 4; c++) {
      out[c] = ((d[i00 + c] * (1 - ax) + d[i10 + c] * ax) * (1 - ay) + (d[i01 + c] * (1 - ax) + d[i11 + c] * ax) * ay) / 255;
    }
  }
  _triangle(A, B, Cc, target, clip, tex, textured, blend) {
    let area = (B.x - A.x) * (Cc.y - A.y) - (B.y - A.y) * (Cc.x - A.x);
    if (area === 0) return;
    if (area < 0) { const t = B; B = Cc; Cc = t; area = -area; }
    const minX = Math.max(clip[0], Math.floor(Math.min(A.x, B.x, Cc.x))), maxX = Math.min(clip[2] - 1, Math.ceil(Math.max(A.x, B.x, Cc.x)));
    const minY = Math.max(clip[1], Math.floor(Math.min(A.y, B.y, Cc.y))), maxY = Math.min(clip[3] - 1, Math.ceil(Math.max(A.y, B.y, Cc.y)));
    if (minX > maxX || minY > maxY) return;
    // top-left fill rule (counter-clockwise, y up): an edge owns its pixels
    // if it is a left edge or a top edge
    const bias = (P, Q) => { const dy = Q.y - P.y, dx = Q.x - P.x; return (dy < 0 || (dy === 0 && dx < 0)) ? 0 : -1e-9; };
    const e = [[B, Cc], [Cc, A], [A, B]].map(([P, Q]) => ({ P, Q, b: bias(P, Q) }));
    const tx = [0, 0, 0, 0];
    const d = target.data, W = target.w;
    const [sb, db] = blend || [C.ONE, C.ZERO];
    for (let y = minY; y <= maxY; y++) {
      const py = y + 0.5;
      for (let x = minX; x <= maxX; x++) {
        const px = x + 0.5;
        const w = [0, 0, 0];
        let inside = true;
        for (let k = 0; k < 3; k++) {
          const { P, Q, b } = e[k];
          const f = (Q.x - P.x) * (py - P.y) - (Q.y - P.y) * (px - P.x);
          if (f < 0 || (f === 0 && b < 0)) { inside = false; break; }
          w[k] = f / area;
        }
        if (!inside) continue;
        const at = (i) => w[0] * A.a[i] + w[1] * B.a[i] + w[2] * Cc.a[i];
        let r = at(2), g = at(3), bl = at(4), al = at(5);
        if (textured === 1) { this._sample(tex, at(0), at(1), tx); r *= tx[0]; g *= tx[1]; bl *= tx[2]; al *= tx[3]; }
        else if (textured === 2) { this._sample(tex, at(0), at(1), tx); al *= tx[0]; }
        const i = (y * W + x) * 4;
        const src = [r, g, bl, al];
        for (let c = 0; c < 4; c++) {
          const dst = d[i + c] / 255;
          const fs = sb === C.SRC_ALPHA ? al : sb === C.ONE_MINUS_SRC_ALPHA ? 1 - al : sb === C.ONE ? 1 : 0;
          const fd = db === C.ONE_MINUS_SRC_ALPHA ? 1 - al : db === C.SRC_ALPHA ? al : db === C.ONE ? 1 : 0;
          const v = src[c] * fs + dst * fd;
          d[i + c] = Math.round(Math.min(Math.max(v, 0), 1) * 255);
        }
      }
    }
  }
}
