// Pass two compiled WebAssembly.Modules for the same variant and GSAP configuration.
// Browser-compatible. No filesystem or JS runtime package dependencies.
export function compareTrace(before, after, trials = 12) {
    if (!Number.isInteger(trials) || trials < 2 || trials % 2) throw Error("Expected even trial count");
    const runtimes = [before, after].map(module => {
        const {exports: api} = new WebAssembly.Instance(module, {env: {now_ms: () => performance.now()}});
        if (api.gpui_wasm_self_test() !== 0) throw Error("WASM self-test failed");
        const handle = api.gpui_web_create(640, 360, 1);
        if (!handle) throw Error("Dashboard creation failed");
        return {api, handle};
    });
    const samples = [[], []];
    let reference;
    try {
        for (let round = -2; round < trials; ++round) {
            for (const i of (round % 2 ? [1, 0] : [0, 1])) {
                const {api, handle} = runtimes[i];
                const start = performance.now();
                const rc = api.gpui_web_run_parity_trace(handle);
                const elapsed = performance.now() - start;
                if (rc !== 0 || api.gpui_web_parity_trace_len(handle) !== 40) throw Error("Incomplete trace");
                const values = [api.gpui_web_parity_fb_hash_lo(handle) >>> 0];
                for (let frame = 0; frame < 40; ++frame) {
                    values.push(api.gpui_web_parity_sidebar_w(handle, frame),
                        api.gpui_web_parity_dialog_op(handle, frame), api.gpui_web_parity_bar0(handle, frame));
                }
                reference ??= values;
                if (values.some((x, j) => !Number.isFinite(x) || x !== reference[j])) throw Error("Trace mismatch");
                if (round >= 0) samples[i].push(elapsed);
            }
        }
    } finally {
        for (const {api, handle} of runtimes) api.gpui_web_destroy(handle);
    }
    const [beforeMs, afterMs] = samples.map(times => {
        const sorted = [...times].sort((a,b) => a-b);
        return (sorted[trials/2-1] + sorted[trials/2]) / 2;
    });
    return {beforeMs, afterMs, speedup: beforeMs / afterMs, framebuffer: reference[0], samples};
}
