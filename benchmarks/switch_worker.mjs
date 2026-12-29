// One fresh process per paired run. Clock boundaries come from gpui_web_step
// and gpui_renderer_render. Only the probe builds add the two loop markers.
import {readFileSync} from "node:fs";
import {createHash} from "node:crypto";
import assert from "node:assert/strict";
import {join} from "node:path";

const [dir, index] = process.argv.slice(2);
const reference = JSON.parse(readFileSync(new URL("../reports/benchmarks/redraw-controls.json", import.meta.url)));
const digest = bytes => createHash("sha256").update(bytes).digest("hex");
const us = (a,b) => Math.round((b-a)*1e6)/1000;
const names = [...reference.order, "old-probe", "new-probe"];
const offset = Math.floor(Number(index)/2) % names.length;
const order = names.slice(offset).concat(names.slice(0,offset));
if (Number(index)%2) order.reverse();

function open(name) {
    const bytes = readFileSync(join(dir,name+".wasm"));
    const hash = digest(bytes);
    const probe = name.endsWith("probe");
    if (!probe) assert.equal(hash,reference.modules[names.indexOf(name)].sha256);
    const marks = new Float64Array(256);
    let count = 0;
    function now_ms() {
        const now = performance.now();
        marks[count++] = now;
        return now;
    }
    const start = performance.now();
    const {exports:api} = new WebAssembly.Instance(new WebAssembly.Module(bytes),{env:{now_ms}});
    const loaded = performance.now();
    assert.equal(api.gpui_web_has_simd128(), Number(name.endsWith("simd128")));
    assert.equal(api.gpui_web_gsap_enabled(), 1);
    const h = api.gpui_web_create(760,320,1);
    assert.ok(h);
    assert.equal(api.gpui_web_select_scene(h,102),0);
    for (const prop of [4,1]) assert.equal(api.gpui_web_set_prop_i32(h,prop,1),0);
    const ready = performance.now();
    function draw(i) {
        api.gpui_web_pointer(h,30+i*35,120,0,0);
        count = 0;
        const t0 = performance.now();
        const rc = api.gpui_web_step(h,t0);
        const t1 = performance.now();
        assert.equal(rc,1);
        assert.equal(count,probe ? 6 : 4);
        assert.equal(api.gpui_web_last_frame_allocs(h),0);
        const r = count-3;
        return [us(t0,t1),us(marks[0],marks[r]),us(marks[r],marks[r+1]),
                ...(probe ? [us(marks[1],marks[2])] : [])];
    }
    const cold = [us(start,loaded),us(loaded,ready),draw(0)[0]];
    const frames = [], idle = [], hashes = [];
    const fb = () => digest(new Uint8Array(api.memory.buffer,api.gpui_web_fb_ptr(h),760*320*4));
    // Cover every pointer position before collecting timings.
    for (let i=0;i<20;i++) { draw(i); hashes.push(fb()); }
    for (let i=0;i<100;i++) draw(i%20);
    function block() {
        for (let i=0;i<20;i++) {
            const row = draw(i);
            if (i>=4) frames.push(row);
        }
        count=0;
        let rc=0;
        const start = performance.now();
        for (let i=0;i<128;i++) rc |= api.gpui_web_step(h,start);
        idle.push(us(start,performance.now())/128);
        assert.equal(rc,0);
        assert.equal(count,256);
        assert.equal(api.gpui_web_last_frame_allocs(h),0);
    }
    function finish() {
        assert.equal(fb(),hashes.at(-1));
        api.gpui_web_destroy(h);
    }
    return {hashes,block,finish,data:{hash,cold,frames,idle}};
}

const runs = Object.fromEntries(order.map(name=>[name,open(name)]));
for (const key of ["old","new"]) {
    for (const v of ["probe","simd128"])
        assert.deepEqual(runs[key+"-"+v].hashes,runs[key+"-scalar"].hashes);
}
for (let round=0;round<8;round++)
    for (const name of round%2 ? order.toReversed() : order) runs[name].block();
for (const name of order) runs[name].finish();
console.log(JSON.stringify({order, runs:Object.fromEntries(names.map(n=>[n,runs[n].data])),
    fingerprints:["old","new"].map(v=>digest(runs[v+"-scalar"].hashes.join("")))}));
