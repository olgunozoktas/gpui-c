"""Exercise repeated 760 × 320 mounts under the shipping WASM memory ceiling."""
import argparse
import json
from pathlib import Path
import shutil

from bench_gsap_arena import LOAD, SNAPSHOT, TARGETS, encoded, inspect_wasm, sync_playwright
from test_plain_mounts import TRACE

REPORTS = Path(__file__).resolve().parents[1] / "reports/benchmarks"
CYCLES = 10
CAP = 256 * 1024 * 1024

# Measure capacity in a separate instance before trying the two workloads that
# must stop at capacity without deliberately making an extra allocation.
PROBE = """({mode, capacity, cycles, simd, gsap, hash, cap}) => {
    const e = globalThis.scene, slots = Array(8).fill(0), stale = new Set();
    if (e.gpui_web_has_simd128() !== simd || Boolean(e.gpui_web_gsap_enabled?.()) !== gsap)
        throw Error("wrong WASM variant");
    const bytes = () => e.memory.buffer.byteLength;
    const result = {initial_bytes:bytes(), rounds:[]};
    const live = () => slots.filter(Boolean);
    function checkStale() {
        for (const h of stale)
            if (e.gpui_web_step(h,32) !== -1 || e.gpui_web_fb_ptr(h) !== 0)
                throw Error("stale handle " + h);
    }
    function render(t) {
        for (const h of live()) {
            if (e.gpui_web_select_scene(h,1) < 0 || e.gpui_web_step(h,t) !== 1 ||
                e.gpui_web_fb_hash_lo(h) !== hash || e.gpui_web_last_frame_allocs(h) !== 0 ||
                e.gpui_web_step(h,t+16) !== 0 ||
                e.gpui_web_last_frame_allocs(h) !== 0)
                throw Error("dashboard " + h);
        }
    }
    function retire(h,t) {
        // Exercise the animation lab with reduced motion before releasing the slot.
        if (e.gpui_web_select_scene(h,119) < 0 || e.gpui_web_set_prop_i32(h,15,1) < 0 ||
            e.gpui_web_get_prop_i32(h,15) !== 1 || e.gpui_web_step(h,t) !== 1)
            throw Error("motion setup");
        const before = e.gpui_web_fb_hash_lo(h);
        if (e.gpui_web_action(h,7) < 0 || e.gpui_web_step(h,t+16) !== 1 ||
            e.gpui_web_fb_hash_lo(h) === before || e.gpui_web_step(h,t+32) !== 0 ||
            (gsap && e.gpui_web_gsap_active_tweens(h) !== 0))
            throw Error("motion did not settle");
        e.gpui_web_destroy(h);
        stale.add(h);
    }
    for (let round=0; round<=cycles; ++round) {
        const t = 16 + round*128, mounts = [];
        let rejected = null;
        for (let i=0; i<capacity; ++i) {
            if (slots[i]) continue;
            const h = e.gpui_web_create(760,320,1);
            if (!h) {
                rejected = live().length+1;
                break;
            }
            if (slots.includes(h) || stale.has(h)) throw Error("duplicate handle");
            slots[i] = h;
            mounts.push(bytes());
        }
        if (mode === "failed_create" && !rejected) {
            if (e.gpui_web_create(760,320,1) !== 0) throw Error("ninth mount");
            rejected = 9;
        }
        checkStale();
        render(t);
        const count = live().length, peak = bytes();
        for (let i=0; i<slots.length; ++i) {
            if (!slots[i]) continue;
            if (mode === "partial" && round < cycles && (i+round)%2) continue;
            retire(slots[i], t+32);
            slots[i] = 0;
        }
        checkStale();
        render(t+80);
        if (bytes() > cap) throw Error("memory ceiling");
        result.rounds.push({count, mounts, rejected_at:rejected, peak_bytes:peak,
                            survivors:live().length, retained_bytes:bytes()});
    }
    result.destroyed = stale.size;
    return result;
}"""


def check(plain, gsap, observe):
    data = dict(cycles=CYCLES, max_bytes=CAP, regressions=[])
    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        data["browser"] = browser.version
        for profile, folder, minimum in (("plain", plain, 6), ("gsap", gsap, 5)):
            enabled = profile == "gsap"
            file, key = ("gsap-cache.json", "snapshot") if enabled else ("interner-plain.json", "trace")
            reference = json.loads((REPORTS / file).read_text())[key]
            for target in TARGETS:
                path = folder / f"gpui-c-{target}.wasm"
                info = inspect_wasm(path)
                memory, = info["memories"]
                if memory["max_pages"] * 65536 != CAP:
                    raise ValueError(f"{path} must use the 256 MiB cap")
                row = data.setdefault(profile, {})[target] = dict(sha256=info["sha256"])
                page = browser.new_page()
                module = encoded(path)
                page.evaluate(LOAD, ["scene", module])
                trace = page.evaluate(SNAPSHOT, "scene") if enabled else page.evaluate(TRACE)
                if len(trace) != 48 or trace != reference:
                    raise ValueError(f"{path} changed the reference trace")
                row.update(frames=len(trace), dashboard_hash=trace[0][1])
                capacity = 8
                for mode in ("failed_create", "normal", "partial"):
                    page.evaluate(LOAD, ["scene", module])
                    params = dict(mode=mode, capacity=capacity, cycles=CYCLES, gsap=enabled,
                                  simd=int(target == "simd128"), hash=trace[0][1], cap=CAP)
                    result = row[mode] = page.evaluate(PROBE, params)
                    counts = [r["count"] for r in result["rounds"]]
                    if mode == "failed_create":
                        capacity = row["capacity"] = counts[0]
                    peaks = {r["retained_bytes"] for r in result["rounds"]}
                    if not observe and len(peaks) != 1:
                        raise ValueError(f"Memory grew after initial fill: {profile}/{target}/{mode}")
                    if capacity < minimum or any(n != capacity for n in counts):
                        data["regressions"].append(dict(profile=profile, target=target,
                                                        mode=mode, counts=counts))
                page.close()
        browser.close()
    print(json.dumps(data, allow_nan=False))
    if data["regressions"] and not observe:
        raise SystemExit(f"Mount capacity regression: {data['regressions']}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plain", type=Path)
    parser.add_argument("gsap", type=Path)
    parser.add_argument("--observe", action="store_true", help="report capacity loss without failing")
    check(**vars(parser.parse_args()))
