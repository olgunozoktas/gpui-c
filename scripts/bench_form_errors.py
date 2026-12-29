"""Compare finding published invalid field IDs through errors and per-field inspect."""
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

WORK = """async ({kind, size, count, iterations}) => {
  const host = document.querySelector("main");
  const invitations = kind === "invitations";
  const settings = kind === "settings";
  const app = invitations ? (await import("./after/invitations.js")).mountInvitations(host)
    : settings ? (await import("./after/settings.js")).mountSettings(host)
    : (await import("./after/account.js")).mountAccount(host, {mode:kind});
  const root = app.root;
  const form = root.matches("form") ? root : root.querySelector("form");
  const add = form.querySelector('[data-gpui-part="add"]');
  if (invitations) for (let i=1; i<size; ++i) add.click();
  const fields = [...form.querySelectorAll("input:not([type=checkbox])")];
  if (fields.length !== size) throw Error("Wrong field count");
  fields.forEach((field,i) => {
    field.value = i < size-count ? i+"@example.invalid" : "";
    field.dispatchEvent(new Event("input",{bubbles:true}));
  });
  form.requestSubmit();
  await Promise.resolve();
  void host.offsetHeight;
  const ids = fields.map(el => el.dataset.gpuiId);
  const expected = JSON.stringify(ids.slice(size-count));
  const methods = {
    errors:() => app.errors().map(entry => entry.id),
    inspect:() => ids.filter(id => app.inspect(id)?.invalid)
  };
  const samples = {errors:[], inspect:[]};
  for (let i=-3; i<18; ++i) {
    for (const name of i%2 ? ["errors","inspect"] : ["inspect","errors"]) {
      const read = methods[name];
      const results = new Array(iterations);
      const start = performance.now();
      for (let n=0; n<iterations; ++n) results[n] = read();
      const us = (performance.now()-start)*1000/iterations;
      if (results.some(result => JSON.stringify(result) !== expected)) throw Error("Wrong IDs");
      if (i>=0) samples[name].push(us);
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
    modules = ("settings", "account", "invitations")
    styles = ("kit", "shell", *modules)
    for name in ["agent.js", "shell.js", *(x+".js" for x in modules), *(x+".css" for x in styles)]:
        data = (KIT / name).read_bytes()
        hashes[name] = hashlib.sha256(data).hexdigest()
        if hashes[name] != current[name]:
            raise ValueError("Fixture mismatch: " + name)
        (dest / name).write_bytes(data)
    css = "".join(f'<link rel="stylesheet" href="after/{name}.css">' for name in styles)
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
            for kind, size, count in (("settings", 1, 1), ("login", 2, 2), ("forgot-password", 1, 1),
                                      ("invitations", 10, 1), ("invitations", 250, 1), ("invitations", 250, 250)):
                params = dict(kind=kind, size=size, count=count, iterations=max(12, 600//size))
                samples = page.evaluate(WORK, params)
                if errors:
                    raise errors[0]
                cases.append(dict(session=session, **params, samples=samples,
                                  median={k:statistics.median(v) for k,v in samples.items()}))
            browser.close()
        server.shutdown()
    return dict(hashes=hashes, chromium=browser.version, platform=platform.platform(),
                viewport=VIEWPORT, cases=cases, scope="Microseconds per full list of invalid IDs after "
                "submission. Last count fields are blank. errors() projects IDs, inspect() filters "
                "precomputed IDs. Three warmups, 18 alternating paired blocks. Setup, submission, "
                "rendering and result checks excluded.")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as temp:
        print(json.dumps(run(Path(temp)), indent=2))
