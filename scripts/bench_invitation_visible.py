"""Compare visible invitation submission, native focus and late changes."""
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

from bench_inbox_source import IsolatedHandler, KIT, sync_playwright, verify

BASE = "d00982a320a58389725a0b2fec27ecdf5da5e00e"
WORK = """async size => {
  const fixtures = {}, samples = {};
  for (const version of ["before", "after"]) {
    const {mountInvitations} = await import("./"+version+"/invitations.js");
    const host = document.body.appendChild(document.createElement("div"));
    host.hidden = true;
    const scope = host.attachShadow({mode:"open"});
    for (const name of ["kit","shell","invitations"]) {
      const link = document.createElement("link");
      link.rel = "stylesheet";
      link.href = "./"+version+"/"+name+".css";
      await new Promise((resolve,reject) => {
        link.onload = resolve;
        link.onerror = () => reject(Error("Missing CSS"));
        scope.append(link);
      });
    }
    const main = scope.appendChild(document.createElement("main"));
    main.className = "gk";
    const app = mountInvitations(main);
    const part = key => app.root.querySelector('[data-gpui-part="'+key+'"]');
    const add = part("add"), preview = part("preview");
    for (let i=1; i<size; ++i) add.click();
    const fields = [...app.root.querySelectorAll("input")];
    fields.forEach((el,i) => el.value = i+"@example.invalid");
    const last = fields.at(-1);
    let focusTime;
    const nativeFocus = last.focus.bind(last);
    last.focus = () => {
      const start = performance.now();
      nativeFocus();
      focusTime = performance.now()-start;
    };
    for (const key of ["First","FirstFocus","Late","LateFocus"]) samples[version+key] = [];
    fixtures[version] = {host, app, async run(round) {
      host.hidden = false;
      last.value = "";
      last.dispatchEvent(new Event("input", {bubbles:true}));
      if (JSON.parse(app.root.dataset.gpuiState).phase !== "editing") throw Error("Expected clean edit");
      for (const key of ["First", "Late"]) {
        if (key === "Late") last.value = "0@EXAMPLE.INVALID";
        preview.focus();
        await Promise.resolve();
        if (!app.root.offsetHeight || scope.activeElement !== preview) throw Error("Hidden fixture");
        focusTime = undefined;
        const start = performance.now();
        app.root.requestSubmit();
        await Promise.resolve();
        void app.root.offsetHeight;
        const elapsed = performance.now()-start;
        const rect = last.getBoundingClientRect();
        const expected = key === "First" ? "Enter an email address." : "This address is already listed.";
        if (focusTime === undefined || scope.activeElement !== last || rect.bottom <= 0 ||
            rect.top >= innerHeight || !app.inspect(last.dataset.gpuiId).invalid ||
            scope.getElementById(last.getAttribute("aria-describedby")).textContent !== expected)
          throw Error("Wrong feedback or focus");
        if (round >= 0) {
          samples[version+key].push(elapsed);
          samples[version+key+"Focus"].push(focusTime);
        }
      }
      last.value = "restored@example.invalid";
      last.dispatchEvent(new Event("input", {bubbles:true}));
      if (JSON.parse(app.root.dataset.gpuiState).phase !== "editing") throw Error("Correction failed");
      host.hidden = true;
    }};
  }
  for (let i=-3; i<18; ++i)
    for (const version of i%2 ? ["before","after"] : ["after","before"]) await fixtures[version].run(i);
  for (const {app,host} of Object.values(fixtures)) { app.destroy(); host.remove(); }
  return samples;
}"""


def run(directory):
    current = verify()
    hashes = {"before": {}, "after": {}}
    for version in hashes:
        dest = directory / version
        dest.mkdir()
        for name in ("agent.js", "shell.js", "invitations.js", "kit.css", "shell.css", "invitations.css"):
            data = subprocess.check_output(["git", "show", f"{BASE}:ui-kit/{name}"], cwd=KIT) \
                if version == "before" else (KIT / name).read_bytes()
            digest = hashlib.sha256(data).hexdigest()
            if version == "after" and digest != current[name]:
                raise ValueError("Fixture mismatch: " + name)
            hashes[version][name] = digest
            (dest / name).write_bytes(data)
    (directory / "index.html").write_text('<!doctype html><body></body>')
    handler = partial(IsolatedHandler, directory=str(directory))
    cases = []
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        for session in (1, 2):
            browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
            page = browser.new_page(reduced_motion="reduce")
            errors = []
            page.on("pageerror", lambda e: errors.append(e))
            page.goto(f"http://127.0.0.1:{server.server_port}/")
            for width in (390, 1360):
                page.set_viewport_size({"width":width, "height":900})
                for size in (10, 250):
                    samples = page.evaluate(WORK, size)
                    if errors:
                        raise errors[0]
                    cases.append(dict(session=session, width=width, size=size, samples=samples,
                                      median={k:statistics.median(v) for k,v in samples.items()}))
            browser.close()
        server.shutdown()
    return dict(base=BASE, hashes=hashes, chromium=browser.version, platform=platform.platform(),
                height=900, cases=cases, scope="Visible CSS with forced layout, ms per submission. "
                "Focus is a nested duration. Three warmups and 18 alternating pairs. First submission "
                "from editing has a blank last field. Late retry silently changes it to a duplicate. "
                "Excludes setup, restoration, user input and screen presentation.")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as temp:
        print(json.dumps(run(Path(temp)), indent=2))
