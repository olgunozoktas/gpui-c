/**
 * GPUI-C Zero-Dependency Browser ES Module Host (Web ABI v2)
 * - Verifies SHA-256 against manifest.json BEFORE WebAssembly.instantiate
 * - Scalar fallback ONLY for genuine SIMD128 capability absence (NEVER on integrity error!)
 * - Multi-instance canvas mounting (zero global singleton)
 * - Event-driven requestAnimationFrame (stops immediately when idle; zero permanent rAF loop)
 * - Safe linear-memory view recreation on memory.grow / resize
 * - DOM-safe textContent APIs, no dynamic code execution, zero external CDN
 */

const EXPECTED_ABI_VERSION = 2;

export function detectWasmSimd128() {
  try {
    return WebAssembly.validate(
      new Uint8Array([
        0x00, 0x61, 0x73, 0x6d, 0x01, 0x00, 0x00, 0x00,
        0x01, 0x05, 0x01, 0x60, 0x00, 0x01, 0x7b,
        0x03, 0x02, 0x01, 0x00,
        0x0a, 0x0a, 0x01, 0x08, 0x00, 0x41, 0x00, 0xfd, 0x0f, 0xfd, 0x62, 0x0b
      ])
    );
  } catch {
    return false;
  }
}

async function sha256Hex(buffer) {
  if (globalThis.crypto && globalThis.crypto.subtle) {
    const hashBuf = await globalThis.crypto.subtle.digest("SHA-256", buffer);
    return Array.from(new Uint8Array(hashBuf))
      .map((b) => b.toString(16).padStart(2, "0"))
      .join("");
  }
  return null;
}

const A11Y_ROLE_NAMES = [
  "region", "group", "button", "checkbox", "switch", "radio",
  "slider", "textbox", "tab", "list", "table", "dialog", "status", "progressbar"
];

export async function loadGpuiWasmModule(options = {}) {
  const baseDir = (options.baseDir || ".").replace(/\/$/, "");
  const forceScalar = Boolean(options.forceScalar);
  const simdSupported = !forceScalar && detectWasmSimd128();
  const variant = simdSupported ? "simd128" : "scalar";

  let manifest = null;
  if (options.verifyManifest !== false) {
    const mResp = await fetch(`${baseDir}/manifest.json`, { credentials: "same-origin" });
    if (!mResp.ok) {
      throw new Error(`GPUI-C manifest fetch failed (HTTP ${mResp.status})`);
    }
    manifest = await mResp.json();
    if (manifest.wasm_abi_version !== EXPECTED_ABI_VERSION) {
      throw new Error(`GPUI-C ABI mismatch in manifest: expected ${EXPECTED_ABI_VERSION}, got ${manifest.wasm_abi_version}`);
    }
    const expectedHash = manifest[variant] && manifest[variant].sha256;
    if (typeof expectedHash !== "string" || !/^[0-9a-f]{64}$/i.test(expectedHash)) {
      throw new Error(`GPUI-C manifest missing valid 64-hex SHA-256 for variant ${variant}`);
    }
  }

  const wasmFile = manifest ? manifest[variant].file : (simdSupported ? "gpui-c-simd128.wasm" : "gpui-c-scalar.wasm");
  const resp = await fetch(`${baseDir}/${wasmFile}`, { credentials: "same-origin" });
  if (!resp.ok) {
    throw new Error(`GPUI-C WASM fetch failed for ${wasmFile} (HTTP ${resp.status})`);
  }
  const bytes = await resp.arrayBuffer();

  if (options.verifyManifest !== false && manifest) {
    const actual = await sha256Hex(bytes);
    if (actual === null) {
      if (!options.allowInsecureNoSubtleCrypto) {
        throw new Error("GPUI-C INTEGRITY FAILURE: Web Crypto crypto.subtle unavailable; refusing unverified WASM instantiation");
      }
    } else if (actual.toLowerCase() !== manifest[variant].sha256.toLowerCase()) {
      throw new Error(`GPUI-C INTEGRITY FAILURE for ${wasmFile}: expected ${manifest[variant].sha256}, got ${actual}`);
    }
  }

  const imports = { env: { now_ms: () => performance.now() } };
  const { instance } = await WebAssembly.instantiate(bytes, imports);
  const ex = instance.exports;
  if (typeof ex.gpui_web_abi_version !== "function" || ex.gpui_web_abi_version() !== EXPECTED_ABI_VERSION) {
    throw new Error("GPUI-C WASM ABI version mismatch after instantiation");
  }

  return new GpuiWasmRuntime(ex, {
    variant,
    wasmFile,
    wasmBytes: bytes.byteLength,
    manifest,
    hasSimd128: Boolean(ex.gpui_web_has_simd128()),
    hasGsap: typeof ex.gpui_web_gsap_enabled === "function" && ex.gpui_web_gsap_enabled() === 1
  });
}

function canvasSize(width, height) {
  return [
    Math.max(240, Math.min(2560, Math.round(width))),
    Math.max(160, Math.min(1600, Math.round(height)))
  ];
}

