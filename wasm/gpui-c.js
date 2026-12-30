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
// BEGIN component catalog (scripts/component_contract.py)
const COMPONENTS = {
  100: {"id":"button","name":"Button","props":[{"id":12,"key":"variant","type":"select","kind":"i32","label":"Variant","default":0,"options":[{"v":0,"t":"Primary"},{"v":1,"t":"Secondary"},{"v":2,"t":"Ghost"},{"v":3,"t":"Danger"}]},{"id":2,"key":"disabled","type":"bool","kind":"i32","label":"Disabled","default":0},{"id":1,"key":"dark","type":"bool","kind":"i32","label":"Dark Theme","default":1}],"actions":[]},
  101: {"id":"checkbox","name":"Checkbox","props":[{"id":3,"key":"checked","type":"bool","kind":"i32","label":"Checked","default":1},{"id":1,"key":"dark","type":"bool","kind":"i32","label":"Dark Theme","default":1}],"actions":[]},
  102: {"id":"switch","name":"Switch","props":[{"id":4,"key":"on","type":"bool","kind":"i32","label":"Switch On","default":1},{"id":1,"key":"dark","type":"bool","kind":"i32","label":"Dark Theme","default":1}],"actions":[]},
  103: {"id":"slider","name":"Slider","props":[{"id":5,"key":"value","type":"range","kind":"f32","label":"Value","min":0,"max":100,"step":1,"default":64},{"id":6,"key":"min","type":"range","kind":"f32","label":"Min Bound","min":0,"max":45,"step":5,"default":0},{"id":7,"key":"max","type":"range","kind":"f32","label":"Max Bound","min":50,"max":200,"step":10,"default":100},{"id":1,"key":"dark","type":"bool","kind":"i32","label":"Dark Theme","default":1}],"actions":[]},
  104: {"id":"progress","name":"Progress","props":[{"id":8,"key":"fraction","type":"range","kind":"f32","label":"Fraction (0..1)","min":0,"max":1,"step":0.01,"default":0.64},{"id":1,"key":"dark","type":"bool","kind":"i32","label":"Dark Theme","default":1}],"actions":[]},
  105: {"id":"badge","name":"Badge","props":[{"id":1,"key":"dark","type":"bool","kind":"i32","label":"Dark Theme","default":1}],"actions":[]},
  106: {"id":"tabs","name":"Tabs","props":[{"id":9,"key":"tab","type":"select","kind":"i32","label":"Active Tab","default":0,"options":[{"v":0,"t":"Work"},{"v":1,"t":"Files"},{"v":2,"t":"Team"},{"v":3,"t":"Log"}]},{"id":1,"key":"dark","type":"bool","kind":"i32","label":"Dark Theme","default":1}],"actions":[]},
  107: {"id":"accordion","name":"Accordion","props":[{"id":10,"key":"expanded","type":"bool","kind":"i32","label":"Invite people","default":1},{"id":22,"key":"undo_expanded","type":"bool","kind":"i32","label":"Undo an edit","default":0},{"id":1,"key":"dark","type":"bool","kind":"i32","label":"Dark Theme","default":1}],"actions":[],"batchActions":["activateMany"]},
  108: {"id":"dialog","name":"Dialog","props":[{"id":11,"key":"open","type":"bool","kind":"i32","label":"Dialog Open","default":0},{"id":1,"key":"dark","type":"bool","kind":"i32","label":"Dark Theme","default":1}],"actions":[]},
  109: {"id":"toast","name":"Toast","props":[{"id":1,"key":"dark","type":"bool","kind":"i32","label":"Dark Theme","default":1}],"actions":[]},
  110: {"id":"virtual-list","name":"VirtualList (1M Rows)","props":[{"id":14,"key":"scroll","type":"range","kind":"f32","label":"Scroll Offset (px)","min":0,"max":23999784,"step":1,"default":0},{"id":1,"key":"dark","type":"bool","kind":"i32","label":"Dark Theme","default":1}],"actions":[],"nodeActions":{"list":["focus","scrollBy","scrollToRow"],"listitem":[]}},
  111: {"id":"data-table","name":"DataTable","props":[{"id":23,"key":"scroll","type":"range","kind":"f32","label":"Scroll offset (px)","min":0,"max":2399814,"step":1,"default":0},{"id":1,"key":"dark","type":"bool","kind":"i32","label":"Dark Theme","default":1}],"actions":[]},
  112: {"id":"code-editor","name":"CodeEditor","props":[{"id":1,"key":"dark","type":"bool","kind":"i32","label":"Dark Theme","default":1}],"actions":[{"id":13,"label":"Insert /* C23 */"},{"id":12,"label":"Backspace"}]},
  113: {"id":"dock","name":"Dock & Split Tree","props":[{"id":13,"key":"ratio","type":"range","kind":"f32","label":"Split Ratio","min":0.15,"max":0.85,"step":0.05,"default":0.34},{"id":1,"key":"dark","type":"bool","kind":"i32","label":"Dark Theme","default":1}],"actions":[]},
  114: {"id":"layout","name":"Flexbox Layout Engine","props":[{"id":16,"key":"gap","type":"range","kind":"f32","label":"Flex Gap (px)","min":0,"max":40,"step":2,"default":12},{"id":1,"key":"dark","type":"bool","kind":"i32","label":"Dark Theme","default":1}],"actions":[]},
  115: {"id":"text-engine","name":"Text & Glyph Atlas","props":[{"id":1,"key":"dark","type":"bool","kind":"i32","label":"Dark Theme","default":1}],"actions":[]},
  116: {"id":"reactive","name":"Reactive Entity DAG","props":[{"id":21,"key":"val","type":"range","kind":"i32","label":"Entity Value","min":0,"max":200,"step":1,"default":42},{"id":1,"key":"dark","type":"bool","kind":"i32","label":"Dark Theme","default":1}],"actions":[]},
  117: {"id":"theme","name":"Theme Tokens","props":[{"id":1,"key":"dark","type":"bool","kind":"i32","label":"Dark Mode","default":1}],"actions":[]},
  118: {"id":"accessibility","name":"Accessibility Tree","props":[{"id":3,"key":"checked","type":"bool","kind":"i32","label":"Checkbox Checked","default":1},{"id":1,"key":"dark","type":"bool","kind":"i32","label":"Dark Theme","default":1}],"actions":[]},
  119: {"id":"gsap-adapter","name":"GSAP-C Animation Lab","props":[{"id":17,"key":"duration","type":"range","kind":"f32","label":"Duration (s)","min":0.1,"max":2.5,"step":0.05,"default":0.65},{"id":18,"key":"ease","type":"select","kind":"i32","label":"Easing","default":8,"options":[{"v":0,"t":"Linear"},{"v":5,"t":"Power2.out"},{"v":8,"t":"Power3.out"},{"v":17,"t":"Expo.out"},{"v":23,"t":"Back.out"},{"v":26,"t":"Elastic.out"},{"v":29,"t":"Bounce.out"}]},{"id":19,"key":"repeat","type":"select","kind":"i32","label":"Repeat","default":0,"options":[{"v":0,"t":"0 (once)"},{"v":1,"t":"1"},{"v":2,"t":"2"}]},{"id":20,"key":"yoyo","type":"bool","kind":"i32","label":"Yoyo","default":0},{"id":15,"key":"reduced","type":"bool","kind":"i32","label":"Reduced Motion","default":0}],"actions":[{"id":7,"label":"Play / Toggle"},{"id":8,"label":"Pause"},{"id":9,"label":"Reverse"},{"id":10,"label":"Seek 50%"},{"id":11,"label":"Interrupt Mid-Flight"}]},
};
// END component catalog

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

