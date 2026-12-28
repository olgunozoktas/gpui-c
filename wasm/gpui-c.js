/**
 * GPUI-C Zero-Dependency WebAssembly Loader (ES Module)
 * No npm, no Node.js, no bundlers required.
 */

export function supportsWasmSimd128() {
  try {
    // Minimal 16-byte valid WASM module containing v128.const opcode
    return WebAssembly.validate(new Uint8Array([
      0x00, 0x61, 0x73, 0x6d, 0x01, 0x00, 0x00, 0x00,
      0x01, 0x05, 0x01, 0x60, 0x00, 0x01, 0x7b,
      0x03, 0x02, 0x01, 0x00,
      0x0a, 0x0a, 0x01, 0x08, 0x00, 0x41, 0x00, 0xfd, 0x0f, 0xfd, 0x62, 0x0b
    ]));
  } catch {
    return false;
  }
}

export async function loadGpuiWasm(options = {}) {
  const useSimd = options.forceScalar ? false : supportsWasmSimd128();
  const baseUrl = options.baseUrl ?? "./";
  const url = options.wasmUrl ?? (baseUrl + (useSimd ? "gpui-c-simd128.wasm" : "gpui-c-scalar.wasm"));

  const imports = {
    env: {
      now_ms: () => (typeof performance !== "undefined" ? performance.now() : Date.now()),
    },
  };

  let instance;
  if (options.bytes) {
    const res = await WebAssembly.instantiate(options.bytes, imports);
    instance = res.instance;
  } else {
    const resp = await fetch(url);
    if (!resp.ok) {
      throw new Error(`Failed to fetch GPUI-C WASM (${resp.status}): ${url}`);
    }
    const bytes = await resp.arrayBuffer();
    const res = await WebAssembly.instantiate(bytes, imports);
    instance = res.instance;
  }

  const ex = instance.exports;
  const memory = ex.memory;

  return {
    exports: ex,
    memory,
    simd128: ex.gpui_wasm_simd_level() === 5,

    init(width = 800, height = 500) {
      const rc = ex.gpui_wasm_init(width, height);
      if (rc !== 0) throw new Error(`gpui_wasm_init failed: ${rc}`);
    },

    renderToCanvas(ctx, state = {}) {
      const rc = ex.gpui_wasm_render(
        state.x ?? -1,
        state.y ?? -1,
        state.down ? 1 : 0,
        state.clicked ? 1 : 0,
        state.forceTheme ?? -1
      );
      if (rc < 0) throw new Error(`gpui_wasm_render failed: ${rc}`);
      const ptr = ex.gpui_wasm_fb_ptr();
      const w = ex.gpui_wasm_fb_width();
      const h = ex.gpui_wasm_fb_height();
      // Zero-copy view directly over WASM linear memory RGBA8 framebuffer
      const view = new Uint8ClampedArray(memory.buffer, ptr, w * h * 4);
      ctx.putImageData(new ImageData(view, w, h), 0, 0);
      return this.stats();
    },

    stats() {
      return {
        frameMs: ex.gpui_wasm_last_frame_ms(),
        frameAllocs: ex.gpui_wasm_last_frame_allocs(),
        tilesDrawn: ex.gpui_wasm_last_tiles_drawn(),
        drawCalls: ex.gpui_wasm_last_draw_calls(),
        simdLevel: ex.gpui_wasm_simd_level(),
        simdName: ex.gpui_wasm_simd_level() === 5 ? "WASM SIMD128 (128-bit)" : "WASM Scalar",
        clicks: ex.gpui_wasm_click_count(),
        isDark: ex.gpui_wasm_is_dark() === 1,
        sliderVal: ex.gpui_wasm_slider_val(),
        activeTab: ex.gpui_wasm_active_tab(),
      };
    },

    benchBlendUs(pixels = 518400, simd = true) {
      return ex.gpui_wasm_bench_blend_us(pixels, simd ? 1 : 0);
    },

    benchLayoutUs(groups = 100, leavesPerGroup = 100) {
      return ex.gpui_wasm_bench_layout_us(groups, leavesPerGroup);
    },

    benchVlistUs(items = 200000) {
      return ex.gpui_wasm_bench_vlist_us(items);
    },

    selfTest() {
      return ex.gpui_wasm_self_test();
    },
  };
}
