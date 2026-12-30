"""Compare complete WASM framebuffers around 64-pixel tile boundaries."""
import json
from pathlib import Path
import shutil
import sys
import subprocess
import tempfile

from bench_gsap_arena import LOAD, TARGETS, encoded, sync_playwright

COMPARE = """scenes => {
  let frames=0, pixels=0;
  for(const width of [383,384,385,767,768,769]){
    const height=321;
    const instances=[globalThis.before,globalThis.after].map(e=>{
      const h=e.gpui_web_create(width,height,1);
      if(!h || e.gpui_web_fb_width(h)!==width || e.gpui_web_fb_height(h)!==height)
        throw Error("unexpected framebuffer size");
      return {e,h};
    });
    for(const scene of scenes) for(const dark of [0,1]){
      const [a,b]=instances.map(({e,h})=>{
        if(e.gpui_web_select_scene(h,scene)<0 || e.gpui_web_set_prop_i32(h,1,dark)<0) throw Error("setup");
        const rc=e.gpui_web_step(h,(frames+1)*16);
        if(rc<0 || !(rc&1)) throw Error("paint");
        const ptr=e.gpui_web_fb_ptr(h);
        if(!ptr) throw Error("framebuffer");
        return new Uint32Array(e.memory.buffer,ptr,width*height);
      });
      for(let i=0;i<a.length;i++){
        if(a[i]!==b[i]) throw Error(JSON.stringify({scene,dark,width,x:i%width,
          y:Math.floor(i/width),before:a[i],after:b[i]}));
      }
      frames++;
      pixels+=a.length;
    }
    for(const {e,h} of instances) e.gpui_web_destroy(h);
  }
  return {frames,pixels};
}"""


def check_rows(page, target, root):
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp) / "tiles.wasm"
        build = root / "build" / f"web-{target}-gsap"
        subprocess.run([
            "clang", "--target=wasm32-unknown-unknown", "-std=c23", "-O3", "-nostdlib",
            "-mbulk-memory", "-msimd128" if target == "simd128" else "-mno-simd128",
            "-Iwasm/include", "-Iinclude", "-DGPUI_WEB_BUILD=1",
            "-Wl,--no-entry,--gc-sections,--export=test_tile_rows",
            "-Wl,--allow-undefined-file=wasm/imports.syms",
            "-Wl,--initial-memory=16777216,--max-memory=268435456",
            "tests/wasm_tile_rows.c", build / "CMakeFiles/gpui_web_module.dir/wasm/wasm_libc.c.obj",
            build / "libgpui_c.a", "-o", out,
        ], cwd=root, check=True)
        page.evaluate(LOAD, ["fixture", encoded(out)])
        line = page.evaluate("()=>fixture.test_tile_rows()")
        if line:
            raise ValueError(f"{target} tests/wasm_tile_rows.c:{line}")


def compare(before, after):
    path = Path(__file__).resolve().parents[1] / "docs/catalog.json"
    components = json.loads(path.read_text())["components"]
    scenes = [1] + [c["scene_id"] for c in components if c["browser_capable"]]
    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        for target in TARGETS:
            page = browser.new_page()
            check_rows(page, target, path.parents[1])
            for key, folder in (("before", before), ("after", after)):
                page.evaluate(LOAD, [key, encoded(folder / f"gpui-c-{target}.wasm")])
            print(target, page.evaluate(COMPARE, scenes))
            page.close()
        browser.close()


if __name__ == "__main__":
    compare(*map(Path, sys.argv[1:]))
