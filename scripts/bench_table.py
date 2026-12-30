"""Compare fixed-height table builds using matched positions and fresh WASM memories."""
import argparse
import json
from pathlib import Path
import shutil

from bench_gsap_pair import LOAD, encoded, sync_playwright
from inspect_wasm import inspect_wasm

PAIR = """after => {
    const e = globalThis.table, bytes = () => e.memory.buffer.byteLength;
    const handles = [];
    const sizes = [];
    for (let i = 0; i < 4; i++) {
        const h = e.gpui_web_create(800,500,1);
        if (!h) throw Error('mount failed');
        handles.push(h);
        sizes.push(bytes());
    }
    const h = handles[0];
    let t = 0;
    const step = () => {
        const rc = e.gpui_web_step(h, t += 16);
        if (rc < 0 || e.gpui_web_last_frame_allocs(h)) throw Error('frame');
        return rc;
    };
    const hashes = [];
    for (const scene of [3,111]) {
        e.gpui_web_select_scene(h,scene);
        step();
        e.gpui_web_wheel(h,-2400000);
        step();
        const max = 2400000 - (scene === 3 ? 436 : 366);
        let prior = 0;
        for (const px of [0,1,23,24,1200000,2399537,max,0]) {
            if (after) {
                if (e.gpui_web_set_prop_f32(h,23,px) || e.gpui_web_get_prop_f32(h,23) !== px)
                    throw Error('offset mismatch');
            } else e.gpui_web_wheel(h,px-prior);
            step();
            hashes.push(e.gpui_web_fb_hash_lo(h) >>> 0);
            prior = px;
        }
    }
    // Compare the unchanged catalog inventory. Showcase now paints extra cells.
    e.gpui_web_select_scene(h,111);
    step();
    let prior = 0;
    const samples = [];
    for (let i = 1; i <= 80; ++i) {
        const target = ((i * 7919) % 99980) * 24;
        const start = performance.now();
        if (after) e.gpui_web_set_prop_f32(h,23,target);
        else e.gpui_web_wheel(h,target-prior);
        const rc = step();
        const elapsed = performance.now() - start;
        if (!(rc & 1)) throw Error('missing frame');
        if (i > 16) samples.push(Math.round(elapsed * 1000));
        prior = target;
    }
    if (after) {
        for (const scene of [3,111]) {
            e.gpui_web_select_scene(h,scene);
            for (const height of [720,320,500]) {
                if (e.gpui_web_resize(h,800,height,1)) throw Error('resize');
                const max = 2400000-height+(scene === 3 ? 64 : 134);
                if (e.gpui_web_set_prop_f32(h,23,2400000) || e.gpui_web_get_prop_f32(h,23) !== max)
                    throw Error('prepaint clamp');
                step();
                if (e.gpui_web_set_prop_f32(h,23,max+1) || step() !== 0) throw Error('redundant frame');
                if (e.gpui_web_set_prop_f32(h,23,NaN) >= 0) throw Error('invalid scroll');
            }
        }
        e.gpui_web_select_scene(h,110);
        if (e.gpui_web_set_prop_f32(h,23,2400) >= 0 || e.gpui_web_get_prop_f32(h,14) !== 0)
            throw Error('unrelated list');
    }
    for (const handle of handles) e.gpui_web_destroy(handle);
    return {memoryBytes:sizes, hashes, seekAndStepUs:samples};
}"""


def run(before, after):
    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        data = dict(chromium=browser.version, variants={})
        reference = {}
        for variant in ("scalar", "simd128"):
            results = data["variants"][variant] = {}
            modules = {}
            for key, root in (("before", before), ("after", after)):
                file = root / f"gpui-c-{variant}.wasm"
                modules[key] = encoded(file)
                results[key] = dict(sha256=inspect_wasm(file)["sha256"], runs=[])
            for pair in range(4):
                for key in (("before","after") if pair % 2 == 0 else ("after","before")):
                    page = browser.new_page()
                    page.evaluate(LOAD, ["table", modules[key]])
                    row = page.evaluate(PAIR, key == "after")
                    page.close()
                    hashes = row["hashes"]
                    assert len(set(hashes)) >= 10
                    assert hashes[8:] == reference.setdefault("inventory", hashes[8:])
                    assert hashes[:8] == reference.setdefault(key, hashes[:8])
                    results[key]["runs"].append(row)
        browser.close()
        return data


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    print(json.dumps(run(**vars(parser.parse_args())), indent=2))
