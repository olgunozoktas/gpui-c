"""Count allocator operations in a temporary SIMD128 GSAP link. No timings."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import tempfile

from bench_gsap_pair import LOAD, encoded, sync_playwright

ROOT = Path(__file__).resolve().parents[1]

# Count aligned_alloc and free entries (including null free), and each non-null
# node tested by the search, including a stopping node. Exclude merge checks.
COUNTERS = """
static uint64_t alloc_calls, free_calls, alloc_visits, free_visits, holes, peak;
uint64_t probe(unsigned index) {
    if (index == 6) {
        uint64_t n = 0;
        for (wasm_block_hdr_t *p = g_free_list; p; p = p->next)
            if (++n > holes) __builtin_trap();
        if (n != holes || peak < holes) __builtin_trap();
        alloc_calls = free_calls = alloc_visits = free_visits = 0;
        peak = holes;
        return 0;
    }
    if (index == 7)
        return g_heap_cur - (((uintptr_t)&__heap_base + 63U) & ~(uintptr_t)63U);
    return ((uint64_t[]){alloc_calls, free_calls, alloc_visits, free_visits, holes, peak})[index];
}
"""


def instrument(source):
    for anchor, change in (
        ("static void heap_init", COUNTERS + "static void heap_init"),
        ("    heap_init();", "    ++alloc_calls; heap_init();"),
        ("wasm_block_hdr_t *hole = *link;", "++alloc_visits; wasm_block_hdr_t *hole = *link;"),
        ("req += rest;", "--holes; req += rest;"),
        ("void free(void *ptr) {", "void free(void *ptr) { ++free_calls;"),
        ("while (*link &&", "while (*link && ++free_visits &&"),
        ("begin = (uintptr_t)next;", "--holes; begin = (uintptr_t)next;"),
        ("end += sizeof(*next)", "--holes; end += sizeof(*next)"),
        ("*link = hole;", "*link = hole; if (++holes > peak) peak = holes;"),
    ):
        if source.count(anchor) != 1:
            raise ValueError(f"Review instrumentation at {anchor!r}")
        source = source.replace(anchor, change)
    return source


def build_module(build, tmp):
    objects = build / "CMakeFiles/gpui_web_module.dir"
    src, output = tmp / "wasm_libc.c", tmp / "probe.wasm"
    src.write_text(instrument((ROOT / "wasm/wasm_libc.c").read_text()))
    subprocess.run([
        "clang", "--target=wasm32-unknown-unknown", "-std=c23", "-O3", "-DNDEBUG",
        "-nostdlib", "-fvisibility=hidden", "-ffunction-sections", "-fdata-sections",
        "-fno-strict-overflow", "-mbulk-memory", "-msimd128", "-Iwasm/include",
        "-Wl,--no-entry,--gc-sections,--export-dynamic,--export=probe,--export=malloc,--export=free",
        "-Wl,--allow-undefined-file=wasm/imports.syms",
        "-Wl,--initial-memory=16777216,--max-memory=268435456",
        src, objects / "wasm/gpui_wasm_exports.c.obj",
        objects / "examples/animated_dashboard_scene.c.obj", build / "libgpui_c.a",
        "-o", output,
    ], cwd=ROOT, check=True)
    return encoded(output)


PROBE = """([mode, hashes]) => {
    const e = globalThis.scene, rows = [];
    if (!e.gpui_web_has_simd128() || !e.gpui_web_gsap_enabled()) throw Error("variant");
    function record(phase) {
        const [alloc_calls, free_calls, alloc_visits, free_visits, holes, peak_holes] =
            Array.from({length:6}, (_, i) => Number(e.probe(i)));
        e.probe(6); // cross-check the list, reset phase totals and carry forward live holes
        rows.push({phase, bump_bytes:Number(e.probe(7)), alloc_calls, free_calls, alloc_visits, free_visits, holes, peak_holes});
    }
    function mount(w=760, h=320) {
        const id = e.gpui_web_create(w,h,1);
        if (!id || e.gpui_web_fb_width(id)!==w || e.gpui_web_fb_height(id)!==h)
            throw Error("mount");
        return id;
    }
    function dashboard(id) {
        if (e.gpui_web_select_scene(id,1)<0 || e.gpui_web_step(id,16)!==1)
            throw Error("dashboard");
        return e.gpui_web_fb_hash_lo(id);
    }
    function destroy(id) {
        e.gpui_web_destroy(id);
        if (e.gpui_web_step(id,32)!==-1) throw Error("stale");
    }
    if (mode==="single") {
        const id = mount();
        record("create");
        if (dashboard(id)!==hashes[0] || e.gpui_web_step(id,32)!==0 || e.gpui_web_action(id,2)<0)
            throw Error("setup");
        record("dashboard_idle_action");
        for (let i=2; i<hashes.length; i++) {
            const rc = e.gpui_web_step(id,16*(i+1));
            if (rc<0 || !(rc&1) || e.gpui_web_fb_hash_lo(id)!==hashes[i] ||
                !e.gpui_web_gsap_active_tweens(id)) throw Error("frame "+i);
        }
        record("active_8");
        destroy(id);
        record("destroy");
        for (let i=0; i<10; i++) {
            const h = mount();
            if (dashboard(h)!==hashes[0]) throw Error("remount");
            destroy(h);
        }
        record("remount_render_destroy_10");
    } else if (mode==="mixed") {
        const sizes = [[760,320],[640,360],[480,300],[800,500]];
        const live = sizes.map(size => mount(...size)), first = live.map(dashboard);
        record("fill");
        for (const parity of [0,1]) {
            for (let i=parity; i<4; i+=2) destroy(live[i]);
            record("release_"+parity);
            for (let i=parity; i<4; i+=2) {
                live[i] = mount(...sizes[i]);
                if (dashboard(live[i])!==first[i]) throw Error("mixed remount");
            }
            record("refill_"+parity);
        }
        live.forEach(destroy);
        record("destroy");
    } else {
        // An increasing-address release of every other block visits 0+1+...+(k-1).
        const k = mode/2, blocks = Array.from({length:mode}, (_,i)=>e.malloc(16*(1+i%7)));
        if (blocks.includes(0)) throw Error("malloc");
        record("allocate");
        for (let i=0; i<mode; i+=2) e.free(blocks[i]);
        record("release_even");
        if (rows[1].holes!==k || rows[1].free_visits!==k*(k-1)/2) throw Error("search count");
        for (let i=1; i<mode; i+=2) e.free(blocks[i]);
        record("release_odd");
    }
    if (rows.at(-1).holes || rows.at(-1).bump_bytes) throw Error("heap not restored");
    return rows;
}"""


def run(build):
    reference = json.loads((ROOT / "reports/benchmarks/gsap-cache.json").read_text())
    hashes = [frame[1] for frame in reference["snapshot"][:10]]
    if len(hashes) != 10 or hashes[0] == hashes[-1]:
        raise ValueError("dashboard reference")
    with tempfile.TemporaryDirectory() as tmp:
        module = build_module(build.resolve(), Path(tmp))
    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        page = browser.new_page()
        data = {"browser": browser.version}
        for mode in ("single", "mixed", 128, 512, 2048):
            page.evaluate(LOAD, ["scene", module])
            data[str(mode)] = page.evaluate(PROBE, [mode, hashes])
        browser.close()
    print(json.dumps(data))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, nargs="?", default=ROOT / "build/web-simd128-gsap")
    run(**vars(parser.parse_args()))
