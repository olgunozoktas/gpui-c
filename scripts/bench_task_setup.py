"""Task setup cost, with same-code controls and separate heap and trace runs."""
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

BASE = "60f23b76e445173464bbbf2442a726af0ef25836"
OLD = "852a439ac959be70d91d5c844faa1b864f892e9d"
VERSIONS = {"old":OLD, "base":BASE, "control":BASE, "after":None}
SETUP = """async versions => {
  window.mounts = {};
  for(const v of versions) mounts[v] = (await import("./"+v+"/tasks.js")).mountTasks;
  const host = document.querySelector("main");
  window.fixture = (count, pageSize, local=false) => {
    const tasks = Array.from({length:count}, (_,i) => ({
      key:local ? "local-"+(i+1) : "k"+i, title:" Review ", status:"todo"
    }));
    const options = {id:"work", tasks, pageSize:pageSize ?? undefined};
    window.startBoard = v => mounts[v](host, options);
    window.measure = v => {
      void host.offsetHeight;
      const start = performance.now();
      const app = startBoard(v);
      const mounted = performance.now();
      if (!host.offsetHeight) throw Error("No layout");
      const end = performance.now();
      const rows = app.root.querySelectorAll("li");
      const first = "work:edit:"+tasks[0].key;
      if (rows.length !== (pageSize ?? count) ||
          rows[0].firstElementChild.dataset.gpuiId !== first ||
          rows[0].firstElementChild.textContent !== "Review" ||
          (v !== "old" && app.inspect(first)?.disabled !== false)) throw Error("Invalid board");
      app.destroy();
      if (host.firstChild) throw Error("Incomplete teardown");
      return [mounted-start,end-mounted,end-start];
    };
  };
}"""
TRIAL = """({count,size,local,versions}) => {
  fixture(count,size,local);
  const samples = [];
  for(let i=0;i<24;i++) {
    const row = {};
    for (const v of versions.slice(i%4).concat(versions.slice(0,i%4))) row[v]=measure(v);
    if(i>=4) samples.push(row);
  }
  return samples;
}"""


def prepare(folder):
    current = verify()
    hashes = {}
    for name, commit in {**VERSIONS, "trace":BASE}.items():
        dest = folder / name
        dest.mkdir()
        hashes[name] = {}
        for file in ("tasks.js", "agent.js", "tasks.css", "kit.css"):
            data = subprocess.check_output(["git", "show", f"{commit}:ui-kit/{file}"], cwd=KIT) \
                if commit else (KIT / file).read_bytes()
            digest = hashlib.sha256(data).hexdigest()
            if (not commit or file.endswith(".css")) and current[file] != digest:
                raise ValueError(f"Changed fixture {file}")
            hashes[name][file] = digest
            (dest / file).write_bytes(data)
    # Mark phase boundaries on a private copy of the pinned baseline.
    path = folder / "trace/tasks.js"
    source = path.read_text()
    for name, anchor in [
        ("validate", "const records = new Map();"), ("reserve", "const initialKeys ="),
        ("shell", 'const root = node("section");'), ("group", "for (const record of records.values())"),
        ("cards", "for (const lane of columns.values())"), ("connect", "binding = connectControls(root);"),
        ("layout", "return api;")]:
        if source.count(anchor) != 1:
            raise ValueError(anchor)
        source = source.replace(anchor, f'performance.mark("task-{name}");' + anchor)
    path.write_text(source)
    (folder / "index.html").write_text('<!doctype html><link rel="stylesheet" href="after/kit.css">'
        '<link rel="stylesheet" href="after/tasks.css"><main class="gk" style="width:760px"></main>')
    del hashes["trace"]
    return hashes