export class GpuiWasmRuntime {
  constructor(exports, meta) {
    this.exports = exports;
    this.meta = meta;
    this._decoder = new TextDecoder("utf-8");
  }

  readCString(ptr) {
    if (!ptr) return "";
    const mem = new Uint8Array(this.exports.memory.buffer);
    let end = ptr;
    while (end < mem.length && mem[end] !== 0) end++;
    return this._decoder.decode(mem.subarray(ptr, end));
  }

  mountCanvas(canvas, opts = {}) {
    const dpr = Math.min(window.devicePixelRatio || 1, 2);
    const [width, height] = canvasSize(opts.width || canvas.width || 800, opts.height || canvas.height || 500);
    const ctx = canvas.getContext("2d", { alpha: false });
    if (!ctx) throw new Error("GPUI-C requires a canvas with an available 2D context");
    const handle = this.exports.gpui_web_create(width, height, dpr);
    if (!handle) {
      throw new Error("gpui_web_create returned invalid handle (OOM or max instances)");
    }
    try {
      canvas.width = width;
      canvas.height = height;
      if (typeof opts.sceneId === "number") {
        this.exports.gpui_web_select_scene(handle, opts.sceneId);
      }
      return new GpuiCanvasInstance(this, handle, canvas, opts, ctx);
    } catch (error) {
      this.exports.gpui_web_destroy(handle);
      throw error;
    }
  }
}

export class GpuiCanvasInstance {
  constructor(runtime, handle, canvas, opts = {}, ctx = canvas.getContext("2d", { alpha: false })) {
    this.rt = runtime;
    this.ex = runtime.exports;
    this.handle = handle;
    this.canvas = canvas;
    this.ctx = ctx;
    this.a11yRoot = opts.a11yRoot || null;
    this.onFrame = opts.onFrame || null;
    this.measureHash = opts.measureHash ?? true;
    this._rafId = 0;
    this._destroyed = false;
    this._down = false;
    this._lastX = 0;
    this._lastY = 0;
    this._listeners = [];

    try {
      this._bindEvents();
      const rc = this.stepNow(performance.now());
      if (rc < 0) throw new Error(`GPUI-C initial frame failed (${rc})`);
      if ((rc & 1) === 0) {
        this._present();
        this._syncA11y();
      }
    } catch (error) {
      this._detach();
      throw error;
    }
  }

  _addListener(target, type, fn, opt) {
    target.addEventListener(type, fn, opt);
    this._listeners.push([target, type, fn, opt]);
  }

  _canvasCoords(ev) {
    const r = this.canvas.getBoundingClientRect();
    const sx = r.width > 0 ? this.canvas.width / r.width : 1;
    const sy = r.height > 0 ? this.canvas.height / r.height : 1;
    return [(ev.clientX - r.left) * sx, (ev.clientY - r.top) * sy];
  }

  _bindEvents() {
    this._addListener(this.canvas, "pointermove", (ev) => {
      const [x, y] = this._canvasCoords(ev);
      this._lastX = x;
      this._lastY = y;
      this.ex.gpui_web_pointer(this.handle, x, y, this._down ? 1 : 0, 0);
      this.requestFrame();
    });
    this._addListener(this.canvas, "pointerdown", (ev) => {
      this._down = true;
      const [x, y] = this._canvasCoords(ev);
      this._lastX = x;
      this._lastY = y;
      this.ex.gpui_web_pointer(this.handle, x, y, 1, 1);
      this.requestFrame();
    });
    const releasePointer = () => {
      if (this._down) {
        this._down = false;
        this.ex.gpui_web_pointer(this.handle, this._lastX, this._lastY, 0, 0);
        this.requestFrame();
      }
    };
    this._addListener(window, "pointerup", releasePointer);
    this._addListener(window, "pointercancel", releasePointer);
    this._addListener(this.canvas, "pointerleave", () => {
      if (this._down) return;
      this.ex.gpui_web_pointer(this.handle, -1, -1, 0, 0);
      this.requestFrame();
    });
    this._addListener(this.canvas, "wheel", (ev) => {
      const wantsCapture = this.canvas.dataset.captureWheel === "1" || ev.ctrlKey || ev.metaKey;
      if (wantsCapture) {
        ev.preventDefault();
        this.ex.gpui_web_wheel(this.handle, ev.deltaY);
        this.requestFrame();
      }
    }, { passive: false });
    this._addListener(this.canvas, "keydown", (ev) => {
      if (ev.key === "Backspace") {
        ev.preventDefault();
        this.ex.gpui_web_key_char(this.handle, 8);
        this.requestFrame();
      } else if (ev.key.length === 1 && !ev.ctrlKey && !ev.metaKey) {
        this.ex.gpui_web_key_char(this.handle, ev.key.charCodeAt(0));
        this.requestFrame();
      }
    });
  }

  selectScene(sceneId) {
    if (this._destroyed) return;
    this.ex.gpui_web_select_scene(this.handle, sceneId);
    this.requestFrame();
  }

