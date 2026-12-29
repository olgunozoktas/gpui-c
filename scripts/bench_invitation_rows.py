"""Paired invitation row mutations in hidden Chromium forms."""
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

BASE = "2b7c8054150ed70401188f9253af659fb340944d"
WORK = """async ({size, position}) => {
  const samples = {};
  const fixtures = {};
  const host = document.querySelector("main");
  for (const version of ["before", "after"]) {
    const {mountInvitations} = await import("./"+version+"/invitations.js");
    const scope = host.appendChild(document.createElement("div")).attachShadow({mode:"open"});
    const app = mountInvitations(scope);
    const list = app.root.querySelector('[data-gpui-part="list"]');
    const add = app.root.querySelector('[data-gpui-part="add"]');
    for (let i = 1; i < size; ++i) add.click();
    fixtures[version] = {app, list, add};
    samples[version+"Add"] = [];
    samples[version+"Remove"] = [];
  }
  await Promise.resolve();
  for (let round = -3; round < 18; ++round) {
    for (const version of round % 2 ? ["before","after"] : ["after","before"]) {
      const {app, list, add} = fixtures[version];
      let addTime = 0, removeTime = 0;
      for (let i = 0; i < 12; ++i) {
        const row = position === "first" ? list.firstElementChild : list.lastElementChild.previousElementSibling;
        const button = row.querySelector("button");
        const id = button.dataset.gpuiId;
        const start = performance.now();
        button.click();
        await Promise.resolve();
        removeTime += performance.now() - start;
        if (list.childElementCount !== size-1 || app.inspect(id) !== null) throw Error("Removal failed");
        const middle = performance.now();
        add.click();
        await Promise.resolve();
        addTime += performance.now() - middle;
        if (list.childElementCount !== size || !app.inspect(list.lastElementChild.querySelector("input").dataset.gpuiId))
          throw Error("Append failed");
      }
      let index = 0;
      for (const row of list.children) {
        if (row.getAttribute("aria-label") !== "Recipient " + ++index ||
            row.querySelector("button").getAttribute("aria-label") !== "Remove recipient " + index)
          throw Error("Wrong label");
      }
      if (round >= 0) {
        samples[version+"Add"].push(addTime * 1000 / 12);
        samples[version+"Remove"].push(removeTime * 1000 / 12);
      }
    }
  }
  for (const {app} of Object.values(fixtures)) app.destroy();
  return samples;
}"""


def run(directory):
    current = verify()
    hashes = {"before": {}, "after": {}}
    for version in hashes:
        dest = directory / version
        dest.mkdir()
        for name in ("agent.js", "shell.js", "invitations.js"):
            data = subprocess.check_output(["git", "show", f"{BASE}:ui-kit/{name}"], cwd=KIT) \
                if version == "before" else (KIT / name).read_bytes()
            digest = hashlib.sha256(data).hexdigest()
            if version == "after" and digest != current[name]:
                raise ValueError("Fixture mismatch: " + name)
            hashes[version][name] = digest
            (dest / name).write_bytes(data)
    (directory / "index.html").write_text('<!doctype html><main style="display:none"></main>')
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
            for position in ("first", "penultimate"):
                for size in (10, 500):
                    samples = page.evaluate(WORK, dict(position=position, size=size))
                    if errors:
                        raise errors[0]
                    cases.append(dict(session=session, position=position, size=size, samples=samples,
                                      median={k:statistics.median(v) for k,v in samples.items()}))
            browser.close()
        server.shutdown()
    return dict(base=BASE, hashes=hashes, chromium=browser.version, platform=platform.platform(),
                viewport=VIEWPORT, cases=cases, scope="Hidden forms in separate shadow roots, no CSS or paint. Synthetic clicks "
                "through a microtask checkpoint. Three warmups, 18 alternating paired blocks of "
                "12 remove/add cycles. Microseconds per operation. Assertions outside timing.")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as temp:
        print(json.dumps(run(Path(temp)), indent=2))
