// node tests/test_pointer_idle.mjs OLD_WASM NEW_WASM
// Obtain OLD_WASM with git show 7dc3ff8:wasm/gpui-c-scalar.wasm (or simd128).
import assert from "node:assert/strict";
import {readFileSync} from "node:fs";

const paths = process.argv.slice(2);
assert.equal(paths.length, 2, "expected OLD_WASM NEW_WASM");
const [old, current] = paths.map(path => new WebAssembly.Instance(
    new WebAssembly.Module(readFileSync(path)), {env: {now_ms: () => 0}}).exports);
for (const name of ["gpui_web_has_simd128", "gpui_web_gsap_enabled"])
    assert.equal(current[name]?.(), old[name]?.(), name);

function snapshot(api, h) {
    const mem = Buffer.from(api.memory.buffer);
    const width = api.gpui_web_fb_width(h), height = api.gpui_web_fb_height(h);
    const start = api.gpui_web_fb_ptr(h);
    const pixels = mem.subarray(start, start + width * height * 4);
    assert.ok(start && pixels.length === width * height * 4);
    const nodes = Array.from({length: api.gpui_web_a11y_count(h)}, (_, i) => {
        const p = api.gpui_web_a11y_label_ptr(h, i);
        return {
            id: api.gpui_web_a11y_id(h, i).toString(),
            parent: api.gpui_web_a11y_parent_id(h, i).toString(),
            role: api.gpui_web_a11y_role(h, i),
            label: p ? mem.toString("utf8", p, mem.indexOf(0, p)) : null,
            flags: api.gpui_web_a11y_flags(h, i),
            value: api.gpui_web_a11y_value(h, i),
            bounds: [0,1,2,3].map(axis => api.gpui_web_a11y_bound(h, i, axis)),
        };
    });
    const props = [1,2,3,4,12,100,101].map(id => api.gpui_web_get_prop_i32(h, id));
    return {pixels, state: {width, height, nodes, props, slider: api.gpui_web_get_prop_f32(h, 5)}};
}

for (const dark of [0, 1]) {
    const h = old.gpui_web_create(760, 320, 1);
    assert.ok(h);
    assert.equal(current.gpui_web_create(760, 320, 1), h);
    function send(name, ...args) {
        const method = "gpui_web_" + name;
        const rc = old[method](h, ...args);
        assert.equal(current[method](h, ...args), rc, name);
        return rc;
    }
    const ok = (...args) => assert.equal(send(...args), 0, args[0]);
    const pointer = (x, y, down = 0, click = 0) => ok("pointer", x, y, down, click);
    let frames = 0, skipped = 0;
    function step(description, allowSkip = false) {
        const time = ++frames * 16;
        const where = "dark=" + dark + " step=" + frames + " " + description;
        const a = old.gpui_web_step(h, time);
        const b = current.gpui_web_step(h, time);
        assert.ok(a >= 0, where);
        if (allowSkip && a === 1 && b === 0) skipped++;
        else assert.equal(b, a, where);
        assert.equal(current.gpui_web_last_frame_allocs(h), 0, where);
        const ref = snapshot(old, h), actual = snapshot(current, h);
        assert.deepEqual(actual.state, ref.state, where);
        assert.ok(actual.pixels.equals(ref.pixels), where + " framebuffer");
        return b;
    }
    const move = (x, y) => { pointer(x, y); step("move " + x + "," + y, true); };
    ok("set_prop_i32", 1, dark);
    // Scene and property pairs for switch, checkbox and button.
    for (const [scene, prop] of [[102, 4], [101, 3], [100, 12]]) {
        ok("select_scene", scene);
        pointer(10, 10);
        step("scene " + scene);
        const {nodes} = snapshot(old, h).state;
        assert.equal(nodes.length, scene === 100 ? 4 : 3);
        move(11, 10);
        let hoverSkips = 0;
        for (const {bounds: [x,y,w,height]} of nodes) {
            move(x, y);
            const before = skipped;
            move(x + 1, y + 1);
            move(x + w - 0.25, y + height - 0.25);
            hoverSkips += skipped - before;
            move(x + w, y + height);
        }
        assert.ok(hoverSkips > 0, "no hover moves skipped for scene " + scene);
        const first = BigInt(nodes[0].id);
        ok("focus", scene, first);
        pointer(12, 10);
        step("focused");
        pointer(200, 130, 1);
        step("pressed");
        pointer(201, 130);
        step("released");
        const clicks = old.gpui_web_get_prop_i32(h, 100);
        pointer(202, 130, 1, 1);
        pointer(202, 130);
        pointer(500, 180);
        assert.ok(send("activate", scene, first) < 0);
        assert.equal(step("queued click"), 3);
        pointer(501, 180);
        step("click follow-up");
        assert.equal(current.gpui_web_get_prop_i32(h, 100), clicks + 1);
        assert.equal(step("settled"), 0);
        ok("set_prop_i32", prop, 1 - old.gpui_web_get_prop_i32(h, prop));
        pointer(502, 180);
        step("changed property");
        ok("activate", scene, first);
        pointer(12, 10);
        step("activate and leave");
        step("activation follow-up");
    }
    ok("set_prop_i32", 2, 1);
    pointer(200, 130);
    step("disabled buttons");
    const disabledBefore = skipped;
    move(10, 10);
    assert.equal(skipped, disabledBefore + 1, "leaving a disabled button");
    assert.ok(send("activate", 100, 1001n) < 0);
    ok("select_scene", 102);
    assert.ok(send("activate", 100, 1003n) < 0);
    assert.ok(send("focus", 102, 1003n) < 0);
    pointer(201, 130);
    step("switch after button");
    ok("resize", 390, 320, 1);
    pointer(202, 130);
    step("resize");
    move(340, 130);
    move(360, 130);
    pointer(200, 130, 1, 1);
    pointer(200, 130);
    ok("select_scene", 103);
    step("discard previous scene click");
    for (const x of [60, 120, 240, 300]) {
        pointer(x, 200, 1);
        step("slider drag");
    }
    pointer(300, 200);
    step("slider release");
    ok("select_scene", 119);
    ok("action", 7);
    for (let i = 0; i < 12; i++) {
        if (i === 4) ok("select_scene", 102);
        if (i === 8) ok("select_scene", 119);
        pointer(10 + i, 10);
        assert.equal(step("animation"), 3);
    }
    send("destroy");
    assert.ok(send("pointer", 0, 0, 0, 0) < 0);
    console.log({dark, frames, skipped});
}
