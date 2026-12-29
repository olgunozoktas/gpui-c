// Compare the same passive pointer trace on four GSAP builds.
// Usage: node benchmarks/pointer_trace.mjs old-scalar old-simd128 new-scalar new-simd128
import assert from "node:assert/strict";
import {readFileSync} from "node:fs";
import {createHash} from "node:crypto";
import {cpus} from "node:os";

const names = ["old-scalar","old-simd128","new-scalar","new-simd128"];
const reverse = process.argv[2] === "--reverse";
const files = process.argv.slice(reverse ? 3 : 2);
assert.equal(files.length,4);
const indices = reverse ? [3,2,1,0] : [0,1,2,3];
const modules = [];
for (const i of indices) {
    const file = files[i];
    const bytes = readFileSync(file);
    const {exports:api} = new WebAssembly.Instance(new WebAssembly.Module(bytes),
        {env:{now_ms:()=>performance.now()}});
    assert.equal(api.gpui_web_has_simd128(),i%2);
    assert.equal(api.gpui_web_gsap_enabled(),1);
    assert.equal(api.gpui_wasm_self_test(),0);
    const h = api.gpui_web_create(760,320,1);
    assert.ok(h);
    modules[i] = {api,h,sha256:createHash("sha256").update(bytes).digest("hex"),bytes:bytes.length};
}

const sequence = (n,fn) => Array.from({length:n},(_,i)=>fn(i));
const traces = {
    sweep: sequence(3, row => sequence(32, i => [8+i*24,120+row*54])).flat(),
    crossings: sequence(96,i=>[250,120+(i%3)*54]),
};
const rounds = 16, warmups = 2;
function run({api,h},points,theme,check) {
    assert.equal(api.gpui_web_select_scene(h,102),0);
    assert.equal(api.gpui_web_set_prop_i32(h,1,theme),0);
    assert.equal(api.gpui_web_pointer(h,-1,-1,0,0),0);
    assert.equal(api.gpui_web_step(h,performance.now()),1);
    const digest = check ? createHash("sha256") : null;
    let rendered=0, errors=0;
    const start=performance.now();
    for (const [x,y] of points) {
        errors |= api.gpui_web_pointer(h,x,y,0,0);
        const rc = api.gpui_web_step(h,performance.now());
        rendered += rc & 1;
        errors |= (rc & ~1) | api.gpui_web_last_frame_allocs(h);
        if (check) {
            digest.update(new Uint8Array(api.memory.buffer,api.gpui_web_fb_ptr(h),760*320*4));
            const n=api.gpui_web_a11y_count(h);
            assert.equal(n,3);
            for(let i=0;i<n;i++){
                const p=api.gpui_web_a11y_label_ptr(h,i);
                const mem=Buffer.from(api.memory.buffer);
                digest.update(JSON.stringify([String(api.gpui_web_a11y_id(h,i)),
                    String(api.gpui_web_a11y_parent_id(h,i)),api.gpui_web_a11y_role(h,i),
                    mem.toString("utf8",p,mem.indexOf(0,p)),api.gpui_web_a11y_flags(h,i),
                    api.gpui_web_a11y_value(h,i),[0,1,2,3].map(axis=>api.gpui_web_a11y_bound(h,i,axis))]));
            }
        }
    }
    const ms=performance.now()-start;
    assert.equal(errors,0);
    return {ms,rendered,digest:digest?.digest("hex")};
}

function median(samples) {
    const a=samples.toSorted((x,y)=>x-y);
    return (a[rounds/2-1]+a[rounds/2])/2;
}
const runs=[];
for (const [trace,points] of Object.entries(traces)) {
    for (const theme of [0,1]) {
        const refs=modules.map(m=>run(m,points,theme,true));
        assert.equal(new Set(refs.map(r=>r.digest)).size,1);
        const rows=refs.map(({rendered},i)=>{
            if (i<2 || trace==="crossings") assert.equal(rendered,points.length);
            else assert.equal(rendered,6);
            return {rendered,ms:[]};
        });
        for(let r=-warmups;r<rounds;r++){
            const order=sequence(4,i=>(i+Math.floor(Math.abs(r)/2))%4);
            if (Boolean(r%2) !== reverse) order.reverse();
            for(const i of order){
                const {ms,rendered}=run(modules[i],points,theme,false);
                assert.equal(rendered,rows[i].rendered);
                if(r>=0) rows[i].ms.push(ms);
            }
        }
        for(const row of rows){
            row.median_ms=median(row.ms);
            row.p95_ms=row.ms.toSorted((a,b)=>a-b)[Math.ceil(.95*rounds)-1];
        }
        const paired_change_pct=[0,1].map(i=>median(rows[i+2].ms.map((value,j)=>
            100*(value/rows[i].ms[j]-1))));
        runs.push({trace,theme:theme?"dark":"light",digest:refs[0].digest,rows,paired_change_pct});
    }
}
for (const {api,h} of modules) api.gpui_web_destroy(h);
console.log(JSON.stringify({cpu:cpus()[0].model,node:process.version,scene:102,viewport:[760,320],
    reverse,names,modules:modules.map(({sha256,bytes})=>({sha256,bytes})),rounds,warmups,traces,runs,
    methodology:"Whole trace in ms. One pointer and one step per point including status and allocation-counter reads. Initial frame and parity hashing outside timings. Rotating and reversing order. p95 is nearest rank over trace totals. No browser presentation."},null,2));
