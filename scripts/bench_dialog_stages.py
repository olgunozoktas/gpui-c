"""Profile matched, trusted generated sites under base/ and candidate/."""
import argparse
import json
import math
import platform
import shutil
import statistics
import threading
from functools import partial
from http.server import ThreadingHTTPServer
from pathlib import Path

from playwright.sync_api import sync_playwright

from bench_tab_keys import Handler


PROFILE = """async ({samples, bursts}) => {
  const {instance:a, runtime:r} = window.__gpuiDocs;
  const frame = () => new Promise(resolve => requestAnimationFrame(resolve));
  await frame();
  await frame();
  const check = (ok,msg) => { if (!ok) throw Error(msg); };
  check(crossOriginIsolated && !document.querySelector(".inspector").open, "setup");
  const metrics = {}, now = () => performance.now();
  const counts = {paints:0, later:0, idle:0, idlePaints:0};
  const add = (key,value) => (metrics[key] ??= []).push(Math.round(value*1000));
  let active = null, idle = false;
  function wrap(obj,key,name) {
    const fn = obj[key];
    obj[key] = function(...args) {
      const start = now();
      const result = fn.apply(this,args);
      if (active) active[name] += now()-start;
      return result;
    };
  }
  wrap(a,"_present","present");
  wrap(a,"_syncA11y","mirror");
  wrap(HTMLDialogElement.prototype,"showModal","show");
  wrap(HTMLDialogElement.prototype,"close","close");
  wrap(a.canvas,"getBoundingClientRect","rect");
  let overlayStart;
  if (a._positionDialog) {
    // Geometry is now read before DOM mutation, separately from writes.
    const position = a._positionDialog;
    a._positionDialog = function(rect) {
      const start = now();
      position.call(a,rect);
      if (active) active.overlay = active.rect + (now()-start);
    };
  } else {
    // Start at the first overlay DOM read (legacy canvas rect or layer
    // firstElementChild) and stop at the last positioning write.
    const layer = document.querySelector(".dialog-layer");
    const first = Object.getOwnPropertyDescriptor(Element.prototype,"firstElementChild").get;
    Object.defineProperty(layer,"firstElementChild",{get() {
      if (active) overlayStart ??= now();
      return first.call(layer);
    }});
    const rect = a.canvas.getBoundingClientRect;
    a.canvas.getBoundingClientRect = function() {
      if (active) overlayStart ??= now();
      return rect.call(this);
    };
    const assign = Object.assign;
    Object.assign = function(target,...sources) {
      const result = assign(target,...sources);
      if (active && overlayStart != null && target instanceof CSSStyleDeclaration && "left" in sources[0])
        active.overlay = now()-overlayStart;
      return result;
    };
  }
  const cb = a.onFrame;
  a.onFrame = function(info) {
    if (info.rendered) {
      if (active) {
        counts.paints++;
        active.draw = info.frameMs;
      } else counts[idle ? "idlePaints" : "later"]++;
    }
    cb.call(a,info);
  };
  wrap(a,"onFrame","host");
  const hashes = {};
  function transition(open,record,probe=false) {
    const name = open ? "open" : "cancel";
    const id = open ? "1032" : "1030";
    const before = counts.paints;
    overlayStart = null;
    active = {present:0,mirror:0,show:0,close:0,rect:0,host:0,draw:0};
    const start = now();
    const ok = a.activate(open ? "1030" : "1032");
    const dispatch = now();
    const rc = a.stepNow(dispatch);
    const refreshed = now();
    const el = document.activeElement;
    if (record) {
      const b = el.getBoundingClientRect();
      const end = now();
      check(b.width > 0 && b.height > 0, "visible");
      Object.assign(active,{dispatch:dispatch-start,step:refreshed-dispatch,
        layout:end-refreshed,total:end-start});
      for (const [key,value] of Object.entries(active)) add(name+"."+key,value);
    }
    active = null;
    check(ok && rc===1 && counts.paints===before+1, "one paint");
    check(a.getProp("open")===open && el.dataset.gpuiId===id &&
          a.inspect(id).state.focused && !!document.querySelector("dialog:modal")===open,"focus");
    if (probe) hashes[name] = a.ex.gpui_web_fb_hash_lo(a.handle)>>>0;
    return refreshed-start;
  }
  async function drain() {
    await frame();
    idle = true;
    check(a.stepNow(now())===0,"idle");
    counts.idle++;
    idle = false;
  }
  for (let i=0;i<samples+8;i++) {
    for (const open of [true,false]) {
      transition(open,i>=8,i===7);
      await drain();
    }
  }
  for (let i=0;i<bursts;i++) {
    let elapsed = 0;
    for (let j=0;j<4;j++) elapsed += transition(true,false)+transition(false,false);
    add("burst",elapsed);
    await drain();
  }
  check(!counts.idlePaints && !counts.later,"extra paint");
  return {variant:r.meta.variant,counts,metrics,hashes};
}"""


def measure(browser, url, width, variant, workload):
    page = browser.new_page(viewport={"width": width, "height": 900}, reduced_motion="reduce")
    errors = []
    page.on("pageerror", lambda err: errors.append(str(err)))
    page.goto(f"{url}/components/dialog/?variant={variant}")
    page.wait_for_function("() => window.__gpuiDocs?.instance")
    result = page.evaluate(PROFILE, workload)
    page.close()
    if errors or result["variant"] != variant or any(
            len(result["metrics"][key]) != workload["samples"] for key in ("open.overlay","cancel.overlay")):
        raise RuntimeError((errors, result["variant"]))
    return result


def summarize(values):
    return dict(median=statistics.median(values),
                p95=sorted(values)[math.ceil(.95*len(values))-1], samples=values)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("root", type=Path)
    parser.add_argument("--smoke", action="store_true")
    args = parser.parse_args()
    workload = dict(samples=2, bursts=2) if args.smoke else dict(samples=24, bursts=32)
    handler = partial(Handler, directory=str(args.root))
    runs = []
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        url = f"http://127.0.0.1:{server.server_port}"
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        for width in (1360,390):
            for variant in ("simd128","scalar"):
                pair = {}
                for site in ("base","candidate","candidate","base"):
                    run = measure(browser, url+"/"+site, width, variant, workload)
                    item = pair.setdefault(site,dict(site=site, width=width, variant=variant,
                        metrics={}, trials=[], hashes=run["hashes"]))
                    if run["hashes"] != pair["base"]["hashes"]:
                        raise RuntimeError("Frame mismatch")
                    item["trials"].append(dict(counts=run["counts"], burstP95=summarize(run["metrics"]["burst"])["p95"]))
                    for key, values in run["metrics"].items():
                        item["metrics"].setdefault(key, []).extend(values)
                for item in pair.values():
                    item["metrics"] = {k:summarize(v) for k,v in item["metrics"].items()}
                    runs.append(item)
                if args.smoke:
                    break
            if args.smoke:
                break
        print(json.dumps(dict(host=platform.platform(), architecture=platform.machine(),
            chromium=browser.version, unit="us", order="ABBA", warmup=8, workload=workload, runs=runs),indent=2))
        browser.close()
        server.shutdown()
