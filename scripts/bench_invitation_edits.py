"""Paired invitation invalid-list edits in hidden Chromium forms."""
import argparse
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

BASE = "087324e5827b5e656a8d622effbe2ffc15f1004b"
WORK = """async ({size, scenario}) => {
  const samples = {};
  const fixtures = {};
  const host = document.querySelector("main");
  for (const version of ["before", "after"]) {
    const {mountInvitations} = await import("./"+version+"/invitations.js");
    const scope = host.appendChild(document.createElement("div")).attachShadow({mode:"open"});
    const app = mountInvitations(scope);
    const add = app.root.querySelector('[data-gpui-part="add"]');
    for (let i = 1; i < size; ++i) add.click();
    const fields = [...app.root.querySelectorAll("input")];
    fields.forEach((el,i) => el.value = i+"@example.invalid");
    fields.at(-1).value = "";
    app.root.requestSubmit();
    fixtures[version] = {app, fields};
    samples[version+"Edit"] = [];
    samples[version+"Preview"] = [];
  }
  await Promise.resolve();
  for (let round = -3; round < 18; ++round) {
    for (const version of round % 2 ? ["before","after"] : ["after","before"]) {
      const {app, fields} = fixtures[version];
      const input = fields[0], other = fields[1];
      const alternate = scenario === "duplicate" ? "1@EXAMPLE.INVALID" : "invalid";
      const start = performance.now();
      for (let i = 0; i < 24; ++i) {
        input.value = i%2 ? "0@example.invalid" : alternate;
        input.dispatchEvent(new Event("input", {bubbles:true}));
        await Promise.resolve();
      }
      const edit = (performance.now()-start)*1000/24;
      const middle = performance.now();
      for (let i = 0; i < 4; ++i) {
        app.root.requestSubmit();
        await Promise.resolve();
      }
      const preview = (performance.now()-middle)*1000/4;
      function check(expected) {
        for (const el of [input, other, fields.at(-1)]) {
          if (app.inspect(el.dataset.gpuiId).invalid !== (el === expected || el === fields.at(-1)))
            throw Error("Wrong field state");
        }
        if (JSON.parse(app.root.dataset.gpuiState).phase !== "invalid") throw Error("Lost invalid phase");
      }
      check(null);
      input.value = alternate;
      input.dispatchEvent(new Event("input", {bubbles:true}));
      check(scenario === "duplicate" ? other : input);
      input.value = "0@example.invalid";
      input.dispatchEvent(new Event("input", {bubbles:true}));
      check(null);
      await Promise.resolve();
      if (round >= 0) {
        samples[version+"Edit"].push(edit);
        samples[version+"Preview"].push(preview);
      }
    }
  }
  for (const {app} of Object.values(fixtures)) app.destroy();
  return samples;
}"""


PREVIEW_BASE = "d05847c1c58f6f993cafc22a172da2b92317a8e1"
PREVIEW = """async ({size, scenario}) => {
  const samples = {};
  const fixtures = {};
  const host = document.querySelector("main");
  for (const version of ["before", "after"]) {
    const {mountInvitations} = await import("./"+version+"/invitations.js");
    const scope = host.appendChild(document.createElement("div")).attachShadow({mode:"open"});
    const app = mountInvitations(scope);
    const add = app.root.querySelector('[data-gpui-part="add"]');
    for (let i = 1; i < size; ++i) add.click();
    const fields = [...app.root.querySelectorAll("input")];
    fields.forEach((el,i) => el.value = (scenario === "dense" ? 0 : i)+"@example.invalid");
    fields.at(-1).value = "";
    app.root.requestSubmit();
    fixtures[version] = {app, fields};
    samples[version+"Correction"] = [];
    samples[version+"Preview"] = [];
  }
  await Promise.resolve();
  for (let round = -3; round < 18; ++round) {
    for (const version of round % 2 ? ["before","after"] : ["after","before"]) {
      const {app, fields} = fixtures[version];
      const edit = value => {
        fields[0].value = value;
        fields[0].dispatchEvent(new Event("input", {bubbles:true}));
      };
      let preview = 0, correction = 0;
      const cycles = size > 100 ? 6 : 24;
      for (let i=0; i<cycles; ++i) {
        const start = performance.now();
        app.root.requestSubmit();
        await Promise.resolve();
        const middle = performance.now();
        preview += middle-start;
        edit("fresh@example.invalid");
        await Promise.resolve();
        correction += performance.now()-middle;
        const invalid = el => app.inspect(el.dataset.gpuiId).invalid;
        if (invalid(fields[0]) || invalid(fields[1]) || !invalid(fields.at(-1)))
          throw Error("Wrong correction");
        edit("0@example.invalid");
        if (invalid(fields[1]) !== (scenario === "dense")) throw Error("Wrong duplicate order");
        await Promise.resolve();
      }
      if (round >= 0) {
        samples[version+"Correction"].push(correction*1000/cycles);
        samples[version+"Preview"].push(preview*1000/cycles);
      }
    }
  }
  for (const {app} of Object.values(fixtures)) app.destroy();
  return samples;
}"""


def run(directory, preview=False):
    base = PREVIEW_BASE if preview else BASE
    scenarios = ("unique", "dense") if preview else ("malformed", "duplicate")
    current = verify()
    hashes = {"before": {}, "after": {}}
    for version in hashes:
        dest = directory / version
        dest.mkdir()
        for name in ("agent.js", "shell.js", "invitations.js"):
            data = subprocess.check_output(["git", "show", f"{base}:ui-kit/{name}"], cwd=KIT) \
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
            for scenario in scenarios:
                for size in (10, 500):
                    samples = page.evaluate(PREVIEW if preview else WORK, dict(scenario=scenario, size=size))
                    if errors:
                        raise errors[0]
                    cases.append(dict(session=session, scenario=scenario, size=size, samples=samples,
                                      median={k:statistics.median(v) for k,v in samples.items()}))
            browser.close()
        server.shutdown()
    workload = ("24 cycles at 10 rows or six at 500. Each times a repeated invalid preview and first edit. "
                "The last row is empty. Other addresses are distinct or all identical. Restoration is untimed."
                if preview else "24 edits and four repeated invalid previews.")
    return dict(base=base, hashes=hashes, chromium=browser.version, platform=platform.platform(),
                viewport=VIEWPORT, cases=cases, scope="Hidden forms in separate shadow roots, no CSS or paint. Synthetic input and repeated preview "
                "through a microtask checkpoint. Three warmups, 18 alternating paired blocks of "
                + workload + " Microseconds per operation. Assertions outside timing.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--preview", action="store_true")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as temp:
        print(json.dumps(run(Path(temp), args.preview), indent=2))
