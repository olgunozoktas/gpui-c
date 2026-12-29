"""Verify the public canvas adapter after another instance detaches its buffer."""
import base64
from pathlib import Path
import shutil
import sys

from bench_gsap_arena import LOAD, TARGETS, encoded, sync_playwright

GROW = """async src => {
    const {GpuiWasmRuntime} = await import(src);
    const e = globalThis.scene, rt = new GpuiWasmRuntime(e, {});
    const mount = () => rt.mountCanvas(document.createElement('canvas'),
                                     {width:760,height:320,sceneId:101});
    const a = mount();
    const old = new Uint8Array(e.memory.buffer);
    const b = mount();
    if (old.byteLength !== 0) throw Error("second mount did not detach typed array");
    for (const inst of [a,b]) {
        // Force a new scene so a stale canvas cannot pass by coincidence.
        if (e.gpui_web_select_scene(inst.handle, 106) < 0 ||
            !(inst.stepNow(performance.now()) & 1)) throw Error("no repaint");
        const ptr = e.gpui_web_fb_ptr(inst.handle);
        const current = new Uint8Array(e.memory.buffer, ptr, 760*320*4);
        const actual = inst.ctx.getImageData(0,0,760,320).data;
        if (!ptr || !current.every((v,i) => v === actual[i])) throw Error("canvas mismatch");
    }
    b.destroy();
    a.destroy();
}"""


def run(folders):
    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        for folder in folders:
            source = "data:text/javascript;base64," + base64.b64encode((folder / "gpui-c.js").read_bytes()).decode()
            for target in TARGETS:
                page = browser.new_page()
                page.evaluate(LOAD, ["scene", encoded(folder / f"gpui-c-{target}.wasm")])
                page.evaluate(GROW, source)
                page.close()
                print(folder.name, target, "PASS")
        browser.close()


if __name__ == "__main__":
    run(list(map(Path, sys.argv[1:])) or [Path("dist/web"), Path("dist/web-gsap")])
