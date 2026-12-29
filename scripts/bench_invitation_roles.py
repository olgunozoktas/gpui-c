"""Compare invalid-list role edits against the original invitations module."""
import hashlib
import json
import shutil
import statistics
import subprocess
import tempfile
import threading
from functools import partial
from http.server import ThreadingHTTPServer
from pathlib import Path

from playwright.sync_api import sync_playwright

from bench_app_shell import Handler, KIT, VIEWPORT

BASE = "f647e7a"
WORK = """async rows => {
  const forms = [];
  for (const version of ["before", "after"]) {
    const {mountInvitations} = await import("./" + version + "/invitations.js");
    const host = document.body.appendChild(document.createElement("div"));
    host.style.display = "none";
    const form = mountInvitations(host);
    const add = form.root.querySelector('[data-gpui-part="add"]');
    for (let i = 1; i < rows; i++) add.click();
    form.root.requestSubmit();
    const select = form.root.querySelector("select");
    const samples = [];
    forms.push({version, samples, run() {
      const start = performance.now();
      for (let i = 0; i < 50; i++) {
        select.selectedIndex = 1 - select.selectedIndex;
        select.dispatchEvent(new Event("input", {bubbles:true}));
        select.dispatchEvent(new Event("change", {bubbles:true}));
        if (JSON.parse(select.dataset.gpuiState).index !== select.selectedIndex)
          throw Error("Stale role metadata");
      }
      const us = (performance.now() - start) * 1000 / 50;
      if (JSON.parse(form.root.dataset.gpuiState).phase !== "invalid" ||
          form.root.querySelectorAll('[aria-invalid="true"]').length !== rows)
        throw Error("Lost address errors");
      return us;
    }, destroy() { form.destroy(); host.remove(); }});
  }
  for (let b = -4; b < 24; b++) {
    for (const item of b % 2 ? forms : [...forms].reverse()) {
      const sample = item.run();
      if (b >= 0) item.samples.push(sample);
      await Promise.resolve();
    }
  }
  for (const item of forms) item.destroy();
  return Object.fromEntries(forms.map(item => [item.version, item.samples]));
}"""


def run(folder):
    hashes = {}
    for variant in ("before", "after"):
        target = folder / variant
        target.mkdir()
        for name in ("agent.js", "shell.js", "invitations.js"):
            data = (KIT / name).read_bytes()
            if name == "invitations.js" and variant == "before":
                data = subprocess.check_output(["git", "show", BASE + ":ui-kit/" + name], cwd=KIT.parent)
            (target / name).write_bytes(data)
            hashes[f"{variant}/{name}"] = hashlib.sha256(data).hexdigest()
    (folder / "index.html").write_text("<!doctype html><body></body>")
    with ThreadingHTTPServer(("127.0.0.1", 0), partial(Handler, directory=str(folder))) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        page = browser.new_page(viewport=VIEWPORT)
        page.goto(f"http://127.0.0.1:{server.server_port}/")
        cases = []
        for rows in (1, 10, 100, 500):
            samples = page.evaluate(WORK, rows)
            cases.append(dict(rows=rows, block_us=samples, median_us={
                key: statistics.median(values) for key, values in samples.items()}))
        print(json.dumps(dict(chromium=browser.version, baseline=BASE, hashes=hashes,
                              workload="Hidden invalid form, 24 paired blocks of 50 input/change event pairs after 4 warmups, including agent index checks, excluding rendering",
                              cases=cases), indent=2))
        browser.close()
        server.shutdown()


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        run(Path(tmp))
