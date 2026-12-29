// Node runner for the public freestanding modules. No package dependencies.
import {readFileSync} from "node:fs";
import {createHash} from "node:crypto";
import {cpus} from "node:os";
import assert from "node:assert/strict";

const scenes = JSON.parse(readFileSync(new URL("../docs/catalog.json", import.meta.url)))
    .components.filter(c => c.browser_capable);
const controlsOnly = process.argv[2] === "--controls";
const rounds = controlsOnly ? 40 : 8;
const frames = 16;

function open(path) {
    const bytes = readFileSync(path);
    const {exports: api} = new WebAssembly.Instance(new WebAssembly.Module(bytes),
        {env: {now_ms: () => performance.now()}});
    assert.equal(api.gpui_wasm_self_test(), 0);
    const h = api.gpui_web_create(760, 320, 1);
    assert.ok(h);
    return {api, h, bytes: bytes.length, sha256: createHash("sha256").update(bytes).digest("hex")};
}

function sample({api, h}, scene) {
    assert.equal(api.gpui_web_select_scene(h, scene), 0);
    for (const prop of scenes.find(c => c.scene_id === scene).props) {
        const set = prop.kind === "i32" ? api.gpui_web_set_prop_i32 : api.gpui_web_set_prop_f32;
        assert.equal(set(h, prop.id, prop.default), 0);
    }
    const times = [];
    for (let i = 0; i < frames + 4; i++) {
        api.gpui_web_pointer(h, 30 + i * 35, 120, 0, 0);
        // Force a repaint on both builds. Passive movement alone may now be idle.
        assert.equal(api.gpui_web_select_scene(h, scene), 0);
        const start = performance.now();
        const rc = api.gpui_web_step(h, performance.now());
        const us = (performance.now() - start) * 1000;
        assert.ok(rc > 0 && (rc & 1));
        assert.equal(api.gpui_web_last_frame_allocs(h), 0);
        if (i >= 4) times.push(us);
    }
    const hash = api.gpui_web_fb_hash_lo(h) >>> 0;
    assert.equal(api.gpui_web_step(h, performance.now()), 0);
    return {times, hash};
}

function median(values) {
    const a = values.toSorted((a,b) => a-b);
    return (a[a.length/2-1] + a[a.length/2])/2;
}

const modules = process.argv.slice(controlsOnly ? 3 : 2).map(open);
assert.equal(modules.length, 4, "old-scalar old-simd128 new-scalar new-simd128");
const runs = {};
for (const {id, scene_id} of scenes) {
    if (controlsOnly && !["switch", "slider", "progress"].includes(id)) continue;
    const results = modules.map(() => ({samples: [], hashes: []}));
    for (let r = 0; r < rounds; r++) {
        for (const i of (r % 2 ? [3,2,1,0] : [0,1,2,3])) {
            const {times,hash} = sample(modules[i], scene_id);
            results[i].samples.push(times);
            results[i].hashes.push(hash);
        }
        assert.equal(results[0].hashes[r], results[1].hashes[r], id);
        assert.equal(results[2].hashes[r], results[3].hashes[r], id);
    }
    for (const row of results) {
        row.median_us = median(row.samples.map(median));
        row.p95_us = row.samples.flat().sort((a,b) => a-b)[Math.ceil(.95*rounds*frames)-1];
    }
    runs[id] = results;
}
for (const {api,h} of modules) api.gpui_web_destroy(h);
console.log(JSON.stringify({cpu:cpus()[0].model, runtime:process.version, rounds, frames,
    order:["old-scalar","old-simd128","new-scalar","new-simd128"],
    modules:modules.map(({bytes,sha256})=>({bytes,sha256})), runs}));
