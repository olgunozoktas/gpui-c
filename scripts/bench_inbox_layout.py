"""Profile Next in a temporary fixture. Production sources stay uninstrumented."""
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

BASE = "6bced84d3c28cebef916539a3f5a31877a81ddb7"
FILES = ("inbox.js", "agent.js", "inbox.css", "kit.css")
FIXTURE = """<!doctype html><link rel="stylesheet" href="kit.css">
<link rel="stylesheet" href="inbox.css"><main class="gk" style="width:760px"></main>
<script type="module">
import {mountInbox} from "./inbox.js";
const host = document.querySelector("main");
window.trial = async size => {
  let calls = 0;
  const {root, destroy} = mountInbox(host, {id:"bench", pageSize:size, deferOffscreen:true, async source({page}) {
    if (++calls !== page) throw Error("Wrong page");
    return {total:100000, unread:100000, items:Array.from({length:size}, (_,i) =>
      ({key:"row-" + ((page-1)*size+i), title:"Review", detail:"Project activity"}))};
  }});
  async function ready(page) {
    for (let i=0;i<32;i++) {
      await Promise.resolve();
      const s = JSON.parse(root.dataset.gpuiState);
      if (s.phase === "ready" && s.page === page && host.offsetHeight > 0) return;
    }
    throw Error("Inbox did not settle");
  }
  await ready(1);
  const next = root.querySelector('[data-gpui-action="next"]');
  const start = performance.now();
  next.click();
  await ready(2);
  // Include geometry of every row intersecting the initial viewport.
  const visible = root.querySelectorAll("li button");
  for (const row of visible) {
    const box = row.getBoundingClientRect();
    if (!box.width || !box.height) throw Error("Missing row");
    if (box.top >= innerHeight) break;
  }
  const elapsed = performance.now() - start;
  let height = 0;
  for (const row of visible) height += row.getBoundingClientRect().height;
  const all = performance.now() - start;
  const rows = [...root.querySelectorAll("li button")];
  if (calls !== 2 || rows.length !== size || rows.some((b,i) =>
      b.dataset.gpuiId !== "bench:toggle:row-" + (size+i) ||
      b.dataset.gpuiState !== '{"disabled":false,"pressed":false}')) throw Error("Metadata mismatch");
  destroy();
  if (host.firstChild) throw Error("Teardown failed");
  return {elapsed,all,height};
};
</script>"""


def prepare(directory):
    hashes = verify()
    baseline = {}
    for name in FILES:
        data = subprocess.check_output(["git", "show", f"{BASE}:ui-kit/{name}"], cwd=KIT)
        baseline[name] = hashlib.sha256(data).hexdigest()
        for variant in ("base", "control", "candidate", "profile"):
            target = directory / variant
            target.mkdir(exist_ok=True)
            (target / name).write_bytes((KIT / name).read_bytes() if variant == "candidate" else data)
            (target / "index.html").write_text(FIXTURE)
    # Trace only an isolated copy. Mark construction through attachment and both agent scans.
    for filename, spans in {
        "inbox.js": [("rows", "const fragment = document.createDocumentFragment();", "list.replaceChildren(fragment);"),
                     ("agent", "binding.refresh();", "binding.refresh();")],
        "index.html": [("next", "next.click();", "const elapsed = performance.now() - start;")],
    }.items():
        path = directory / "profile" / filename
        source = path.read_text()
        for label, start, end in spans:
            if start not in source or end not in source:
                raise ValueError("Missing instrumentation point")
            source = source.replace(start, f'performance.mark("{label}-start");' + start)
            source = source.replace(end, end + f'performance.mark("{label}-end");')
        path.write_text(source)
    return dict(before=baseline, after={name:hashes[name] for name in FILES})


