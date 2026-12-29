"""Compare component inspection and DOM lookups with identical output checks."""
import json
import platform
import shutil
import statistics
import threading
from functools import partial
from http.server import ThreadingHTTPServer

from bench_inbox_source import IsolatedHandler, KIT, VIEWPORT, sync_playwright, verify

WORK = """async size => {
  const {mountInbox} = await import("./inbox.js");
  const host = document.querySelector("main");
  const items = Array.from({length:size}, (_,i) =>
    ({key:"row-"+i, title:"Review", detail:"Project activity", read:i%2===0}));
  const mount = () => mountInbox(host, {id:"bench", items, pageSize:size,deferOffscreen:true});
  function snapshot(el, bounds) {
    if (!el || el.closest("[hidden],[inert],[aria-hidden=true]")) return null;
    const result = {id:el.dataset.gpuiId,action:el.dataset.gpuiAction,
      disabled:el.matches(":disabled") || !!el.closest("[aria-disabled=true]"),
      focused:el.getRootNode().activeElement===el,pressed:el.getAttribute("aria-pressed")==="true"};
    if (bounds) {
      const {x,y,width,height}=el.getBoundingClientRect();
      result.bounds={x,y,width,height};
    }
    return result;
  }
  const ids = Array.from({length:100}, (_,i) =>
      "bench:toggle:row-"+(i%5===4 ? size+i : (i*37+3)%size));
  const app = mount();
  const query = id => app.root.querySelector('[data-gpui-id="'+CSS.escape(id)+'"]');
  const methods = {
    inspect:id=>app.inspect(id),
    selector:id=>snapshot(query(id),false),
    scan:id=>snapshot([...app.root.querySelectorAll("li button")].find(b=>b.dataset.gpuiId===id),false)
  };
  void host.offsetHeight;
  const expected = ids.map(methods.selector);
  if (expected.filter(x=>!x).length!==20) throw Error("Bad miss ratio");
  const samples = {inspect:[],selector:[],scan:[],one:[],direct:[],all:[]};
  const rotate = (a, i) => a.slice(i%3).concat(a.slice(0,i%3));
  for (let i=0;i<21;i++) {
    for (const name of rotate(Object.keys(methods),i)) {
      const start = performance.now();
      const result = ids.map(methods[name]);
      const us = (performance.now()-start)*1000/ids.length;
      if (JSON.stringify(result)!==JSON.stringify(expected)) throw Error("Wrong state");
      if(i>=3) samples[name].push(us);
    }
  }
  app.destroy();
  const id = "bench:toggle:row-3";
  for (let i=0;i<21;i++) {
    let reference;
    for (const name of rotate(["one","direct","all"],i)) {
      const fresh = mount();
      void host.offsetHeight;
      const start = performance.now();
      const result = name==="one" ? fresh.inspect(id,{bounds:true}) :
        name==="direct" ? snapshot(fresh.root.querySelector('[data-gpui-id="'+CSS.escape(id)+'"]'),true) :
        [...fresh.root.querySelectorAll("li button")].map(el=>snapshot(el,true)).find(row=>row.id===id);
      const ms = performance.now()-start;
      if (!result?.bounds.width || result.id!==id) throw Error("Missing bounds");
      reference ??= JSON.stringify(result);
      if (reference!==JSON.stringify(result)) throw Error("Geometry mismatch");
      if(i>=3) samples[name].push(ms);
      fresh.destroy();
    }
  }
  return samples;
}"""


def run():
    hashes = verify()
    handler = partial(IsolatedHandler, directory=str(KIT))
    cases = []
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        for session in (1, 2):
            browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
            page = browser.new_page(viewport=VIEWPORT)
            errors = []
            page.on("pageerror", lambda e: errors.append(e))
            page.goto(f"http://127.0.0.1:{server.server_port}/layout.html")
            page.set_content('<!doctype html><main class="gk" style="width:760px"></main>')
            for name in ("kit.css", "inbox.css"):
                page.add_style_tag(url="/" + name)
            for size in (10, 50):
                samples = page.evaluate(WORK, size)
                if errors:
                    raise errors[0]
                cases.append(dict(session=session, size=size, samples=samples,
                                  median={k:statistics.median(v) for k,v in samples.items()}))
            browser.close()
        server.shutdown()
    return dict(chromium=browser.version, platform=platform.platform(), viewport=VIEWPORT,
                hashes={k:hashes[k] for k in ("agent.js","kit.css","inbox.css","inbox.js")},
                scope="3 rotating warmups, 18 rounds. State: inspect, selector, scan in us/query for "
                      "100 IDs per block with 20 misses. Geometry: one (inspect), direct (selector), "
                      "all (snapshot every row then select) in ms for row 4 on separate fresh mounts "
                      "after host layout. Deferred mode. Mount, paint, network and validation excluded.",
                cases=cases)


if __name__ == "__main__":
    print(json.dumps(run(), indent=2))
