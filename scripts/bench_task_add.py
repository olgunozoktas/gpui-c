"""Compare task creation across imported key patterns with identical controls."""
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

BASE = "7e5f9adafb5cbf5cb6c2d3e40e58874b09f9c000"
VERSIONS = ["base", "control", "after"]
SETUP = """async versions => {
  const mounts = {};
  for(const v of versions) mounts[v] = (await import("./"+v+"/tasks.js")).mountTasks;
  const host = document.querySelector("main");
  window.fixture = (count,kind) => {
    const key = n => {
      if(kind==="ordinary") return "k"+n;
      if(kind==="zeros") return "local-0"+n;
      if(kind==="sparse") return "local-"+(n*2);
      return "local-"+n;
    };
    const tasks = Array.from({length:count},(_,i)=>({key:key(i+1),title:"Review",status:"todo"}));
    const options = {id:"work",tasks,pageSize:10};
    window.mount = v => mounts[v](host,options);
    const expected = i => "local-"+(kind==="sparse" ? 2*i-1 :
      (kind==="dense" || kind==="deleted" ? count+i : i));
    window.measure = v => {
      void host.offsetHeight;
      const start = performance.now();
      const app = mount(v);
      if (!host.offsetHeight) throw Error("Missing layout");
      const setup = performance.now()-start;
      const find = id => app.root.querySelector('[data-gpui-id="work:'+id+'"]');
      if(app.root.querySelectorAll("li").length!==10) throw Error("Wrong page");
      function remove(k) {
        const old = find("delete:"+k);
        old.click();
        if (old.isConnected || app.inspect("work:edit:"+k)) throw Error("Stale row");
      }
      if(kind==="deleted") { remove("local-1"); remove("local-2"); }
      function add(i) {
        const input = find("set"), save = find("save"), addButton = find("add:doing");
        void host.offsetHeight;
        const t = performance.now();
        addButton.click();
        input.value="New";
        input.dispatchEvent(new Event("input",{bubbles:true}));
        const saveAt = performance.now();
        save.click();
        void host.offsetHeight;
        const ready = performance.now();
        const id = "edit:"+expected(i);
        if (find(id)!==document.activeElement || !app.inspect("work:"+id)?.focused)
          throw Error("Wrong ID or focus for "+kind+" "+id);
        return {total:ready-t,save:ready-saveAt};
      }
      const first = add(1), second = add(2);
      remove(expected(1));
      find("undo").click();
      if (find("edit:"+expected(1))!==document.activeElement) throw Error("Undo lost focus");
      const restored = add(3);
      app.destroy();
      if (host.firstChild) throw Error("Incomplete teardown");
      return {mount:setup,first:first.total,save:first.save,second:second.total,
              afterUndo:restored.total,combined:setup+first.total};
    };
  };
}"""
RUN = """({count,kind,versions}) => {
  fixture(count,kind);
  const samples=[];
  for(let i=0;i<15;i++) {
    const row={};
    for (const v of versions.slice(i%3).concat(versions.slice(0,i%3))) row[v]=measure(v);
    if(i>=3) samples.push(row);
  }
  return samples;
}"""


def prepare(folder):
    checked = verify()
    hashes = {}
    for v in VERSIONS:
        hashes[v] = {}
        dest = folder / v
        dest.mkdir()
        for name in ("agent.js", "tasks.js", "tasks.css", "kit.css"):
            data = (KIT / name).read_bytes() if v == "after" else subprocess.check_output(
                ["git", "show", f"{BASE}:ui-kit/{name}"], cwd=KIT)
            digest = hashlib.sha256(data).hexdigest()
            if (name != "tasks.js" or v == "after") and checked[name] != digest:
                raise ValueError("Unexpected module change: "+name)
            hashes[v][name] = digest
            (dest / name).write_bytes(data)
    (folder / "index.html").write_text('<!doctype html><link rel="stylesheet" href="after/kit.css">'
        '<link rel="stylesheet" href="after/tasks.css"><main class="gk" style="width:760px"></main>')
    return hashes


def memory(page, session, kind):
    cdp = page.context.new_cdp_session(page)

    def usage():
        cdp.send("HeapProfiler.collectGarbage")
        h = cdp.send("Runtime.getHeapUsage")
        return {key:h[key] for key in ("usedSize", "backingStorageSize")}

    page.evaluate('kind => fixture(100000,kind)', kind)
    samples = []
    for i in range(4):
        for v in (["base","after"] if i%2 else ["after","base"]):
            before = usage()
            page.evaluate("v=>{window.app=mount(v);void app.root.offsetHeight;}", v)
            mounted = usage()
            page.evaluate("()=>{app.destroy();delete window.app;}")
            samples.append(dict(version=v, before=before, mounted=mounted, final=usage()))
    cdp.detach()
    medians = {v:{k:statistics.median(r["mounted"][k]-r["before"][k]
                for r in samples if r["version"]==v) for k in before} for v in ("base","after")}
    return dict(session=session,kind=kind,median_bytes=medians,samples=samples)


def run(folder):
    hashes = prepare(folder)
    handler = partial(IsolatedHandler, directory=str(folder))
    cases, heap = [], []
    with ThreadingHTTPServer(("127.0.0.1",0),handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever,daemon=True).start()
        for session in (1,2):
            browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
            page = browser.new_page(viewport=VIEWPORT)
            errors = []
            page.on("pageerror",lambda e:errors.append(e))
            page.goto(f"http://127.0.0.1:{server.server_port}/")
            order = VERSIONS if session==1 else VERSIONS[::-1]
            page.evaluate(SETUP, order)
            for count in (10000,100000):
                for kind in ("dense","sparse","deleted","zeros","ordinary"):
                    samples = page.evaluate(RUN,dict(count=count,kind=kind,versions=order))
                    medians = {v:{k:statistics.median(r[v][k] for r in samples)
                                  for k in samples[0][v]} for v in VERSIONS}
                    cases.append(dict(count=count,kind=kind,session=session,median_ms=medians,samples=samples))
            for kind in ("dense","ordinary"):
                heap.append(memory(page,session,kind))
            if errors:
                raise errors[0]
            browser.close()
        server.shutdown()
    return dict(base=BASE,hashes=hashes,platform=platform.platform(),chromium=browser.version,
                viewport=VIEWPORT,cases=cases,heap=heap,
                scope="10 cards per lane. Rotating base, identical control and candidate. 3 warmups, "
                      "12 measured rounds. Mount and simulated Add through save and forced layout in ms. "
                      "Combined sums mount and first Add without deletions. Input preparation, paint and "
                      "transport excluded. Heap is post-GC change on mount with 100000 prebuilt inputs.")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as temp:
        print(json.dumps(run(Path(temp)),indent=2))
