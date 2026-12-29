"""Compare two trusted GSAP-enabled bundles in fresh Chromium processes."""
import argparse
import json
import math
from pathlib import Path
import shutil

from bench_gsap_pair import LOAD, ROUNDS, SAMPLES, SNAPSHOT, WARM, encoded, sync_playwright
from inspect_wasm import inspect_wasm

ACTIVE = 8
IDLE = 32768
TARGETS = ("scalar", "simd128")

# memory.buffer can detach on growth. Read the current buffer after every mount.
MEMORY = """([limit,simd,hash,requireSameCount=true])=>{
    const e=globalThis.scene, bytes=()=>e.memory.buffer.byteLength;
    if (e.gpui_web_has_simd128()!==simd) throw Error("wrong variant");
    const result={initial:bytes()}, stale=new Set();
    for (const pass of ["mounted","reused"]) {
        const sizes=result[pass]=[], live=new Set();
        for(let i=0;i<limit;i++){
            const h=e.gpui_web_create(760,320,1);
            if(!h) break;
            if(stale.has(h) || live.has(h)) throw Error("duplicate handle");
            live.add(h);
            sizes.push(bytes());
        }
        if(!live.size || (requireSameCount && live.size!==result.mounted.length)) throw Error("mount/reuse");
        if(live.size===8 && e.gpui_web_create(760,320,1)!==0) throw Error("ninth mount");
        if(limit===8) result[pass+"_rejected_at"]=live.size+1;
        result[pass+"_peak"]=bytes();
        for(const h of live){
            if(e.gpui_web_select_scene(h,1)<0 || e.gpui_web_step(h,16)!==1 ||
               e.gpui_web_fb_hash_lo(h)!==hash) throw Error("live dashboard");
        }
        for(const h of live){
            e.gpui_web_destroy(h);
            stale.add(h);
        }
        for(const h of stale) if(e.gpui_web_step(h,32)!==-1) throw Error("stale handle");
        result[pass==="mounted"?"after_destroy":"after_reuse_destroy"]=bytes();
    }
    return result;
}"""

# Create includes the C gallery paint. Time the first dashboard step separately.
# The cold pair is the first operation after instantiate, before any warmup.
TIMING = """([warm,n,active,idle,firstHash,lastHash])=>{
    const e=globalThis.scene, ns={create:[],first_render:[],active:[],idle:[],lifecycle:[]};
    let cold_ns;
    for(let i=-1;i<warm+n;i++){
        const t0=performance.now(), h=e.gpui_web_create(760,320,1), t1=performance.now();
        if(!h || e.gpui_web_select_scene(h,1)<0) throw Error("dashboard setup");
        const t2=performance.now(), first=e.gpui_web_step(h,16), t3=performance.now();
        if(first!==1 || e.gpui_web_fb_hash_lo(h)!==firstHash ||
           e.gpui_web_step(h,32)!==0 || e.gpui_web_action(h,2)<0) throw Error("first frame");
        const create=(t1-t0)*1e6, first_render=(t3-t2)*1e6;
        if(i===-1) cold_ns={create,first_render};
        let rendered=1;
        const a=performance.now();
        for(let j=0;j<active;j++){
            const rc=e.gpui_web_step(h,48+16*j);
            rendered &= rc>0 && (rc&1);
        }
        const activeNs=(performance.now()-a)*1e6/active;
        if(!rendered || !e.gpui_web_gsap_active_tweens(h) ||
           e.gpui_web_fb_hash_lo(h)!==lastHash) throw Error("active frames");
        e.gpui_web_destroy(h);

        const start=performance.now(), k=e.gpui_web_create(760,320,1);
        if(!k || e.gpui_web_select_scene(k,1)<0 || e.gpui_web_step(k,16)!==1)
            throw Error("lifecycle");
        e.gpui_web_destroy(k);
        const lifecycle=(performance.now()-start)*1e6;

        const r=e.gpui_web_create(760,320,1);
        if(!r || e.gpui_web_select_scene(r,1)<0 || e.gpui_web_step(r,16)!==1)
            throw Error("idle setup");
        let status=0;
        const b=performance.now();
        for(let j=0;j<idle;j++) status |= e.gpui_web_step(r,32+16*j);
        const idleNs=(performance.now()-b)*1e6/idle;
        if(status || e.gpui_web_gsap_active_tweens(r) ||
           e.gpui_web_fb_hash_lo(r)!==firstHash) throw Error("idle changed");
        e.gpui_web_destroy(r);
        if(i>=warm){
            ns.create.push(create);
            ns.first_render.push(first_render);
            ns.active.push(activeNs);
            ns.idle.push(idleNs);
            ns.lifecycle.push(lifecycle);
        }
    }
    return {cold_ns,ns};
}"""