def profile(page):
    session = page.context.new_cdp_session(page)
    events, done = [], []
    session.on("Tracing.dataCollected", lambda data: events.extend(data["value"]))
    session.on("Tracing.tracingComplete", lambda _: done.append(True))
    page.evaluate('() => {fixture(10000,10); for(let i=0;i<6;i++) measure("trace");}')
    session.send("Tracing.start", dict(categories="devtools.timeline,blink.user_timing,v8"))
    page.evaluate('''() => {
      for(let i=0;i<24;i++) {
        void document.body.offsetHeight;
        const app = startBoard("trace");
        void app.root.offsetHeight;
        performance.mark("task-end");
        app.destroy();
      }
    }''')
    session.send("Tracing.end")
    for _ in range(200):
        if done:
            break
        page.wait_for_timeout(50)
    if not done:
        raise TimeoutError("Trace incomplete")
    tid = next(e["tid"] for e in events if e["name"] == "task-validate")
    samples = []
    phase = None
    for e in sorted((e for e in events if e["tid"] == tid), key=lambda e:e["ts"]):
        name, ts = e["name"], e["ts"]
        if name.startswith("task-"):
            if phase:
                row[phase] = ts-last
            phase = name[5:]
            last = ts
            if phase == "validate":
                row = dict(Layout=0, UpdateLayoutTree=0, MinorGC=0, MajorGC=0)
            if phase == "end":
                samples.append(row)
                phase = None
        elif phase and name in ("Layout","UpdateLayoutTree","MinorGC","MajorGC") and e["ph"] == "X":
            row[name] += e["dur"]
    assert len(samples) == 24
    return dict(median_us={k:statistics.median(s[k] for s in samples) for k in samples[0]},
                samples_us=samples)


def memory(page, run):
    session = page.context.new_cdp_session(page)

    def used():
        session.send("HeapProfiler.collectGarbage")
        return session.send("Runtime.getHeapUsage")["usedSize"]

    page.evaluate('() => {fixture(100000,10); measure("base"); measure("after");}')
    samples = []
    for i in range(4):
        for v in (("base","after") if i % 2 else ("after","base")):
            initial = used()
            page.evaluate('v => { window.app = startBoard(v); void app.root.offsetHeight; }', v)
            mounted = used()
            page.evaluate('() => { app.destroy(); delete window.app; }')
            final = used()
            samples.append(dict(version=v, initial=initial, mounted=mounted, final=final))
    return dict(session=run, samples=samples,
                median_bytes={v:statistics.median(r["mounted"]-r["initial"]
                              for r in samples if r["version"] == v) for v in ("base","after")})


def run(folder):
    hashes = prepare(folder)
    handler = partial(IsolatedHandler, directory=str(folder))
    cases, heap = [], []
    with ThreadingHTTPServer(("127.0.0.1",0),handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        for number in (1,2):
            browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
            page = browser.new_page(viewport=VIEWPORT)
            errors = []
            page.on("pageerror", lambda e: errors.append(e))
            page.goto(f"http://127.0.0.1:{server.server_port}/")
            order = list(VERSIONS) if number == 1 else list(reversed(VERSIONS))
            page.evaluate(SETUP, order + ["trace"])
            for count, size, local in [(10000,10,False), (10000,100,False),
                                        (10000,10,True), (100,None,False), (100000,10,False)]:
                samples = page.evaluate(TRIAL, dict(count=count, size=size, local=local, versions=order))
                cases.append(dict(session=number, count=count, size=size, local=local,
                    median_ms={k:statistics.median(r[k][2] for r in samples) for k in VERSIONS},
                    paired_delta_ms={k:statistics.median(r[k][2]-r["base"][2] for r in samples)
                                     for k in ("after","control")}, samples=samples))
            heap.append(memory(page, number))
            if number == 2:
                trace = profile(page)
            if errors:
                raise errors[0]
            browser.close()
        server.shutdown()
    return dict(versions=VERSIONS, hashes=hashes, viewport=VIEWPORT, chromium=browser.version,
                platform=platform.platform(), cases=cases, heap=heap, trace=trace,
                scope="Rotating order, 4 warmups and 20 rounds per case. Sample arrays are synchronous "
                      "mount, forced layout and total milliseconds. All items in todo. Null size is unpaged. "
                      "Heap: V8 usedSize after forced GC with 100000 inputs prebuilt and 10 cards rendered, "
                      "4 measurements per version per browser. Trace: instrumented baseline at 10000/10, "
                      "6 warmups and 24 samples. GC and layout events overlap JS mark intervals.")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as temp:
        print(json.dumps(run(Path(temp)), indent=2))
