"""Compare public form inspection and DOM discovery on intact, idle forms."""
import hashlib
import json
import platform
import shutil
import statistics
import tempfile
import threading
from functools import partial
from http.server import ThreadingHTTPServer
from pathlib import Path

from bench_inbox_source import IsolatedHandler, KIT, VIEWPORT, sync_playwright, verify

WORK = """async ({kind, size}) => {
  const mod = await import("./after/"+kind+".js");
  const host = document.querySelector("main");
  const app = kind === "settings" ? mod.mountSettings(host) : mod.mountInvitations(host);
  const add = app.root.querySelector('[data-gpui-part="add"]');
  for(let i=1; i<size; i++) add.click();
  const selector = "[data-gpui-action]";
  const controls = [...app.root.querySelectorAll(selector)];
  if (controls.length !== (kind==="settings" ? 6 : size*3+3)) throw Error("Wrong fixture");
  const ids = Array.from({length:1000},(_,i) =>
    i%5===4 ? "missing-"+i : controls[(i-Math.floor(i/5))%controls.length].dataset.gpuiId);
  const phase = JSON.parse(app.root.dataset.gpuiState).phase;
  const {inspectFormControl} = await import("./after/agent.js");
  function read(el, id) {
    return el ? inspectFormControl(app.root, {el,parent:el.parentNode,action:el.dataset.gpuiAction}, id, phase) : null;
  }
  const samples = {inspect:[], selector:[], scan:[]};
  const methods = {
    inspect:id => app.inspect(id),
    selector:id => read(app.root.querySelector('[data-gpui-id="'+CSS.escape(id)+'"]'), id),
    scan:id => read([...app.root.querySelectorAll(selector)].find(b=>b.dataset.gpuiId===id), id)
  };
  void host.offsetHeight;
  const expected = ids.map(methods.selector);
  if (expected.filter(x=>!x).length!==200) throw Error("Wrong miss count");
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
    hashes = {}
    dest = directory / "after"
    dest.mkdir()
    for name in ("agent.js","shell.js","settings.js","invitations.js","kit.css","settings.css","invitations.css"):
        data = (KIT / name).read_bytes()
        hashes[name] = hashlib.sha256(data).hexdigest()
        if hashes[name] != current[name]:
            raise ValueError("Fixture mismatch: " + name)
        (dest / name).write_bytes(data)
    css = "".join(f'<link rel="stylesheet" href="after/{name}.css">' for name in ("kit", "settings", "invitations"))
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
            for kind in ("settings", "invitations"):
                for size in ((1,) if kind == "settings" else (1, 10, 100)):
                    samples = page.evaluate(WORK, dict(kind=kind, size=size))
                    if errors:
                        raise errors[0]
                    cases.append(dict(session=session, kind=kind, size=size, samples=samples,
                                      median={k:statistics.median(v) for k,v in samples.items()}))
            browser.close()
        server.shutdown()
    return dict(hashes=hashes, chromium=browser.version, platform=platform.platform(),
                viewport=VIEWPORT, cases=cases, scope="Idle forms. Size counts recipients for invitations. "
                "Three warmups, 18 measured rotating blocks. Microseconds per ID, 1000 IDs per block "
                "including 200 misses. Shared snapshot reader, cached phase for DOM baselines. "
                "No geometry, colors, setup, rendering or teardown.")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as temp:
        print(json.dumps(run(Path(temp)), indent=2))