def profile(page):
    session = page.context.new_cdp_session(page)
    events = []
    session.on("Tracing.dataCollected", lambda data: events.extend(data["value"]))
    page.evaluate("async () => { for(let i=0;i<8;i++) await trial(50); }")
    session.send("Tracing.start", dict(categories="devtools.timeline,blink.user_timing,v8"))
    page.evaluate("async () => { for(let i=0;i<24;i++) await trial(50); }")
    done = []
    session.on("Tracing.tracingComplete", lambda _: done.append(True))
    session.send("Tracing.end")
    for _ in range(200):
        if done:
            break
        page.wait_for_timeout(50)
    if not done:
        raise TimeoutError("Incomplete Chromium trace")
    main = next(e["tid"] for e in events if e["name"] == "next-start")
    trace = sorted((e for e in events if e["tid"] == main), key=lambda e:e["ts"])
    samples = []
    starts = {}
    current = None
    for e in trace:
        name, ts = e["name"], e["ts"]
        if name == "next-start":
            current = dict(rows=0, agent=0, UpdateLayoutTree=0, Layout=0, MinorGC=0, MajorGC=0)
            begin = ts
        elif current is not None:
            if name == "next-end":
                current["total"] = ts-begin
                samples.append(current)
                current = None
            elif name in ("rows-start", "agent-start"):
                starts[name.split("-")[0]] = ts
            elif name in ("rows-end", "agent-end"):
                key = name.split("-")[0]
                current[key] += ts-starts.pop(key)
            elif name in current and e["ph"] == "X":
                current[name] += e["dur"]
    assert len(samples) == 24 and all(s["rows"] and s["agent"] and s["Layout"] for s in samples)
    return dict(median_us={k:statistics.median(s[k] for s in samples) for k in samples[0]}, samples_us=samples)


def pairs(browser, url, size, other):
    pages = {}
    for key in ("base", other):
        page = browser.new_page(viewport=VIEWPORT)
        page.goto(url+key+"/")
        pages[key] = page
    samples = []
    for r in range(-6, 30):
        pair = {}
        for key in (("base", other) if r%2 else (other, "base")):
            page = pages[key]
            page.bring_to_front()
            pair[key] = page.evaluate("n => trial(n)", size)
        if pair["base"]["height"] != pair[other]["height"]:
            raise ValueError("Row geometry changed")
        if r >= 0:
            samples.append([pair["base"]["elapsed"], pair[other]["elapsed"],
                            pair["base"]["all"], pair[other]["all"]])
    for page in pages.values():
        page.close()
    med = statistics.median
    return dict(size=size, comparison=other,
                medians_ms=[med(v) for v in zip(*samples)],
                paired_delta_ms=[med(row[i+1]-row[i] for row in samples) for i in (0, 2)],
                samples_ms=samples)


def run(directory):
    hashes = prepare(directory)
    handler = partial(IsolatedHandler, directory=str(directory))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        url = f"http://127.0.0.1:{server.server_port}/"
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        page = browser.new_page(viewport=VIEWPORT)
        page.goto(url+"profile/")
        trace = profile(page)
        browser.close()
        cases = []
        for session in (1, 2):
            browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
            for size in (10, 50):
                for other in (("control", "candidate") if session == 1 else ("candidate", "control")):
                    cases.append(dict(session=session, **pairs(browser, url, size, other)))
            browser.close()
        server.shutdown()
    return dict(base=BASE, hashes=hashes, chromium=browser.version, platform=platform.platform(),
                viewport=VIEWPORT, trace=trace, cases=cases,
                columns=["base_visible", "other_visible", "base_all", "other_all"],
                scope="Programmatic Next with immediate host. Visible includes geometry through first "
                      "offscreen button. All includes subsequent bounds of every row. No network, "
                      "scrolling or paint. Each comparison has 6 warmup pairs and 30 measured pairs. "
                      "Control repeats base. Candidate opts into deferred layout. Trace is separate, "
                      "baseline only, 8 warmups and 24 samples. Trace spans may overlap.")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as temp:
        print(json.dumps(run(Path(temp)), indent=2))