function attr(el, key, value) {
  if (el.getAttribute(key) !== value) el.setAttribute(key, value);
}

const A11Y_ROLE_NAMES = [
  "region", "group", "button", "checkbox", "switch", "radio",
  "slider", "textbox", "tab", "list", "table", "dialog", "status", "progressbar", "listitem",
  "row", "columnheader", "cell"
];

export async function loadGpuiWasmModule(options = {}) {
  const baseDir = (options.baseDir || ".").replace(/\/$/, "");
  const forceScalar = Boolean(options.forceScalar);
  const simdSupported = !forceScalar && detectWasmSimd128();
  const variant = simdSupported ? "simd128" : "scalar";

  const pin = options.trustedSha256?.[variant];
  if (options.trustedSha256 !== undefined && !/^[0-9a-f]{64}$/.test(pin || ""))
    throw new Error("Expected pinned lowercase SHA-256 for the selected variant");
  // Keep pinned entry points and their cached resources in the same release.
  const version = pin ? "?v=" + pin : "";
  let manifest = null;
  if (options.verifyManifest !== false) {
    const mResp = await fetch(`${baseDir}/manifest.json${version}`, { credentials: "same-origin" });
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

  const wasmFile = simdSupported ? "gpui-c-simd128.wasm" : "gpui-c-scalar.wasm";
  if (manifest && manifest[variant].file !== wasmFile) throw new Error("Unexpected GPUI-C variant filename");
  const resp = await fetch(`${baseDir}/${wasmFile}${version}`, { credentials: "same-origin" });
  if (!resp.ok) {
    throw new Error(`GPUI-C WASM fetch failed for ${wasmFile} (HTTP ${resp.status})`);
  }
  const bytes = await resp.arrayBuffer();

  if (pin || manifest) {
    const actual = await sha256Hex(bytes);
    if (actual === null) {
      if (pin || !options.allowInsecureNoSubtleCrypto) {
        throw new Error("GPUI-C INTEGRITY FAILURE: Web Crypto crypto.subtle unavailable; refusing unverified WASM instantiation");
      }
    } else if (pin && actual !== pin) {
      throw new Error("GPUI-C INTEGRITY FAILURE: pinned WASM digest mismatch");
    } else if (manifest && actual.toLowerCase() !== manifest[variant].sha256.toLowerCase()) {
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

  readCString(ptr, mem = new Uint8Array(this.exports.memory.buffer)) {
    if (!ptr) return "";
    let end = ptr;
    while (end < mem.length && mem[end] !== 0) end++;
    return this._decoder.decode(mem.subarray(ptr, end));
  }

  mountCanvas(canvas, opts = {}) {
    const dpr = Math.min(window.devicePixelRatio || 1, 2);
    const [width, height] = canvasSize(opts.width || canvas.width || 800, opts.height || canvas.height || 500);
    const ctx = canvas.getContext("2d", { alpha: false });
    if (!ctx) throw new Error("GPUI-C requires a canvas with an available 2D context");
    const scene = opts.sceneId;
    const explicit = typeof scene === "number";
    const direct = explicit && typeof this.exports.gpui_web_create_scene === "function";
    const handle = direct ? this.exports.gpui_web_create_scene(width, height, dpr, scene)
                          : this.exports.gpui_web_create(width, height, dpr);
    if (!handle) {
      throw new Error("gpui_web_create returned invalid handle (OOM or max instances)");
    }
    try {
      canvas.width = width;
      canvas.height = height;
      if (explicit && !direct) {
        this.exports.gpui_web_select_scene(handle, scene);
      }
      return new GpuiCanvasInstance(this, handle, canvas, opts, ctx);
    } catch (error) {
      this.exports.gpui_web_destroy(handle);
      throw error;
    }
  }
}

let groupSerial = 0;
const documentDialogs = new WeakMap();

export class GpuiCanvasInstance {
  constructor(runtime, handle, canvas, opts = {}, ctx = canvas.getContext("2d", { alpha: false })) {
    this.rt = runtime;
    this.ex = runtime.exports;
    this.handle = handle;
    this.canvas = canvas;
    this.ctx = ctx;
    this.a11yRoot = opts.a11yRoot || canvas;
    this._dialogOverlay = opts.dialogOverlay === true && this.a11yRoot !== canvas;
    this._nodes = new Map();
    this._epoch = 0;
    this.onFrame = opts.onFrame || null;
    this.measureHash = opts.measureHash ?? true;
    this._rafId = 0;
    this._destroyed = false;
    this._down = false;
    this._lastX = 0;
    this._lastY = 0;
    this._listeners = [];

    try {
      this._setScene(opts.sceneId ?? 0);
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

  // Match the clipped body in the Showcase and the catalog inventory.
  _moveTable(target) {
    const value = Math.min(2400000 - this._tableHeight(), Math.max(0, Math.round(target)));
    if (!Number.isFinite(value) || value === this.getPropF32(23)) return false;
    this.setPropF32(23, value);
    return true;
  }

  _tableState(scroll = this.getPropF32(23)) {
    return {scroll, rowCount:100000, firstRow:Math.floor(scroll / 24),
      endRow:Math.min(100000, Math.ceil((scroll + this._tableHeight()) / 24))};
  }

  _tableHeight() {
    return Math.max(1, this.canvas.height - (this.sceneId === 3 ? 64 : 134));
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
      const [x, y] = this._canvasCoords(ev);
      if (this._tabs || this._accordion || this._dialog) {
        // Resolve pointer hits against the last presented geometry.
        for (const [id, node] of this._nodes) {
          if (this._dialog && node.tagName !== "BUTTON") continue;
          const bound = axis => this.ex.gpui_web_a11y_bound(this.handle, node._gpuiIndex, axis);
          const left = bound(0), top = bound(1);
          if (x >= left && y >= top && x < left + bound(2) && y < top + bound(3)) {
            if (this.activate(id)) ev.preventDefault();
            return;
          }
        }
        // A miss may blur the control. Never replay it as a raw click after
        // a pending layout change moves a different header under the pointer.
        return;
      }
      this._down = true;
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
      if (this._table) {
        if (ev.ctrlKey || ev.metaKey || !ev.cancelable) return;
        const unit = ev.deltaMode === 1 ? 24 : ev.deltaMode === 2 ? this._tableHeight() : 1;
        if (this._moveTable(this.getPropF32(23) + ev.deltaY * unit)) ev.preventDefault();
        return;
      }
      const wantsCapture = this.canvas.dataset.captureWheel === "1" || ev.ctrlKey || ev.metaKey;
      if (wantsCapture) {
        ev.preventDefault();
        this.ex.gpui_web_wheel(this.handle, ev.deltaY);
        this.requestFrame();
      }
    }, { passive: false });
    this._addListener(this.a11yRoot, "keydown", ev => this._tabKey(ev));
    const groupFocus = ev => {
      if (this._dialog?.syncing || !this._isGroupControl(ev.target)) return;
      const entering = ev.type === "focusin";
      // A nested focusin handler may already have redirected this event.
      if (entering && (this._accordion || this._dialog) && ev.target.getRootNode().activeElement !== ev.target) return;
      // The initiating command already set C focus. Keep native and
      // redirected events on the ordinary path.
      if (entering && this._accordion?.transfer === ev.target) return;
      if (!entering && this._isGroupControl(ev.relatedTarget)) return;
      if (this._accordion) this._accordion.transfer = null;
      const id = entering ? BigInt(ev.target.dataset.gpuiId) : 0n;
      if (this.ex.gpui_web_focus(this.handle, this.sceneId, id) === 0) this.requestFrame();
    };
    this._groupFocus = groupFocus;
    this._addListener(this.a11yRoot, "focusin", groupFocus);
    this._addListener(this.a11yRoot, "focusout", groupFocus);
    const listFocus = ev => {
      if (!this._list || (ev.target !== this.canvas && ev.target !== this._list)) return;
      const id = this.ex.gpui_web_a11y_id(this.handle, this._list._gpuiIndex);
      if (this.ex.gpui_web_list_focus(this.handle, id, Number(ev.type === "focusin")) === 0)
        this.requestFrame();
    };
    for (const target of new Set([this.canvas, this.a11yRoot])) {
      this._addListener(target, "focusin", listFocus);
      this._addListener(target, "focusout", listFocus);
    }
    if (this.a11yRoot !== this.canvas)
      this._addListener(this.a11yRoot, "keydown", ev => this._listKey(ev));
    this._addListener(this.canvas, "keydown", (ev) => {
      if (this._table && !ev.ctrlKey && !ev.altKey && !ev.metaKey && !ev.shiftKey) {
        const offset = this.getPropF32(23);
        const page = this._tableHeight();
        const targets = {Home:0, End:2400000, ArrowUp:offset-24, ArrowDown:offset+24,
          PageUp:offset-page, PageDown:offset+page};
        if (Object.hasOwn(targets, ev.key)) {
          ev.preventDefault();
          this._moveTable(targets[ev.key]);
          return;
        }
      }
      if (this._listKey(ev)) return;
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

  _dialogBlocked() {
    const owner = documentDialogs.get(this.canvas.ownerDocument);
    return owner && owner !== this;
  }

  _releaseDialog() {
    const doc = this.canvas.ownerDocument;
    if (documentDialogs.get(doc) === this) documentDialogs.delete(doc);
    const modal = this._dialog.modal;
    this._dialog.modal = null;
    modal?.close();
  }

  _positionDialog(rect) {
    const bound = (i, axis) => this.ex.gpui_web_a11y_bound(this.handle, i, axis);
    const sx = rect ? rect.width / this.canvas.width : 1;
    const sy = rect ? rect.height / this.canvas.height : 1;
    const left = bound(0, 0)*sx, top = bound(0, 1)*sy;
    const dx = rect ? rect.left : 0;
    const dy = rect ? rect.top : 0;
    for (const el of this._nodes.values()) {
      const i = el._gpuiIndex;
      Object.assign(el.style, {
        left:(i ? bound(i,0)*sx-left : dx+left)+"px",
        top:(i ? bound(i,1)*sy-top : dy+top)+"px",
        width:bound(i,2)*sx+"px", height:bound(i,3)*sy+"px"
      });
    }
  }

  _syncDialogNode(el, label) {
    if (el.tagName === "DIALOG") {
      if (this._dialog.modal === el) return;
      this._dialog.modal = el;
      const heading = document.createElement("h2");
      const description = document.createElement("p");
      heading.textContent = label;
      description.id = "gpui-dialog-description-" + ++groupSerial;
      description.textContent = this.rt.readCString(this.ex.gpui_web_dialog_description_ptr());
      el.setAttribute("aria-describedby", description.id);
      el.setAttribute("aria-modal", "true");
      el.append(heading, description);
      el.onkeydown = ev => {
        if (this._dialog?.modal !== el || ev.defaultPrevented || ev.altKey || ev.ctrlKey ||
            ev.metaKey || ev.key !== "Tab") return;
        ev.preventDefault();
        // Two actions, so forward and reverse traversal both switch buttons.
        this.focus(ev.target === this._nodes.get("1032") ? "1033" : "1032");
      };
      el.oncancel = ev => {
        if (this._dialog?.modal !== el || ev.defaultPrevented) return;
        ev.preventDefault();
        this.activate("1032");
      };
      el.onclose = () => {
        if (this._dialog?.modal === el) this.setPropI32(11, 0);
      };
      el.onpointerdown = ev => {
        if (!this._isGroupControl(ev.target)) ev.preventDefault();
      };
      // Fallback canvas children can take keyboard focus, but their native
      // dialog box has no layout. Mount only the modal beside the canvas.
      if (this.a11yRoot === this.canvas) {
        el.addEventListener("focusin", this._groupFocus);
        this.canvas.after(el);
      } else this.a11yRoot.append(el);
      return;
    }
    const modal = this._dialog.modal;
    if (modal) {
      attr(el, "data-gpui-parent-id", modal.dataset.gpuiId);
      if (!el.autofocus && el.dataset.gpuiId === "1032") el.autofocus = true;
    } else attr(el, "aria-haspopup", "dialog");
    const parent = modal || this.a11yRoot;
    if (el.parentNode !== parent) parent.append(el);
  }

  _isGroupControl(node) {
    if (this._dialog) return node?.tagName === "BUTTON" &&
      node.parentNode === (this._dialog.modal || this.a11yRoot) &&
      this._nodes.get(node.dataset.gpuiId) === node;
    if (!this._accordion) return this._isTab(node);
    if (!node || this._nodes.get(node.dataset?.gpuiId) !== node) return false;
    const item = this._accordion.items[node._gpuiIndex];
    return item && node.parentNode === item.heading && item.heading.parentNode === this.a11yRoot;
  }

  _focusAccordion(node) {
    const group = this._accordion;
    const root = node.getRootNode();
    if (root.activeElement === node) return;
    group.transfer = node;
    try {
      node.focus({preventScroll:true});
    } finally {
      group.transfer = null;
    }
    // A blur listener may divert the transfer before focusin ever fires.
    // Never apply the old mount's focus to a replacement scene.
    if (this._accordion !== group) return;
    const active = root.activeElement;
    if (active !== node) {
      const id = this._isGroupControl(active) ? BigInt(active.dataset.gpuiId) : 0n;
      this.ex.gpui_web_focus(this.handle, this.sceneId, id);
    }
  }

  _syncAccordion(button, index, expanded) {
    const {prefix, items} = this._accordion;
    if (!items[index]) {
      const heading = document.createElement("h3");
      const panel = document.createElement("div");
      heading.dataset.gpuiPart = "heading";
      button.id = prefix + "-header-" + index;
      panel.id = prefix + "-answer-" + index;
      panel.setAttribute("role", "region");
      panel.setAttribute("aria-labelledby", button.id);
      panel.dataset.gpuiComponent = "region";
      panel.dataset.gpuiPart = "answer";
      panel.dataset.gpuiId = button.dataset.gpuiId + "-answer";
      panel.dataset.gpuiParentId = button.dataset.gpuiId;
      panel.textContent = this.rt.readCString(this.ex.gpui_web_accordion_answer_ptr(index));
      button.setAttribute("aria-controls", panel.id);
      heading.append(button);
      items[index] = {heading, panel};
      this.a11yRoot.append(heading, panel);
    }
    const {panel} = items[index];
    if (panel.hidden === expanded) panel.hidden = !expanded;
    attr(panel, "data-gpui-state", expanded ? '{"visible":true}' : '{"visible":false}');
  }

  _isTab(node) {
    return this._tabs && node?.parentNode === this._tabs.list && this._tabs.list.parentNode === this.a11yRoot &&
      this._nodes.get(node.dataset?.gpuiId) === node;
  }

  _tabKey(ev) {
    if (!this._isTab(ev.target) || ev.defaultPrevented || ev.isComposing ||
        ev.ctrlKey || ev.altKey || ev.metaKey || ev.shiftKey) return;
    const list = this._tabs.list;
    let target;
    switch (ev.key) {
      case "ArrowLeft": target = ev.target.previousElementSibling || list.lastElementChild; break;
      case "ArrowRight": target = ev.target.nextElementSibling || list.firstElementChild; break;
      case "Home": target = list.firstElementChild; break;
      case "End": target = list.lastElementChild; break;
      default: return;
    }
    if (this._isTab(target) && this.select(target.dataset.gpuiId)) ev.preventDefault();
  }

  _mountTabs() {
    const list = document.createElement("div");
    list.setAttribute("role", "tablist");
    list.setAttribute("aria-label", "Workspace views");
    list.setAttribute("aria-orientation", "horizontal");
    list.dataset.gpuiPart = "tablist";
    list.dataset.gpuiComponent = "tablist";
    list.dataset.gpuiId = "scene-" + this.sceneId + "-tablist";
    const prefix = "gpui-tabs-" + ++groupSerial;
    this._tabs = {list, prefix, panels:[]};
    this.a11yRoot.append(list);
  }

  _tabStop(el) {
    // Move the sequential stop before focus listeners run. Tab may follow
    // an arrow before the next animation frame publishes the new panel.
    const previous = this._tabs.stop;
    if (previous && previous !== el) previous.tabIndex = -1;
    if (el.tabIndex !== 0) el.tabIndex = 0;
    this._tabs.stop = el;
  }

  _syncTab(el, index, selected) {
    const {panels, prefix} = this._tabs;
    let panel = panels[index];
    if (!panel) {
      el.id = prefix + "-tab-" + index;
      panel = document.createElement("div");
      panel.id = prefix + "-panel-" + index;
      panel.dataset.gpuiPart = "tabpanel";
      panel.dataset.gpuiComponent = "tabpanel";
      panel.dataset.gpuiId = el.dataset.gpuiId + "-panel";
      panel.dataset.gpuiParentId = el.dataset.gpuiId;
      panel.setAttribute("role", "tabpanel");
      panel.setAttribute("aria-labelledby", el.id);
      el.setAttribute("aria-controls", panel.id);
      for (let line = 0; line < 3; line++) {
        const text = document.createElement(line ? "div" : "strong");
        text.textContent = this.rt.readCString(this.ex.gpui_web_tab_text_ptr(index, line));
        panel.append(text);
      }
      panels[index] = panel;
      this.a11yRoot.append(panel);
    }
    if (selected) this._tabStop(el);
    else if (el.tabIndex !== -1) el.tabIndex = -1;
    if (panel.hidden === selected) panel.hidden = !selected;
    attr(panel, "data-gpui-state", selected ? '{"active":true}' : '{"active":false}');
  }

  _listKey(ev) {
    if (!this._list || ev.defaultPrevented || ev.ctrlKey || ev.metaKey || ev.altKey ||
        (ev.target !== this.canvas && ev.target !== this._list)) return false;
    const id = this._list.dataset.gpuiId;
    const row = this.ex.gpui_web_list_info(this.handle, 5);
    const page = this.ex.gpui_web_list_info(this.handle, 6);
    let accepted;
    switch (ev.key) {
      case "Home": accepted = this.scrollToRow(id, 0); break;
      case "End": accepted = this.scrollToRow(id, this.ex.gpui_web_list_info(this.handle, 1) - 1); break;
      case "ArrowUp": accepted = this.scrollBy(id, -row); break;
      case "ArrowDown": accepted = this.scrollBy(id, row); break;
      case "PageUp": accepted = this.scrollBy(id, -page); break;
      case "PageDown": accepted = this.scrollBy(id, page); break;
      default: return false;
    }
    if (accepted) ev.preventDefault();
    return accepted;
  }

  selectScene(sceneId) {
    if (this._destroyed) return;
    this.ex.gpui_web_select_scene(this.handle, sceneId);
    if (sceneId !== this.sceneId) this._setScene(sceneId);
    this.requestFrame();
  }

  setPropI32(propId, val) {
    if (this._destroyed) return;
    if (this._dialog && propId === 11 && val) {
      if (this._dialogBlocked() || !this.a11yRoot.isConnected) return;
      documentDialogs.set(this.canvas.ownerDocument, this);
    }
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
      const dialog = this._dialog;
      this._syncA11y();
      // Native focus callbacks can replace the scene or destroy the handle.
      if (this._destroyed || this._dialog !== dialog) return rc;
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

  describe() {
    const spec = COMPONENTS[this.sceneId];
    if (!spec || this._destroyed) return null;
    return { ...structuredClone(spec), sceneId: this.sceneId, state: this._readState(spec) };
  }

  _readState(spec) {
    const state = {};
    for (const prop of spec.props) {
      if (prop.key === "scroll" && (this._table || spec.id === "virtual-list")) {
        state.scroll = this.getProp("scroll");
        continue;
      }
      const value = prop.kind === "i32" ? this.getPropI32(prop.id) : this.getPropF32(prop.id);
      state[prop.key] = prop.type === "bool" ? !!value : Number(value.toFixed(6));
    }
    if (this._table) Object.assign(state, this._tableState(state.scroll));
    if (spec.id === "button" || spec.id === "accessibility") state.clicks = this.getPropI32(100);
    return state;
  }

  getProp(key) {
    const prop = COMPONENTS[this.sceneId]?.props.find(p => p.key === key);
    if (this._destroyed || !prop) return null;
    if (key === "scroll" && COMPONENTS[this.sceneId].id === "virtual-list") {
      const offset = this.ex.gpui_web_list_info(this.handle, 7);
      if (offset >= 0) return offset;
    }
    const value = prop.kind === "i32" ? this.getPropI32(prop.id) : this.getPropF32(prop.id);
    return prop.type === "bool" ? !!value : value;
  }

  _nodeState(i, role, flags) {
    const state = {disabled:!!(flags & 2), focused:!!(flags & 1)};
    if (role === "list" && COMPONENTS[this.sceneId]?.id === "virtual-list") {
      const read = field => this.ex.gpui_web_list_info(this.handle, field);
      state.offset = read(0);
      state.rowCount = read(1);
      state.firstRow = read(2);
      state.endRow = read(3);
      state.maxOffset = read(4);
      state.rowHeight = read(5);
    }
    if (this._table) {
      const value = this.ex.gpui_web_a11y_value(this.handle, i);
      if (role === "table") state.rowCount = value;
      else if (role === "row") state.index = value;
      else state.column = value;
    }
    if (role === "listitem") state.index = this.ex.gpui_web_a11y_value(this.handle, i);
    if (role === "tab") state.selected = !!(flags & 4);
    if (["switch", "checkbox", "radio"].includes(role)) state.checked = !!(flags & 4);
    if (role === "dialog" || (role === "button" && COMPONENTS[this.sceneId]?.id === "accordion"))
      state.expanded = !!(flags & 8);
    if (role === "slider" || role === "progressbar") {
      state.min = role === "slider" ? this.getPropF32(6) : 0;
      state.max = role === "slider" ? this.getPropF32(7) : 1;
      state.value = this.ex.gpui_web_a11y_value(this.handle, i);
    }
    return state;
  }

  _actions(role, state) {
    if (!COMPONENTS[this.sceneId] || state.disabled) return [];
    const declared = COMPONENTS[this.sceneId].nodeActions?.[role];
    if (declared) return declared.slice();
    switch (role) {
      case "checkbox": case "switch": return ["activate", "focus", "setChecked"];
      case "button": return "expanded" in state ? ["activate", "focus", "setExpanded"] : ["activate", "focus"];
      case "tab": return ["activate", "focus", "select"];
      case "slider": return ["focus", "setValue"];
      default: return [];
    }
  }

  // Snapshot the last painted C node, never the DOM's mutable labels or state.
  inspect(id) {
    const i = this._nodes.get(id)?._gpuiIndex;
    if (this._destroyed || i === undefined || i >= this.ex.gpui_web_a11y_count(this.handle)) return null;
    const ex = this.ex, h = this.handle;
    if (String(BigInt.asUintN(64, ex.gpui_web_a11y_id(h, i))) !== id) return null;
    const role = A11Y_ROLE_NAMES[ex.gpui_web_a11y_role(h, i)] || "generic";
    const label = this.rt.readCString(ex.gpui_web_a11y_label_ptr(h, i) >>> 0);
    const state = this._nodeState(i, role, ex.gpui_web_a11y_flags(h, i));
    const bound = axis => ex.gpui_web_a11y_bound(h, i, axis);
    const bounds = {x:bound(0), y:bound(1), w:bound(2), h:bound(3)};
    // Top-left origin, backing pixels. This sample may include text or overlays.
    const x = Math.floor(bounds.x + bounds.w / 2), y = Math.floor(bounds.y + bounds.h / 2);
    const width = ex.gpui_web_fb_width(h), height = ex.gpui_web_fb_height(h);
    const base = ex.gpui_web_fb_ptr(h) >>> 0;
    const offset = base + (y * width + x) * 4;
    const buffer = ex.memory.buffer;
    let color = null;
    if (base && x >= 0 && x < width && y >= 0 && y < height && offset + 4 <= buffer.byteLength) {
      color = {x, y, rgba:Array.from(new Uint8Array(buffer, offset, 4))};
    }
    const parentId = (this._table && role !== "table") || role === "listitem" || (this._dialog?.modal && role === "button") ? String(BigInt.asUintN(64, ex.gpui_web_a11y_parent_id(h, i))) : undefined;
    return {id, parentId, sceneId:this.sceneId, role, label, state, bounds, color, actions:this._actions(role, state)};
  }

  _act(id, action, value) {
    const node = this._nodes.get(id);
    if (this._destroyed || !node || this._dialogBlocked()) return false;
    // C resolves each operation against current state, independent of the
    // previous frame's geometry. Multiple commands can share one paint.
    if (this._tabs || this._accordion || this._dialog) {
      if (!this._isGroupControl(node) || !node.isConnected || node.matches(":disabled") ||
          node.closest("[hidden],[inert]")) return false;
      if (this._accordion && action === "setExpanded") {
        const rc = this.ex.gpui_web_set_expanded(this.handle, BigInt(id), Number(value));
        if (rc !== 0) return rc === 1; // Unchanged state preserves focus.
      } else {
        if (action !== "activate" && action !== "focus" && !(this._tabs && action === "select")) return false;
        const run = action === "focus" ? this.ex.gpui_web_focus : this.ex.gpui_web_activate;
        if (run(this.handle, this.sceneId, BigInt(id)) !== 0) return false;
      }
      if (this._tabs && action !== "focus") this._tabStop(node);
      if (this._accordion) {
        const group = this._accordion;
        this._focusAccordion(node);
        if (this._accordion !== group) return true;
      } else if (!this._dialog || action === "focus") {
        // A native pointerdown normally transferred focus before click.
        if (node.getRootNode().activeElement !== node) node.focus({preventScroll:true});
      } else if (id === "1030") documentDialogs.set(this.canvas.ownerDocument, this);
      this.requestFrame();
      return true;
    }
    // Resolve pending geometry, clicks and property changes before deciding whether to toggle.
    if (this._rafId && this.stepNow(performance.now()) < 0) return false;
    if (this._nodes.get(id) !== node || node.disabled) return false;
    const info = this.inspect(id);
    if (!info?.actions.includes(action)) return false;
    const state = info.state;
    if (action === "setChecked" && state.checked === value) return true;
    if (action === "setExpanded" && state.expanded === value) return true;
    if (action === "setValue") {
      if (!Number.isFinite(value) || value < state.min || value > state.max || this._down) return false;
      if (this.ex.gpui_web_set_prop_f32(this.handle, 5, value) !== 0) return false;
    } else {
      const run = action === "focus" ? this.ex.gpui_web_focus : this.ex.gpui_web_activate;
      if (run(this.handle, this.sceneId, BigInt(id)) !== 0) return false;
      if (action === "focus") node.focus({preventScroll:true});
    }
    this.requestFrame();
    return true;
  }

  activate(id) { return this._act(String(id), "activate"); }
  activateMany(ids) {
    const group = this._accordion;
    if (!group || this._destroyed || this._dialogBlocked()) return false;
    let touched = 0, odd = 0, last;
    // Read caller input once. An accessor can replace the scene, detach
    // a button or throw. No state is committed while reading the array.
    try {
      if (!Array.isArray(ids)) return false;
      const count = ids.length;
      if (!Number.isInteger(count) || count <= 0 || count > 0xffffffff) return false;
      for (let i = 0; i < count; ++i) {
        if (!Object.hasOwn(ids, i)) return false;
        last = ids[i];
        const bit = last === "1020" ? 1 : last === "1021" ? 2 : 0;
        if (!bit) return false;
        touched |= bit;
        odd ^= bit;
      }
    } catch {
      return false;
    }
    if (this._accordion !== group || this._destroyed || this._dialogBlocked() ||
        !this.canvas.isConnected || this.a11yRoot.ownerDocument !== this.canvas.ownerDocument) return false;
    const doc = this.canvas.ownerDocument;
    let modal = null;
    for (let active = doc.activeElement; active; active = active.shadowRoot?.activeElement)
      modal = active.closest("dialog:modal") || modal;
    if (!modal) {
      // With blurred focus there is no reliable ordering of stacked dialogs.
      for (const d of doc.getElementsByTagName("dialog")) {
        if (!d.matches(":modal")) continue;
        if (modal) return false;
        modal = d;
      }
    }
    for (let i = 0; i < 2; ++i) {
      if (!(touched & (1 << i))) continue;
      const node = this._nodes.get(i ? "1021" : "1020");
      if (!this._isGroupControl(node) || !node.isConnected || node.matches(":disabled"))
        return false;
      // Canvas fallback children are focusable without layout boxes.
      const surface = this.a11yRoot === this.canvas ? this.canvas : node;
      if (surface.checkVisibility && !surface.checkVisibility({visibilityProperty:true})) return false;
      let allowed = !modal;
      for (let el = node; el; el = el.getRootNode().host) {
        if (el.closest("[hidden],[inert],[aria-hidden=true],[aria-disabled=true]")) return false;
        if (modal?.contains(el)) allowed = true;
      }
      if (!allowed) return false;
    }
    const target = this._nodes.get(last);
    if (this.ex.gpui_web_accordion_batch(this.handle, touched, odd, BigInt(last)) !== 0) return false;
    // Commit before focus. A host callback can redirect, remount, or
    // destroy the instance. Never replay commands after it returns.
    this.requestFrame();
    this._focusAccordion(target);
    return true;
  }

  focus(id) { return this._act(id, "focus"); }
  setChecked(id, checked) { return typeof checked === "boolean" && this._act(id, "setChecked", checked); }
  setExpanded(id, expanded) { return typeof expanded === "boolean" && this._act(id, "setExpanded", expanded); }
  select(id) { return this._act(id, "select"); }
  setValue(id, value) { return this._act(id, "setValue", value); }

  // The C list accumulates deltas at double precision. Coalesce presentation
  // across calls without reading pixels or flushing a frame per wheel event.
  _scroll(id, mode, value) {
    if (this._destroyed || !this._list || this._nodes.get(id) !== this._list ||
        !Number.isFinite(value) || this._down) return false;
    if (this.ex.gpui_web_list_scroll(this.handle, BigInt(id), mode, value) !== 0) return false;
    this.requestFrame();
    return true;
  }
  scrollBy(id, pixels) { return this._scroll(id, 0, pixels); }
  scrollToRow(id, index) {
    return Number.isSafeInteger(index) && index >= 0 && this._scroll(id, 1, index);
  }

  // Logical field IDs are independent of the responsive display order.
  inspectTableCell(index, field) {
    if (!this._table || !Number.isSafeInteger(index) || index < 0 || index >= 100000) return null;
    const column = field === "record" ? 1 : field === "subsystem" ? 2 :
      field === "algorithm" ? 3 : field === "status" ? 4 : 0;
    if (!column) return null;
    // Scenes 3 and 111 fit exactly in a JS integer with the 32-bit local ID.
    return this.inspect(String(this.sceneId * 0x100000000 + (index + 2) * 8 + column));
  }

  // On disjoint jumps the header and each physical column stay in place.
  // Rebind the read-only slots to C IDs. Never recycle a surviving row.
  _rebindTable() {
    const ex = this.ex, h = this.handle;
    const slots = this._tableSlots;
    this._nodes.clear();
    // Only read-only getters run here. Discard the view before the next
    // frame, which may grow the heap and detach the current buffer.
    const mem = new Uint8Array(ex.memory.buffer);
    let parent, rowId, record;
    for (let i = 0; i < slots.length; ++i) {
      const el = slots[i];
      if (el._fixedId !== undefined) {
        this._nodes.set(el._fixedId, el);
        continue;
      }
      let id, label;
      if (el._tableRole === "row") {
        // Inventory scene IDs fit within 53 bits. Read the C row ID once
        // and preserve the logical field bits from the original C cell.
        rowId = Number(ex.gpui_web_a11y_id(h, i));
        parent = id = String(rowId);
        record = label = this.rt.readCString(ex.gpui_web_a11y_label_ptr(h, i) >>> 0, mem);
        el.setAttribute("aria-label", label);
        const node = this._nodeState(i, "row", 0);
        el._rowIndex = node.index;
        el.setAttribute("aria-rowindex", String(node.index + 2));
        el.setAttribute("data-gpui-state", JSON.stringify(node));
      } else {
        id = String(rowId + el._field);
        label = el._field === 1 ? record :
          this.rt.readCString(ex.gpui_web_a11y_label_ptr(h, i) >>> 0, mem);
        el.setAttribute("data-gpui-parent-id", parent);
        const text = el.firstChild;
        if (!text || text.nodeType !== 3 || text.nextSibling) el.textContent = label;
        else if (text.data !== label) text.data = label;
      }
      this._nodes.set(id, el);
      el.setAttribute("data-gpui-id", id);
    }
  }

  // Table values are immutable for a logical row and viewport layout.
  // Bounds still come from the latest C frame, even on a sub-row scroll.
  _syncTable(count, state) {
    const range = [this.canvas.width, state.firstRow, state.endRow, count].join("/");
    if (range === this._tableRange) return;
    const layoutChanged = this._tableWidth !== this.canvas.width;
    this._tableWidth = this.canvas.width;
    this._tableRange = range;
    const previous = this._tableWindow;
    this._tableWindow = {first:state.firstRow, end:state.endRow};
    if (!layoutChanged && previous && this._tableSlots.length === count &&
        (state.firstRow >= previous.end || state.endRow <= previous.first)) {
      return this._rebindTable();
    }
    // A slot group is one row followed by its visible cells. The table
    // and header precede the data. Skip C ID conversion and DOM traversal
    // for the contiguous intersection, even if partial rows change count.
    const old = this._tableSlots;
    const stride = (count - 1) / (1 + state.endRow - state.firstRow);
    const shared = !layoutChanged && previous && Number.isInteger(stride) &&
      old.length === 1 + stride * (1 + previous.end - previous.first);
    const delta = shared ? state.firstRow - previous.first : 0;
    const start = shared ? 1 + stride * (1 + Math.max(0, -delta)) : count;
    const stop = shared ? Math.min(count, old.length - stride * delta) : count;
    const slots = this._tableSlots = new Array(count);
    const ex = this.ex, h = this.handle, epoch = ++this._epoch;
    // Canvas fallback content stays in the accessibility tree even when
    // a host places its general-purpose controls inside a closed inspector.
    const host = this.a11yRoot.closest("details") ? this.canvas : this.a11yRoot;
    // Retire outgoing rows first. Otherwise scrolling by one row would
    // move every surviving sibling ahead of the first obsolete row.
    for (const el of this._nodes.values()) {
      if (el._tableRole === "row" && el._rowIndex >= 0 &&
          (el._rowIndex < state.firstRow || el._rowIndex >= state.endRow)) el.remove();
    }
    let table, row, nextRow, previousCell;
    const append = document.createDocumentFragment();
    const finishRow = () => {
      if (!row || row.parentNode === table) return;
      if (nextRow) table.insertBefore(row, nextRow);
      else append.append(row);
    };
    const templates = this._tableTemplates ??= new Map();
    for (let i = 0; i < count; ++i) {
      if (i === start && start < stop) {
        finishRow();
        row = nextRow = null;
        for (; i < stop; ++i) {
          const kept = old[i + stride * delta];
          kept._gpuiIndex = i;
          kept._gpuiEpoch = epoch;
          slots[i] = kept;
        }
        if (i === count) break;
      }
      const id = String(BigInt.asUintN(64, ex.gpui_web_a11y_id(h, i)));
      let el = this._nodes.get(id);
      const fresh = !el;
      const role = fresh ? A11Y_ROLE_NAMES[ex.gpui_web_a11y_role(h, i)] : el._tableRole;
      if (fresh) {
        let template = templates.get(role);
        if (!template) {
          template = document.createElement("div");
          template.setAttribute("role", role);
          Object.assign(template.dataset, {gpuiMirror:"", gpuiComponent:role,
            gpuiScene:String(this.sceneId), gpuiPart:role, gpuiActions:"[]"});
          templates.set(role, template);
        }
        el = template.cloneNode(false);
        el._tableRole = role;
        if (role === "cell") el._field = Number(id) % 8;
        else if (role !== "row") el._fixedId = id;
        el.dataset.gpuiId = id;
        if (i) el.dataset.gpuiParentId = String(BigInt.asUintN(64, ex.gpui_web_a11y_parent_id(h, i)));
        this._nodes.set(id, el);
      }
      slots[i] = el;
      el._gpuiIndex = i;
      el._gpuiEpoch = epoch;
      if (fresh || layoutChanged) {
        const label = this.rt.readCString(ex.gpui_web_a11y_label_ptr(h, i) >>> 0);
        const node = this._nodeState(i, role, 0);
        // Cells take their accessible names from their visible text.
        // A second aria-label would override it and require a second write.
        if (role !== "cell") attr(el, "aria-label", label);
        attr(el, "data-gpui-state", JSON.stringify(node));
        if (role === "table") attr(el, "aria-rowcount", String(node.rowCount + 1));
        else if (role === "row") {
          el._rowIndex = node.index;
          if (node.index === -1) el._fixedId = id;
          attr(el, "aria-rowindex", String(node.index + 2));
        } else {
          attr(el, "aria-colindex", String(node.column + 1));
          if (el.textContent !== label) el.textContent = label;
        }
      }
      if (role === "table") {
        table = el;
        if (el.parentNode !== host) host.append(el);
        nextRow = table.firstChild;
      } else if (role === "row") {
        finishRow();
        row = el;
        if (row === nextRow) nextRow = row.nextSibling;
        previousCell = null;
      } else {
        const next = previousCell ? previousCell.nextSibling : row.firstChild;
        if (el !== next) row.insertBefore(el, next);
        previousCell = el;
      }
    }
    finishRow();
    if (append.firstChild) table.append(append);
    for (const [id, el] of this._nodes) {
      if (el._gpuiEpoch !== epoch) {
        // Removed rows already took their children out of the document.
        // Remove individual cells only when their parent row survives.
        if (el.parentNode?._gpuiEpoch === epoch || !el.parentNode?._tableRole) el.remove();
        this._nodes.delete(id);
      }
    }
    if (table) attr(table, "aria-colcount", String(table.firstChild.childElementCount));
  }

  _syncA11y() {
    const spec = COMPONENTS[this.sceneId];
    const root = this.canvas;
    // Read document geometry before mirror changes. The top-layer modal
    // needs document coordinates, the opener uses local canvas pixels.
    const state = spec ? this._readState(spec) : this._table ? this._tableState() : null;
    let modalRect = null;
    if (this._dialog && this._dialogOverlay && state.open) {
      const rect = root.getBoundingClientRect();
      const view = root.ownerDocument.defaultView;
      modalRect = {left:rect.left + view.scrollX, top:rect.top + view.scrollY,
                   width:rect.width, height:rect.height};
    }
    attr(root, "data-gpui-scene", String(this.sceneId));
    attr(root, "data-gpui-component", spec?.id || "scene");
    attr(root, "data-gpui-part", "root");
    attr(root, "data-gpui-id", "scene-" + this.sceneId);
    if (spec || this._table) {
      attr(root, "data-gpui-state", JSON.stringify(state));
    } else root.removeAttribute("data-gpui-state");
    if (!this.a11yRoot) return;
    const count = this.ex.gpui_web_a11y_count(this.handle) >>> 0;
    if (this._table) return this._syncTable(count, state);
    let dialogFocus = null;
    const dialog = this._dialog;
    const epoch = ++this._epoch;
    if (dialog) {
      dialog.syncing = true;
      if (!state.open) this._releaseDialog();
      if (this._dialog !== dialog || this._epoch !== epoch) return;
    }
    this._list = null;
    let previous = null, previousRow = null;
    for (let i = 0; i < count; i++) {
      const role = A11Y_ROLE_NAMES[this.ex.gpui_web_a11y_role(this.handle, i)] || "generic";
      const flags = this.ex.gpui_web_a11y_flags(this.handle, i);
      const label = this.rt.readCString(this.ex.gpui_web_a11y_label_ptr(this.handle, i) >>> 0);
      const id = String(BigInt.asUintN(64, this.ex.gpui_web_a11y_id(this.handle, i)));
      const clickable = spec && ["button", "tab", "checkbox", "switch"].includes(role);
      let el = this._nodes.get(id);
      if (!el || el.getAttribute("role") !== role) {
        el?.remove();
        el = document.createElement(this._dialog && role === "dialog" ? "dialog" : clickable ? "button" : "div");
        if (clickable) {
          if (spec.batchActions) el.dataset.gpuiBatchActions = JSON.stringify(spec.batchActions);
          el.type = "button";
          el.dataset.gpuiAction = "activate";
          el.onclick = () => { if (this._nodes.get(id) === el) this.activate(id); };
        }
        el.dataset.gpuiMirror = "";
        el.dataset.gpuiComponent = role;
        el.dataset.gpuiScene = String(this.sceneId);
        el.dataset.gpuiId = id;
        el.dataset.gpuiPart = role;
        el.setAttribute("role", role);
        this._nodes.set(id, el);
      }
      el._gpuiEpoch = epoch;
      el._gpuiIndex = i;
      if (this._dialog && (flags & 1)) dialogFocus = el;
      const isRow = role === "listitem" && this._list;
      if (this._dialog) {
        this._syncDialogNode(el, label);
      } else if (this._accordion) {
        this._syncAccordion(el, i, !!(flags & 8));
      } else {
        const parent = isRow ? this._list : this._tabs?.list || this.a11yRoot;
        const sibling = isRow ? previousRow : previous;
        const next = sibling ? sibling.nextSibling : parent.firstChild;
        if (next !== el) parent.insertBefore(el, next);
        if (isRow) previousRow = el;
        else previous = el;
      }
      attr(el, "aria-label", label);
      if (role === "list" && spec?.id === "virtual-list") {
        this._list = el;
        if (el.tabIndex !== 0) el.tabIndex = 0;
      } else if (el !== this._dialog?.modal && el.textContent !== label) el.textContent = label;
      if (clickable && el.disabled !== !!(flags & 2)) el.disabled = !!(flags & 2);
      if (clickable || (flags & 2)) attr(el, "aria-disabled", String(!!(flags & 2)));
      else el.removeAttribute("aria-disabled");
      if (role === "tab") {
        attr(el, "aria-selected", String(!!(flags & 4)));
        if (this._tabs) this._syncTab(el, i, !!(flags & 4));
      }
      if (["checkbox", "switch", "radio"].includes(role)) attr(el, "aria-checked", String(!!(flags & 4)));
      if (role === "button" && (spec?.id === "accordion" || flags & 8 || el.hasAttribute("aria-expanded")))
        attr(el, "aria-expanded", String(!!(flags & 8)));
      const state = this._nodeState(i, role, flags);
      if (isRow) {
        attr(el, "data-gpui-parent-id", this._list.dataset.gpuiId);
        attr(el, "aria-posinset", String(state.index + 1));
        attr(el, "aria-setsize", String(this._list._gpuiRowCount));
      } else if (el === this._list) {
        el._gpuiRowCount = state.rowCount;
      }
      if ("value" in state) {
        if (role === "slider" && spec) el.tabIndex = -1;
        attr(el, "aria-valuemin", String(state.min));
        attr(el, "aria-valuemax", String(state.max));
        attr(el, "aria-valuenow", String(state.value));
      }
      attr(el, "data-gpui-state", JSON.stringify(state));
      attr(el, "data-gpui-actions", JSON.stringify(this._actions(role, state)));
    }
    for (const [key, el] of this._nodes) {
      if (el._gpuiEpoch !== epoch) { el.remove(); this._nodes.delete(key); }
    }
    if (dialog && this._dialog === dialog && this._epoch === epoch) {
      // Native autofocus runs synchronously inside showModal().
      if (this._dialogOverlay) this._positionDialog(modalRect);
      const modal = dialog.modal;
      const opening = modal?.isConnected && !modal.open;
      if (opening) modal.showModal();
      if (this._dialog !== dialog || this._epoch !== epoch) return;
      dialog.syncing = false;
      if (!dialogFocus) return;
      const active = dialogFocus.getRootNode().activeElement;
      if (active === dialogFocus) return;
      // A host can redirect native autofocus to the other live button.
      // Accept that choice on initial show only. Later paints follow C.
      if (opening && this._isGroupControl(active)) {
        if (this.ex.gpui_web_focus(this.handle, this.sceneId, BigInt(active.dataset.gpuiId)) === 0)
          this.requestFrame();
      } else {
        dialogFocus.focus({preventScroll:true});
      }
    }
  }

  _clearContract() {
    this._tableRange = this._tableTemplates = this._tableWindow = this._tableSlots = null;
    this._table?.abort();
    this._table = null;
    if (this._tabs || this._accordion || this._dialog) {
      const tabs = this._tabs, accordion = this._accordion;
      this._tabs = this._accordion = null;
      if (this._dialog) {
        this._releaseDialog();
        this._dialog = null;
      } else if (tabs) {
        tabs.list.remove();
        for (const panel of tabs.panels) panel.remove();
      } else {
        for (const {heading, panel} of accordion.items) {
          heading.remove();
          panel.remove();
        }
      }
      if (this._canvasTabIndex === null) this.canvas.removeAttribute("tabindex");
      else this.canvas.setAttribute("tabindex", this._canvasTabIndex);
    }
    this._list = null;
    for (const el of this._nodes.values()) { el.onclick = null; el.remove(); }
    this._nodes.clear();
    for (const key of ["scene", "component", "part", "state", "props", "actions", "batch-actions", "id"])
      this.canvas.removeAttribute("data-gpui-" + key);
  }

  _setScene(sceneId) {
    this._clearContract();
    this.sceneId = sceneId;
    if (sceneId === 3 || sceneId === 111) {
      this._table = new AbortController();
      const signal = this._table.signal;
      let start;
      this.canvas.addEventListener("touchstart", ev => {
        start = null;
        if (ev.touches.length !== 1) return;
        const {clientX:x, clientY:y} = ev.touches[0];
        const height = this.canvas.getBoundingClientRect().height;
        if (height) start = {x, y, offset:this.getPropF32(23), scale:this.canvas.height / height};
      }, {passive:true, signal});
      this.canvas.addEventListener("touchmove", ev => {
        if (!start || !ev.cancelable || ev.touches.length !== 1) return;
        const dy = start.y - ev.touches[0].clientY;
        if (Math.abs(dy) <= Math.abs(start.x - ev.touches[0].clientX)) return;
        if (this._moveTable(start.offset + dy * start.scale)) ev.preventDefault();
      }, {passive:false, signal});
    }
    const spec = COMPONENTS[sceneId];
    if (["tabs", "accordion", "dialog"].includes(spec?.id)) {
      this._canvasTabIndex = this.canvas.getAttribute("tabindex");
      this.canvas.tabIndex = -1;
      if (spec.id === "tabs") this._mountTabs();
      else if (spec.id === "dialog") this._dialog = {modal:null, syncing:false};
      else this._accordion = {prefix:"gpui-accordion-" + ++groupSerial, items:[]};
    }
    if (spec) {
      attr(this.canvas, "data-gpui-props", JSON.stringify(spec.props));
      attr(this.canvas, "data-gpui-actions", JSON.stringify(spec.actions));
      if (spec.batchActions) attr(this.canvas, "data-gpui-batch-actions", JSON.stringify(spec.batchActions));
    }
  }

  _detach() {
    this._clearContract();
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
