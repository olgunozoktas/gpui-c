"""Compare rendered WASM previews byte for byte across two trusted sites."""
import argparse
import json
import shutil
import threading
from functools import partial
from http.server import ThreadingHTTPServer
from pathlib import Path

from playwright.sync_api import sync_playwright

from bench_tab_keys import Handler


COMPARE = """async ({scenes, scalar}) => {
  const apps = [];
  for (const site of ["base","candidate"]) {
    const {loadGpuiWasmModule} = await import("/"+site+"/wasm/gpui-c.js");
    const runtime = await loadGpuiWasmModule({forceScalar:scalar});
    if (runtime.meta.variant !== (scalar ? "scalar" : "simd128")) throw Error("wrong variant");
    const canvas = document.createElement("canvas");
    const root = document.createElement("div");
    document.body.append(canvas,root);
    apps.push(runtime.mountCanvas(canvas,{a11yRoot:root,sceneId:100,width:351,height:320}));
  }
  function pixels(api,scene,width,dark,open) {
    api.resize(width,320);
    api.selectScene(scene);
    api.setPropI32(1,dark);
    if (scene===108) api.setPropI32(11,open);
    if (api.stepNow(500)<0) throw Error("step failed");
    const h = api.handle, ex = api.ex;
    if (ex.gpui_web_fb_width(h)!==width || ex.gpui_web_fb_height(h)!==320)
      throw Error("incorrect dimensions");
    const data = new Uint8Array(ex.memory.buffer,ex.gpui_web_fb_ptr(h)>>>0,width*320*4).slice();
    if (open) {
      if (!api.inspect("1032")?.state.focused) throw Error("missing modal");
      api.setPropI32(11,0);
      api.stepNow(501);
      // A second app in this document would otherwise blur only its peer.
      document.activeElement.blur();
      api.stepNow(502);
    }
    return data;
  }
  let count = 0;
  for (const scene of scenes) for (const width of [351,760]) for (const dark of [0,1]) {
    for (const open of scene===108 ? [0,1] : [0]) {
      const [a,b] = apps.map(api=>pixels(api,scene,width,dark,open));
      for (let i=0;i<a.length;i++) if (a[i]!==b[i])
        throw Error(JSON.stringify({scene,width,dark,open,byte:i,base:a[i],candidate:b[i]}));
      count++;
    }
  }
  apps.forEach(api=>api.destroy());
  return count;
}"""


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("root", type=Path, help="Directory containing base/ and candidate/")
    args = parser.parse_args()
    catalog = json.loads((Path(__file__).resolve().parents[1]/"docs/catalog.json").read_text())
    scenes = [c["scene_id"] for c in catalog["components"] if c["browser_capable"]]
    handler = partial(Handler, directory=str(args.root))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        for scalar in (True, False):
            page = browser.new_page()
            page.goto(f"http://127.0.0.1:{server.server_port}/base/wasm/manifest.json")
            page.set_content("<body></body>")
            count = page.evaluate(COMPARE, dict(scenes=scenes, scalar=scalar))
            print("scalar" if scalar else "simd128", count, "identical frames")
            page.close()
        browser.close()
        server.shutdown()
