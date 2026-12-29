"""Compare current card inspection, exact selectors and complete DOM scans."""
import hashlib
import json
import platform
import shutil
import statistics
import subprocess
import tempfile
import threading
from functools import partial
from http.server import ThreadingHTTPServer
from pathlib import Path

from bench_inbox_source import IsolatedHandler, KIT, VIEWPORT, sync_playwright, verify

BASE = "852a439ac959be70d91d5c844faa1b864f892e9d"
WORK = """async ({kind, size}) => {
  const tasks = kind === "tasks";
  const mounts = {};
  for (const version of ["before", "after"]) {
    const mod = await import("./"+version+"/"+kind+".js");
    mounts[version] = tasks ? mod.mountTasks : mod.mountProjects;
  }
  const host = document.querySelector("main");
  const data = Array.from({length:10000}, (_,i) => tasks ?
    {key:"k"+i, title:"Review", status:"todo"} : {key:"k"+i,name:"Review",status:"active"});
  const options = {id:"work", [kind]:data, pageSize:size, onOpen() {}};
  const samples = {before:[], after:[], inspect:[], selector:[], scan:[]};
  for(let i=0; i<21; i++) {
    for(const v of i%2 ? ["before","after"] : ["after","before"]) {
      void host.offsetHeight;
      const start = performance.now();
      const app = mounts[v](host,options);
      if (!host.offsetHeight) throw Error("Empty host");
      const time = performance.now()-start;
      if (app.root.querySelectorAll("li").length!==size) throw Error("Wrong page");
      if (i>=3) samples[v].push(time);
      app.destroy();
    }
  }
  const app = mounts.after(host,options);
  const action = tasks ? "edit" : "pin";
  const ids = Array.from({length:100},(_,i) =>
    "work:"+action+":k"+(i%5===4 ? size+i : (i*37+1)%size));
  function snapshot(el) {
    if (!el || el.closest("[hidden],[inert],[aria-hidden=true]")) return null;
    const value = {id:el.dataset.gpuiId, action:el.dataset.gpuiAction,
      disabled:el.matches(":disabled") || !!el.closest("[aria-disabled=true]"),
      focused:el.getRootNode().activeElement===el};
    if (el.hasAttribute("aria-pressed")) value.pressed = el.getAttribute("aria-pressed")==="true";
    return value;
  }
  const methods = {
    inspect:id => app.inspect(id),
    selector:id => snapshot(app.root.querySelector('[data-gpui-id="'+CSS.escape(id)+'"]')),
    scan:id => snapshot([...app.root.querySelectorAll("li button")].find(b=>b.dataset.gpuiId===id))
  };
  void host.offsetHeight;
  const expected = ids.map(methods.selector);
  if (expected.filter(x=>!x).length!==20) throw Error("Wrong miss count");
  for (let i=0; i<21; i++) {
    const order = Object.keys(methods);
    for (const name of order.slice(i%3).concat(order.slice(0,i%3))) {
      const start = performance.now();
      const values = ids.map(methods[name]);
      const time = (performance.now()-start)*1000/ids.length;
      if (JSON.stringify(values)!==JSON.stringify(expected)) throw Error("Incorrect snapshot");
      if (i>=3) samples[name].push(time);
    }
  }
  app.destroy();
  if (host.childElementCount) throw Error("Leaked root");
  return samples;
}"""


def run(directory):
    current = verify()
    hashes = {"before": {}, "after": {}}
    for version in hashes:
        dest = directory / version
        dest.mkdir()
        for name in ("agent.js", "tasks.js", "projects.js", "kit.css", "tasks.css", "projects.css"):
            data = subprocess.check_output(["git", "show", f"{BASE}:ui-kit/{name}"], cwd=KIT) \
                if version == "before" else (KIT / name).read_bytes()
            digest = hashlib.sha256(data).hexdigest()
            if (version == "after" or name.endswith(".css")) and digest != current[name]:
                raise ValueError("Fixture mismatch: " + name)
            hashes[version][name] = digest
            (dest / name).write_bytes(data)
    css = "".join(f'<link rel="stylesheet" href="after/{name}.css">' for name in ("kit", "tasks", "projects"))
    (directory / "index.html").write_text('<!doctype html>'+css+'<main class="gk" style="width:760px"></main>')
    handler = partial(IsolatedHandler, directory=str(directory))
    cases = []
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        for session in (1, 2):
            browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
            page = browser.new_page(viewport=VIEWPORT)
            errors = []
            page.on("pageerror", lambda e: errors.append(e))
            page.goto(f"http://127.0.0.1:{server.server_port}/")
            for kind in ("tasks", "projects"):
                for size in (10, 100):
                    samples = page.evaluate(WORK, dict(kind=kind, size=size))
                    if errors:
                        raise errors[0]
                    cases.append(dict(session=session, kind=kind, size=size, samples=samples,
                                      median={k:statistics.median(v) for k,v in samples.items()}))
            browser.close()
        server.shutdown()
    return dict(base=BASE, hashes=hashes, chromium=browser.version, platform=platform.platform(),
                viewport=VIEWPORT, cases=cases, scope="10,000 local items. Three warmups, 18 measured "
                "rounds. Before/after mount in ms with forced layout, alternating. State in us per "
                "query, rotating 100-ID blocks with 20 misses. No paint, input generation or teardown.")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as temp:
        print(json.dumps(run(Path(temp)), indent=2))