def compare(args):
    versions = ("stock", "compact")
    data = dict(warmup=WARM, samples=SAMPLES, active_frames=ACTIVE, idle_steps=IDLE,
                modules={}, memory={}, visits=[])
    bundles = {}
    limits = set()
    for target in TARGETS:
        modules = data["modules"][target] = {}
        for v in versions:
            path = getattr(args, v) / f"gpui-c-{target}.wasm"
            info = inspect_wasm(path)
            memory, = info["memories"]
            limits.add((memory["initial_pages"], memory["max_pages"]))
            modules[v] = dict(bytes=info["bytes"], sha256=info["sha256"],
                              max_bytes=memory["max_pages"] * 65536)
            bundles[target, v] = encoded(path)
    if len(limits) != 1:
        raise ValueError("unmatched memory limits")

    reference = Path(__file__).resolve().parents[1] / "reports/benchmarks/gsap-cache.json"
    snapshot = data["snapshot"] = json.loads(reference.read_text())["snapshot"]
    first, last = snapshot[0][1], snapshot[1 + ACTIVE][1]
    if len(snapshot) != 48 or first == last:
        raise ValueError("invalid dashboard reference")

    with sync_playwright() as pw:
        def run(target, v, script, arg):
            browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
            try:
                data["browser"] = browser.version
                page = browser.new_page()
                page.evaluate(LOAD, ["scene", bundles[target, v]])
                return page.evaluate(script, arg)
            finally:
                browser.close()

        for target in TARGETS:
            probes = data["memory"][target] = {}
            for v in versions:
                if run(target, v, SNAPSHOT, "scene") != snapshot:
                    raise ValueError(f"frame or agent divergence {target} {v}")
                probes[v] = {}
                for name, count in (("one", 1), ("eight", 8)):
                    params = [count, int(target == "simd128"), first]
                    probes[v][name] = run(target, v, MEMORY, params)
                if args.require_eight and len(probes[v]["eight"]["mounted"]) != 8:
                    raise ValueError(f"eight mounts failed {target} {v}")

        for i in range(args.rounds):
            order = versions if i % 2 == 0 else versions[::-1]
            results = {}
            for target in TARGETS:
                results[target] = {}
                for v in order:
                    row = run(target, v, TIMING, [WARM, SAMPLES, ACTIVE, IDLE, first, last])
                    if not all(math.isfinite(t) and t > 0 for t in row["cold_ns"].values()):
                        raise ValueError((target, v, row["cold_ns"]))
                    for key, values in row["ns"].items():
                        if len(values) != SAMPLES or not all(math.isfinite(t) and t > 0 for t in values):
                            raise ValueError((target, v, key, values))
                    results[target][v] = row
            data["visits"].append(dict(order=order, results=results))
    return data


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stock", type=Path, required=True)
    parser.add_argument("--compact", type=Path, required=True)
    parser.add_argument("--rounds", type=int, default=ROUNDS)
    parser.add_argument("--require-eight", action="store_true")
    args = parser.parse_args()
    if args.rounds < 1:
        parser.error("--rounds must be positive")
    print(json.dumps(compare(args), allow_nan=False))