  setPropI32(propId, val) {
    if (this._destroyed) return;
    this.ex.gpui_web_set_prop_i32(this.handle, propId, val | 0);
    this.requestFrame();
  }

  setPropF32(propId, val) {
    if (this._destroyed) return;
    this.ex.gpui_web_set_prop_f32(this.handle, propId, Number(val));
    this.requestFrame();
  }

  getPropI32(propId) { return this._destroyed ? 0 : this.ex.gpui_web_get_prop_i32(this.handle, propId); }
  getPropF32(propId) { return this._destroyed ? 0 : this.ex.gpui_web_get_prop_f32(this.handle, propId); }

  triggerAction(actionId) {
    if (this._destroyed) return;
    this.ex.gpui_web_action(this.handle, actionId);
    this.requestFrame();
  }

  resize(width, height) {
    if (this._destroyed) return;
    if (!Number.isFinite(width) || !Number.isFinite(height)) return;
    const [w, h] = canvasSize(width, height);
    if (this.canvas.width === w && this.canvas.height === h) return;
    const rc = this.ex.gpui_web_resize(this.handle, w, h, Math.min(window.devicePixelRatio || 1, 2));
    if (rc !== 0) return;
    this.canvas.width = w;
    this.canvas.height = h;
    this.requestFrame();
  }

  requestFrame() {
    if (this._destroyed || this._rafId !== 0) return;
    this._rafId = requestAnimationFrame((ts) => {
      this._rafId = 0;
      this.stepNow(ts);
    });
  }

  stepNow(nowMs) {
    if (this._destroyed) return 0;
    const rc = this.ex.gpui_web_step(this.handle, nowMs);
    if (rc < 0) return rc;
    const rendered = (rc & 1) !== 0;
    const needsNext = (rc & 2) !== 0;

    if (rendered) {
      this._present();
      this._syncA11y();
    }
    if (this.onFrame) {
      this.onFrame({
        handle: this.handle,
        rendered,
        needsNext,
        frameMs: this.ex.gpui_web_last_frame_ms(this.handle),
        allocs: this.ex.gpui_web_last_frame_allocs(this.handle),
        idleSkips: this.ex.gpui_web_idle_skips(this.handle),
        fbHash: this.measureHash ? this.ex.gpui_web_fb_hash_lo(this.handle) >>> 0 : 0,
        a11yCount: this.ex.gpui_web_a11y_count(this.handle)
      });
    }
    if (needsNext) {
      this.requestFrame();
    }
    return rc;
  }

  _present() {
    const ptr = this.ex.gpui_web_fb_ptr(this.handle) >>> 0;
    const w = this.ex.gpui_web_fb_width(this.handle) >>> 0;
    const h = this.ex.gpui_web_fb_height(this.handle) >>> 0;
    const byteLen = w * h * 4;
    if (!ptr || !w || !h) return;
    const buf = this.ex.memory.buffer;
    if (ptr + byteLen > buf.byteLength) return;
    /* Recreate typed view fresh on every present so memory.grow never uses detached buffer */
    const view = new Uint8ClampedArray(buf, ptr, byteLen);
    if (this.canvas.width !== w || this.canvas.height !== h) {
      this.canvas.width = w;
      this.canvas.height = h;
    }
    this.ctx.putImageData(new ImageData(view, w, h), 0, 0);
  }

  _syncA11y() {
    if (!this.a11yRoot) return;
    const count = this.ex.gpui_web_a11y_count(this.handle) >>> 0;
    const frag = document.createDocumentFragment();
    for (let i = 0; i < count; i++) {
      const roleIdx = this.ex.gpui_web_a11y_role(this.handle, i) >>> 0;
      const flags = this.ex.gpui_web_a11y_flags(this.handle, i) >>> 0;
      const label = this.rt.readCString(this.ex.gpui_web_a11y_label_ptr(this.handle, i) >>> 0);
      const el = document.createElement("div");
      const role = A11Y_ROLE_NAMES[roleIdx] || "generic";
      el.setAttribute("role", role);
      el.setAttribute("aria-label", label);
      if (flags & 2) el.setAttribute("aria-disabled", "true");
      if (role === "tab") {
        el.setAttribute("aria-selected", String(Boolean(flags & 4)));
      } else if (role === "checkbox" || role === "switch" || role === "radio") {
        el.setAttribute("aria-checked", String(Boolean(flags & 4)));
      } else if (role === "button" && (flags & 8)) {
        el.setAttribute("aria-expanded", "true");
      }
      el.textContent = label;
      frag.appendChild(el);
    }
    this.a11yRoot.replaceChildren(frag);
  }

  _detach() {
    this._destroyed = true;
    if (this._rafId !== 0) {
      cancelAnimationFrame(this._rafId);
      this._rafId = 0;
    }
    for (const [target, type, fn, opt] of this._listeners) {
      target.removeEventListener(type, fn, opt);
    }
    this._listeners.length = 0;
  }

  destroy() {
    if (this._destroyed) return;
    this._detach();
    this.ex.gpui_web_destroy(this.handle);
    this.handle = 0;
  }
}
